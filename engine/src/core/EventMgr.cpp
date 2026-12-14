// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

/**
   Gamepad event flow:

   Axis (thumbstick) events:
    1) SDLVideoDriver::PollEvents() -> ProcessAxisMotion()
       - Left stick: moves the cursor by generating MouseMotion events via EvntManager->DispatchEvent()
       - Right stick: scrolls the map by generating key press/release events (GEM_UP/DOWN/LEFT/RIGHT)

    2) SDL20VideoDriver::ProcessEvent()
       - SDL_CONTROLLERAXISMOTION: stores raw axis values in gamepadControl via HandleAxisEvent()
         (ProcessAxisMotion() in the next frame converts those to cursor/scroll events)

   Button events:
    SDL20VideoDriver::ProcessEvent()
     -> SDL_CONTROLLERBUTTONDOWN / SDL_CONTROLLERBUTTONUP
     -> EventMgr::CreateControllerButtonEvent(btn, down) [isScreen = true]
     -> EventMgr::DispatchEvent()
        -> updates controllerButtonStates
        -> event taps -> WindowManager::DispatchEvent()
           -> NextEventWindow() uses EventMgr::MousePos() for hit-testing
           -> Window::DispatchEvent()
              -> target View found at cursor position
              -> View::ControllerButtonDown/Up(ce)
                 -> OnControllerButtonDown/Up(ce) converts:
                    - A/B/LEFTSTICK -> mouse down/up events
                    - DPad -> key press/release events
                    - START -> pause toggle
                    - GUIDE -> text input
                    - Y/X -> inventory/map (in GameControl)
 */


#include "EventMgr.h"



