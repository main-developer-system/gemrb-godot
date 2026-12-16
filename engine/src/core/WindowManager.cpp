// SPDX-FileCopyrightText: 2015 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "WindowManager.h"

#include "defsounds.h"

#include "Debug.h"
#include "GameData.h"
#include "ImageMgr.h"
#include "Interface.h"
#include "Tooltip.h"
#include "Window.h"

#include "GUIScriptInterface.h"
#include "GameControl.h"

#define WIN_IT(w) \
	std::find(windows.begin(), windows.end(), w)

namespace ie {

tick_t WindowManager::ToolTipDelay = 500;
tick_t WindowManager::TooltipTime = 0;

Holder<Sprite2D> WindowManager::CursorMouseUp;
Holder<Sprite2D> WindowManager::CursorMouseDown;

void WindowManager::SetTooltipDelay(int delay)
{
	ToolTipDelay = delay;
}


void WindowManager::MarkAllDirty() const
{
	for (auto& window : windows) {
		window->MarkDirty();
	}
}

WindowManager::~WindowManager()
{
	CloseAllWindows();

	DestroyClosedWindows();
	assert(closedWindows.empty());

	delete gameWin;
}



void WindowManager::DestroyClosedWindows()
{
	auto it = closedWindows.begin();
	while (it != closedWindows.end()) {
		Window* win = *it;
		// IMPORTANT: ensure the window (a control subview) isn't executing a callback before deleting it
		if (win->InActionHandler() == false) {
			delete win;
			it = closedWindows.erase(it);
		} else {
			++it;
		}
	}
}

bool WindowManager::IsOpenWindow(Window* win) const
{
	WindowList::const_iterator it = WIN_IT(win);
	return it != windows.end();
}

Window* WindowManager::ModalWindow() const
{
	Window* fwin = windows.front();
	return fwin->Flags() & Window::Modal ? fwin : nullptr;
}

/** Show a Window in Modal Mode */
bool WindowManager::PresentModalWindow(Window* win)
{
	if (!IsOpenWindow(win)) return false;

	OrderFront(win);
	win->SetDisabled(false);
	win->SetFlags(Window::Modal, BitOp::OR);

	if (win->Flags() & Window::Borderless && !(win->Flags() & Window::NoSounds)) {
		core->GetAudioPlayback().PlayDefaultSound(DS_WINDOW_OPEN, SFXChannel::GUI);
	}

	return true;
}

WindowManager::CursorFeedback WindowManager::SetCursorFeedback(CursorFeedback feedback)
{
	std::swap(feedback, cursorFeedback);
	return feedback;
}

/** Sets a Window on the Top */
bool WindowManager::FocusWindow(Window* win)
{
	// we can only focus the window if it is above the topmost modal window
	const Window* modalWin = ModalWindow();
	if (modalWin && win != modalWin) {
		auto modalIt = WIN_IT(modalWin);
		auto winIt = std::find(modalIt, windows.end(), win);
		if (winIt == windows.end()) {
			return false;
		}
	}

	if (OrderFront(win)) {
		if (gameWin == win) {
			core->SetEventFlag(EF_CONTROL);
		}

		return !win->IsDisabled();
	}
	return false;
}

bool WindowManager::OrderFront(Window* win)
{
	assert(!windows.empty()); // win should be contained in windows
	win->SetVisible(true);
	return OrderRelativeTo(win, windows.front(), true);
}

bool WindowManager::OrderBack(Window* win)
{
	assert(!windows.empty()); // win should be contained in windows
	return OrderRelativeTo(win, windows.back(), false);
}

bool WindowManager::OrderRelativeTo(Window* win, Window* win2, bool front)
{
	if (win == nullptr || win == win2) {
		return false;
	}
	// FIXME: this should probably account for modal windows
	// shouldn't be able to move non modals in front of modals, nor one modal to in front of another

	Window* oldFront = windows.front();
	// if we only have one window, or the 2 windows are the same it is an automatic success
	if (windows.size() > 1 && win != win2) {
		auto it = WIN_IT(win);
		auto it2 = WIN_IT(win2);
		if (it == windows.end() || it2 == windows.end()) return false;

		windows.erase(it);
		// it2 may have become invalid after erase
		it2 = WIN_IT(win2);
		windows.insert(front ? it2 : ++it2, win);
	}

	Window* frontWin = windows.front();
	if ((front && frontWin == win2) || win == frontWin) {
		TooltipTime = 0;
	}

	if (oldFront != frontWin) {
		if (front) {
			if (trackingWin == win2) {
				trackingWin = nullptr;
			}
		} else {
			if (trackingWin == win) {
				trackingWin = nullptr;
			}
		}

		auto event = EventMgr::CreateMouseMotionEvent(EventMgr::MousePos());
		WindowList::const_iterator it = windows.begin();
		hoverWin = NextEventWindow(event, it);

		oldFront->FocusLost();
		frontWin->FocusGained();
	}

	return true;
}

Window* WindowManager::MakeWindow(const Region& rgn)
{
	DestroyClosedWindows();

	Window* win = new Window(rgn, *this);
	windows.push_back(win);
	return win;
}

// this function won't delete the window, just queue it for deletion
// it will be deleted when another window is opened
// regardless, the closed window is inaccessible for gui scripts and
// other high level functions from now
// this is a necessity to prevent crashing when a control callback results
// in the parent window closing which would delete the control before
// returning from the callback
void WindowManager::CloseWindow(Window* win)
{
	if (win == nullptr || win == gameWin) {
		return;
	}

	auto it = WIN_IT(win);
	if (it == windows.end()) return;

	if (win == ModalWindow()) {
		if (win->Flags() & Window::Borderless && !(win->Flags() & Window::NoSounds)) {
			core->GetAudioPlayback().PlayDefaultSound(DS_WINDOW_CLOSE, SFXChannel::GUI);
		}

		win->SetFlags(Window::Modal, BitOp::NAND);
	}

	if (win == hoverWin) {
		hoverWin = nullptr;
	}

	if (win == trackingWin) {
		trackingWin = nullptr;
	}

	bool isFront = it == windows.begin();
	it = windows.erase(it);
	if (it != windows.end()) {
		Window* newFrontWin = *it;
		// the window beneath this must get redrawn
		newFrontWin->MarkDirty();
		if (isFront && newFrontWin->IsVisible()) {
			newFrontWin->Focus();
			// normally Focus() will call FocusGained(), but it
			// this case we must do it manually because we have erased from windows so Focus() will think we already have focus
			newFrontWin->FocusGained();
		}
	}
	closedWindows.push_back(win);

	win->SetVisible(false);
	win->SetDisabled(true);
}

void WindowManager::CloseAllWindows() const
{
	for (Window* win : WindowList(windows)) {
		win->SetFlags(Window::DestroyOnClose, BitOp::OR); // force delete
		win->Close();
	}
	assert(windows.empty());
}

bool WindowManager::HotKey(const Event& event) const
{
	if (event.type == Event::KeyDown && event.keyboard.repeats == 1) {
		auto& vars = core->GetDictionary();
		bool fullscreen;
		switch (event.keyboard.keycode) {
			case 'f':
				video->ToggleFullscreenMode();
				fullscreen = (bool) vars.Get("Full Screen", 0);
				vars.Set("Full Screen", !fullscreen);
				return true;
			case GEM_GRAB:
				video->ToggleGrabInput();
				return true;
			default:
				return false;
		}
	}
	return false;
}

Window* WindowManager::GetFocusWindow() const
{
	if (Window* mwin = ModalWindow()) {
		return mwin;
	}

	for (Window* win : windows) {
		if ((win->Flags() & (View::IgnoreEvents | View::Invisible)) == 0) {
			return win;
		}
	}

	// for all intents and purposes there must always be a window considered to be the focus
	// gameWin is the "root" window so it will be considered the focus if no eligible windows are
	return gameWin;
}

static inline Point ScreenPosFromEvent(const Event& e) {
	if (Event::EventMaskFromType(e.type) & Event::AllControllerMask) {
		// controller events use ControllerEvent in the union, not MouseEvent
		// the cursor position is tracked separately via EventMgr::MousePos()
		return EventMgr::MousePos();
	}
	return e.mouse.Pos();
}

#define HIT_TEST(e, w) \
	((w)->HitTest((w)->ConvertPointFromScreen(ScreenPosFromEvent(e))))

Window* WindowManager::NextEventWindow(const Event& event, WindowList::const_iterator& current)
{
	if (current == windows.end()) {
		// we already went through them all and returned gameWin or modalWin once. There is no target window after gameWin
		return nullptr;
	}

	if (Window* mwin = ModalWindow()) {
		// modal win is always the target for all events no matter what
		// if the window shouldn't handle screen events outside its bounds (ie. negative coords)
		// then the Window class should be responsible for bounds checking

		// the NULL return is so that if this is called again after returning modalWindow there is no NextTarget
		current = windows.end(); // invalidate the iterator, no other target is possible.
		return mwin;
	}

	if (event.isScreen) {
		while (current != windows.end()) {
			Window* win = *current++;
			if (win->IsVisible() && HIT_TEST(event, win)) {
				// NOTE: we want to "target" the first window hit regardless of it being disabled or otherwise
				// we still need to update which window is under the mouse and block events from reaching the windows below
				return win;
			}
		}
	} else {
		current = windows.end(); // invalidate the iterator, no other target is possible.
		return GetFocusWindow();
	}

	// we made it though with no takers...
	// send it to the game win
	return gameWin;
}

bool WindowManager::DispatchEvent(const Event& event)
{
	if (event.type == Event::EventType::RedrawRequest) {
		MarkAllDirty();
		return true;
	}

	bool isControllerButton = Event::EventMaskFromType(event.type) & (Event::ControllerButtonUpMask | Event::ControllerButtonDownMask);

	if (EventMgr::MouseDown() == false && EventMgr::FingerDown() == false && !isControllerButton) {
		if (event.type == Event::MouseUp || event.type == Event::TouchUp) {
			// we don't deliver mouse up events if there isn't a corresponding mouse down (no trackingWin).
			if (!trackingWin) return false;

			if (!trackingWin->IsDisabled() && trackingWin->IsVisible()) {
				trackingWin->DispatchEvent(event);
			}
			trackingWin = nullptr;
			return false;
		}

		if (event.type != Event::TouchGesture) {
			trackingWin = nullptr;
		}
	} else if (event.isScreen && trackingWin && !isControllerButton) {
		if (trackingWin->IsDisabled() == false) {
			trackingWin->DispatchEvent(event);
		}
		return true;
	}

	// controller button UP: deliver to trackingWin if set, then clear it
	if (event.type == Event::ControllerButtonUp && trackingWin) {
		if (!trackingWin->IsDisabled() && trackingWin->IsVisible()) {
			trackingWin->DispatchEvent(event);
		}
		trackingWin = nullptr;
		return true;
	}

	if (windows.empty()) return false;

	if (Event::EventMaskFromType(event.type) & Event::AllMouseMask) {
		TooltipTime = GetMilliseconds();

		// handle when mouse leaves the window
		if (hoverWin && HIT_TEST(event, hoverWin) == false) {
			hoverWin->MouseLeave(event.mouse, nullptr);
			hoverWin = nullptr;
		}
		// handled here instead of as a hotkey, so also gamecontrol can do its thing
	} else if (event.type == Event::KeyDown && event.keyboard.keycode == GEM_TAB) {
		if (TooltipTime + ToolTipDelay > GetMilliseconds()) {
			TooltipTime -= ToolTipDelay;
		}
	}

	WindowList::const_iterator it = windows.begin();
	while (Window* target = NextEventWindow(event, it)) {
		// disabled windows get no events, but should block them from going to windows below
		if (target->IsDisabled() || target->DispatchEvent(event)) {
			if (event.isScreen && target->IsVisible()) {
				hoverWin = target;
				if (event.type == Event::MouseDown || event.type == Event::TouchDown || event.type == Event::ControllerButtonDown) {
					trackingWin = target;
				}
			} else if ((target->Flags() & (View::IgnoreEvents | View::Disabled)) == View::Disabled && event.type == Event::KeyDown && event.keyboard.keycode == GEM_ESCAPE) {
				// force close disabled windows if they aren't also ignoring events
				target->Close();
			}
			return true;
		}
	}

	return false;
}

#undef HIT_TEST

void WindowManager::DrawMouse() const
{
	if (cursorFeedback == MOUSE_NONE)
		return;

	Point cursorPos = EventMgr::MousePos();
	Point tooltipPos = cursorPos;

	// pst displays actor name tooltips overhead, not at the mouse position
	// to disambiguate for portrait buttons, we unfortunately can't just check for gameWin/gc focus
	const GameControl* gc = core->GetGameControl();
	if (core->HasFeature(GFFlags::ONSCREEN_TEXT) && gc && gc->IsOverLastActor(tooltipPos)) {
		tooltipPos.y -= gc->GetOverheadOffset();
	}

	if (tooltip.tt.TextSize().IsZero() || core->HasFeature(GFFlags::ONSCREEN_TEXT)) {
		DrawCursor(cursorPos);
	}
	DrawTooltip(tooltipPos);
}

void WindowManager::DrawCursor(const Point& pos) const
{
	if (cursorFeedback & MOUSE_NO_CURSOR) {
		return;
	}
	// Cursor draw priority:
	// 1. gamewin cursor trumps all (we use this for drag items and some others)
	// 2. hoverwin cursor
	// 3. hoverview cursor
	// 4. WindowManager cursors

	Holder<Sprite2D> cur(gameWin->View::Cursor());

	if (!cur && hoverWin) {
		cur = hoverWin->Cursor();
	}

	if (!cur) {
		// no cursor override
		cur = (EventMgr::MouseDown()) ? CursorMouseDown : CursorMouseUp;
	}
	assert(cur); // must have a cursor

	if (hoverWin && hoverWin->IsDisabledCursor()) {
		// draw greyed cursor
		video->BlitGameSprite(cur, pos, BlitFlags::GREY | BlitFlags::BLENDED, ColorGray);
	} else {
		// draw normal cursor
		video->BlitSprite(cur, pos);
	}
}


void WindowManager::DrawWindowFrame(BlitFlags flags) const
{
	// the window buffers don't have room for the frame
	// we also only need to draw the frame *once* (even if it applies to multiple windows)
	// therefore, draw the frame on its own buffer (above everything else)
	// ... I'm not 100% certain this works for all use cases.
	// if it doesn't... i think it might be better to just forget about the window frames once the game is loaded

	video->SetScreenClip(nullptr);

	Holder<Sprite2D> left_edge = WinFrameEdge(0);
	if (left_edge) {
		// we assume if one fails, they all do
		Holder<Sprite2D> right_edge = WinFrameEdge(1);
		Holder<Sprite2D> top_edge = WinFrameEdge(2);
		Holder<Sprite2D> bot_edge = WinFrameEdge(3);

		int left_w = left_edge->Frame.w;
		int right_w = right_edge->Frame.w;
		int v_margin = (screen.h - left_edge->Frame.h) / 2;
		// Also assume top and bottom are the same width.
		int h_margin = (screen.w - left_w - right_w - top_edge->Frame.w) / 2;

		const static Color dummy;
		video->BlitGameSprite(left_edge, Point(h_margin, v_margin), flags, dummy);
		video->BlitGameSprite(right_edge, Point(screen.w - right_w - h_margin, v_margin), flags, dummy);
		video->BlitGameSprite(top_edge, Point(h_margin + left_w, v_margin), flags, dummy);
		video->BlitGameSprite(bot_edge, Point(h_margin + left_w, screen.h - bot_edge->Frame.h - v_margin), flags, dummy);
	}
}

WindowManager::HUDLock WindowManager::DrawHUD() const
{
	return HUDLock(*this);
}

void WindowManager::DrawWindows() const
{
	TRACY(ZoneScoped);
	HUDBuf->Clear();

	if (windows.empty()) {
		return;
	}

	// draw the game window now (beneath everything else); it's not part of the windows collection
	if (gameWin->IsVisible()) {
		auto gameControl = core->GetGameControl();
		if (gameControl) {
			auto scale = gameControl->GetScalePercent();
			if (scale != 100) {
				gameWin->UseScaleBuffer(scale);
			} else {
				gameWin->DropScaleBuffer();
			}
		}

		gameWin->Draw();

		if (FadeColor.a > 0) {
			video->DrawRect(screen, FadeColor, true, BlitFlags::BLENDED);
		}
	} else {
		// something must get drawn or else we get smearing
		// this is kind of a hacky way to clear it, but it works
		auto& buffer = gameWin->DrawWithoutComposition();
		buffer->Clear();
		video->PushDrawingBuffer(buffer);
	}

	bool drawFrame = false;
	const Window* frontWin = windows.front();
	Window* modalWin = ModalWindow();
	const Region& frontWinFrame = frontWin->Frame();
	// we have to draw windows from the bottom up so the front window is drawn last
	for (auto rit = windows.crbegin(); rit != windows.crend(); ++rit) {
		Window* win = *rit;

		if (!win->IsVisible())
			continue;

		if (win == modalWin) {
			drawFrame = drawFrame || !(win->Flags() & Window::Borderless);
			continue; // will draw this later
		}

		const Region& frame = win->Frame();

		// FYI... this only checks if the front window obscures... could be covered by another window too
		if ((frontWin->Flags() & (Window::AlphaChannel | View::Invisible)) == 0 && win != frontWin && win->NeedsDraw()) {
			Region intersect = frontWinFrame.Intersect(frame);
			if (intersect == frame) {
				// this window is completely obscured by the front window
				// we dont have to bother drawing it because IE has no concept of translucent windows
				continue;
			}
		}

		if (!drawFrame && !(win->Flags() & Window::Borderless) && (frame.w < screen.w || frame.h < screen.h)) {
			// the window requires us to draw the frame border (happens later, on the cursor buffer)
			drawFrame = true;
		}

		win->Draw();
	}

	video->PushDrawingBuffer(HUDBuf);

	BlitFlags frame_flags = BlitFlags::NONE;
	if (modalWin) {
		if (modalWin->modalShadow != Window::ModalShadow::None) {
			if (modalWin->modalShadow == Window::ModalShadow::Gray) {
				frame_flags |= BlitFlags::HALFTRANS;
			}
			video->DrawRect(screen, ColorBlack, true, frame_flags);
		}
		auto& modalBuffer = modalWin->DrawWithoutComposition();
		video->BlitVideoBuffer(modalBuffer, Point(), BlitFlags::BLENDED);
	}

	if (drawFrame) {
		DrawWindowFrame(frame_flags);
	}

	if (InDebugMode(DebugMode::WINDOWS)) {
		// ensure this is drawing over the window frames
		if (trackingWin) {
			Region r = trackingWin->Frame();
			r.ExpandAllSides(5);
			video->DrawRect(r, ColorRed, false);
		}

		if (hoverWin) {
			Region r = hoverWin->Frame();
			r.ExpandAllSides(10);
			video->DrawRect(r, ColorWhite, false);
		}
	}

	DrawMouse();

	// Be sure to reset this to nothing, else some renderer backends (metal at least) complain when we clear (swapbuffers)
	video->SetScreenClip(nullptr);
}

//copies a screenshot into a sprite
Holder<Sprite2D> WindowManager::GetScreenshot(Window* win, unsigned int scaleDownRatio)
{
	Holder<Sprite2D> screenshot;
	if (win) { // we don't really care if we are managing the window
		// only a screen shot of passed win
		auto& winBuf = win->DrawWithoutComposition();
		screenshot = video->GetScreenshot(Region(Point(), win->Dimensions()), winBuf);
	} else {
		// redraw the windows without the mouse elements
		auto mouseState = SetCursorFeedback(MOUSE_NONE);
		DrawWindows();
		video->SwapBuffers(0);
		screenshot = video->GetScreenshot(screen);
		SetCursorFeedback(mouseState);
	}

	if (scaleDownRatio) {
		screenshot = VideoDriver->SpriteScaleDown(screenshot, scaleDownRatio);
	}
	return screenshot;
}

// shorthand for generating gamewindow screenshots for saves
Holder<Sprite2D> WindowManager::GetScreenshotPreview()
{
	// 5x reduce the image — file size, since buttons scale to fit on their own
	assert(gameWin);
	return GetScreenshot(gameWin, 5);
}


#undef WIN_IT

}