namespace ie {

tick_t EventMgr::DCDelay = 250;
tick_t EventMgr::DPDelay = 250;
bool EventMgr::TouchInputEnabled = false;

EventMgr::buttonbits EventMgr::mouseButtonFlags;
EventMgr::buttonbits EventMgr::modKeys;
Point EventMgr::mousePos;
std::map<uint64_t, TouchEvent::Finger> EventMgr::fingerStates;
EventMgr::buttonbits EventMgr::controllerButtonStates;

EventMgr::KeyMap EventMgr::HotKeys = KeyMap();
EventMgr::EventTaps EventMgr::Taps = EventTaps();

MouseEvent MouseEventFromTouch(const TouchEvent& te, bool down)
{
	MouseEvent me {};
	me.x = te.x;
	me.y = te.y;
	me.deltaX = te.deltaX;
	me.deltaY = te.deltaY;

	me.buttonStates = down ? GEM_MB_ACTION : 0;
	me.button = GEM_MB_ACTION;
	me.repeats = 1;

	return me;
}

// Map a single controller button to the corresponding mouse button
static EventButton ControllerBtnToMouseBtn(EventButton controllerBtn)
{
	switch (controllerBtn) {
		case CONTROLLER_BUTTON_A:
			return GEM_MB_ACTION;
		case CONTROLLER_BUTTON_B:
			return GEM_MB_MENU;
		case CONTROLLER_BUTTON_LEFTSTICK:
			return GEM_MB_MIDDLE;
		default:
			return 0;
	}
}

MouseEvent MouseEventFromController(const ControllerEvent& ce, bool down)
{
	Point p = EventMgr::MousePos();

	MouseEvent me {};
	me.x = p.x;
	me.y = p.y;

	if (ce.axis % 2) {
		me.deltaX = ce.axisDelta;
		me.deltaY = 0;
	} else {
		me.deltaX = 0;
		me.deltaY = ce.axisDelta;
	}

	EventButton btn = ControllerBtnToMouseBtn(ce.button);

	me.buttonStates = down ? btn : 0;
	me.button = btn;
	me.repeats = ce.repeats ? ce.repeats : 1;

	return me;
}

KeyboardEvent KeyEventFromController(const ControllerEvent& ce)
{
	KeyboardEvent ke {};

	// TODO: probably want more than the DPad
	switch (ce.button) {
		case CONTROLLER_BUTTON_DPAD_UP:
			ke.keycode = GEM_UP;
			break;
		case CONTROLLER_BUTTON_DPAD_DOWN:
			ke.keycode = GEM_DOWN;
			break;
		case CONTROLLER_BUTTON_DPAD_LEFT:
			ke.keycode = GEM_LEFT;
			break;
		case CONTROLLER_BUTTON_DPAD_RIGHT:
			ke.keycode = GEM_RIGHT;
			break;
		default:
			ke.keycode = 0;
			break;
	}

	return ke;
}

bool EventMgr::ModState(unsigned short mod)
{
	return (modKeys & buttonbits(mod)).any();
}

void EventMgr::SetModState(unsigned short mod, bool set)
{
	if (set) {
		modKeys |= buttonbits(mod);
	} else {
		modKeys &= ~buttonbits(mod);
	}
}

bool EventMgr::MouseButtonState(EventButton btn)
{
	return (mouseButtonFlags & buttonbits(btn)).any();
}

bool EventMgr::MouseDown()
{
	return mouseButtonFlags.any();
}

bool EventMgr::FingerDown()
{
	return !fingerStates.empty();
}

bool EventMgr::ControllerButtonState(EventButton btn)
{
	return (controllerButtonStates & buttonbits(btn)).any();
}


EventMgr::HotKeyId EventMgr::RegisterHotKeyCallback(const EventCallback& cb, KeyboardKey key, short mod)
{
	if (key < ' ') { // allowing certain non printables (eg 'F' keys)
		return 0;
	}

	int flags = mod << 16;
	flags |= key;

	static HotKeyId lastId = 0;
	HotKeys.emplace(flags, std::make_pair(++lastId, cb));
	return lastId;
}

void EventMgr::UnRegisterHotKeyCallback(HotKeyId id, KeyboardKey key, short mod)
{
	int flags = mod << 16;
	flags |= key;

	const auto& range = HotKeys.equal_range(flags);
	for (auto item = range.first; item != range.second;) {
		if (item->second.first == id) {
			item = HotKeys.erase(item);
		} else {
			++item;
		}
	}
}

EventMgr::TapMonitorId EventMgr::RegisterEventMonitor(const EventCallback& cb, Event::EventTypeMask mask)
{
	static size_t id = 0;
	Taps[id] = std::make_pair(mask, cb);
	// return the "id" of the inserted tap so it could be unregistered later on
	return id++;
}

void EventMgr::UnRegisterEventMonitor(TapMonitorId monitor)
{
	Taps.erase(monitor);
}

Event EventMgr::CreateMouseBtnEvent(const Point& pos, EventButton btn, bool down, int mod)
{
	assert(btn);

	Event e = CreateMouseMotionEvent(pos, mod);

	if (down) {
		e.type = Event::MouseDown;
		e.mouse.buttonStates |= btn;
	} else {
		e.type = Event::MouseUp;
		e.mouse.buttonStates &= ~btn;
	}
	e.mouse.button = btn;

	return e;
}

Event EventMgr::CreateMouseMotionEvent(const Point& pos, int mod)
{
	Event e = {}; // initialize all members to 0
	e.mod = mod;
	e.type = Event::MouseMove;
	e.mouse.buttonStates = mouseButtonFlags.to_ulong();

	e.mouse.x = pos.x;
	e.mouse.y = pos.y;

	Point delta = MousePos() - pos;
	e.mouse.deltaX = delta.x;
	e.mouse.deltaY = delta.y;

	e.isScreen = true;

	return e;
}

Event EventMgr::CreateMouseWheelEvent(const Point& vec, int mod)
{
	Event e = CreateMouseMotionEvent(MousePos(), mod);
	e.type = Event::MouseScroll;
	e.mouse.deltaX = vec.x;
	e.mouse.deltaY = vec.y;
	return e;
}

Event EventMgr::CreateKeyEvent(KeyboardKey key, bool down, int mod)
{
	Event e = {}; // initialize all members to 0
	e.mod = mod;
	e.type = down ? Event::KeyDown : Event::KeyUp;
	e.keyboard.keycode = key;
	e.isScreen = false;

	KeyboardKey character = 0;
	if (key >= ' ' && key < GEM_LEFT) { // if printable
		// FIXME: need to translate the keycode for e.keyboard.character
		// probably need to lookup what encoding we are currently using
		character = key;
		if (mod & GEM_MOD_SHIFT) {
			character = towupper(character);
		}
	}
	e.keyboard.character = character;
	return e;
}


Event EventMgr::CreateTouchGesture(const TouchEvent& touch, float rotation, float pinch)
{
	Event e = {};
	e.isScreen = true;
	e.mod = 0;
	e.type = Event::TouchGesture;
	e.touch = touch;
	e.gesture.dTheta = rotation;
	e.gesture.dDist = pinch;

	return e;
}


Event EventMgr::CreateTextEvent(const String& text)
{
	Event e = {};
	e.type = Event::TextInput;
	e.text.text = text;

	return e;
}

Event EventMgr::CreateControllerAxisEvent(InputAxis axis, int delta, float pct)
{
	Event e = {};
	e.type = Event::ControllerAxis;
	e.controller.axis = axis;
	e.controller.axisPct = pct;
	e.controller.axisDelta = delta;
	e.isScreen = true;
	return e;
}

Event EventMgr::CreateControllerButtonEvent(EventButton btn, bool down)
{
	Event e = {};
	e.controller.buttonStates = controllerButtonStates.to_ulong();

	if (down) {
		e.type = Event::ControllerButtonDown;
		e.controller.buttonStates |= btn;
	} else {
		e.type = Event::ControllerButtonUp;
		e.controller.buttonStates &= ~btn;
	}
	e.controller.button = btn;
	e.isScreen = true; // controller buttons act on screen position (the cursor)

	return e;
}

Event EventMgr::CreateRedrawRequestEvent()
{
	Event e = {};
	e.type = Event::RedrawRequest;

	return e;
}

}
