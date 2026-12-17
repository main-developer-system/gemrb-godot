// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// The GemRB.* engine calls (plugins/GUIScript/GUIScript.cpp), the GUIClasses.py view
// methods and GameCheck.py, for the C++ GUI scripts. Each keeps the body of the Python
// binding it replaces, minus the Python argument handling.
#include "GUIScripts.h"

#include "Game.h"
#include "ImageMgr.h"
#include "Interface.h"
#include "Log.h"
#include "SClassID.h"
#include "Variables.h"
#include "WindowManager.h"

#include <filesystem>
#include <mutex>
#include <set>

namespace ie::gs {

Parameter RunPending(const char* module, const char* function)
{
	static std::mutex lock;
	static std::set<std::string> reported;
	const std::string name = std::string(module) + "." + function;
	std::lock_guard<std::mutex> g(lock);
	if (reported.insert(name).second) {
		Log(LogLevel::Warning, "GUIScript", "{} is not ported to C++ yet", name);
	}
	return Parameter();
}

// ---- GUIClasses.py ----
namespace GUIClasses {

Region GetFrame(const View* view)
{
	return view ? view->Frame() : Region();
}

void SetFrame(View* view, const Region& frame)
{
	if (view) view->SetFrame(frame);
}

void SetPos(View* view, int x, int y)
{
	Region r = GetFrame(view);
	r.x = x;
	r.y = y;
	SetFrame(view, r);
}

void SetSize(View* view, int w, int h)
{
	Region r = GetFrame(view);
	r.w = w;
	r.h = h;
	SetFrame(view, r);
}

Size GetSize(const View* view)
{
	return GetFrame(view).size;
}

void SetVisible(View* view, bool visible)
{
	SetFlags(view, IE_GUI_VIEW_INVISIBLE, visible ? BitOp::NAND : BitOp::OR);
}

bool IsVisible(const View* view)
{
	return view && !(view->Flags() & IE_GUI_VIEW_INVISIBLE);
}

void SetDisabled(View* view, bool disable)
{
	SetFlags(view, IE_GUI_VIEW_DISABLED, disable ? BitOp::OR : BitOp::NAND);
}

// GemRB_View_SetFlags
bool SetFlags(View* view, unsigned int flags, BitOp op)
{
	if (!view) return false;
	// check if we were called by a button, so we can ensure the
	// Disabled state is preserved — also set by SetState
	Button* btn = dynamic_cast<Button*>(view);
	if (btn && op == BitOp::SET) {
		bool wasDisabled = btn->Flags() & View::Disabled;
		bool set = btn->SetFlags(flags, op);
		if (wasDisabled) btn->SetFlags(View::Disabled, BitOp::OR);
		return set;
	}
	return view->SetFlags(flags, op);
}

// GemRB_View_SetResizeFlags
bool SetResizeFlags(View* view, unsigned int flags, BitOp op)
{
	return view && view->SetAutoResizeFlags(static_cast<unsigned short>(flags), op);
}

// GemRB_View_AddAlias
void AddAlias(View* view, const char* alias, ScriptingId controlId, bool overwrite)
{
	if (!view) return;
	const ScriptingGroup_t group = ScriptingGroup_t(alias);
	if (overwrite) {
		const ViewScriptingRef* delref = static_cast<const ViewScriptingRef*>(ScriptEngine::GetScriptingRef(group, controlId));
		if (delref) {
			delref = delref->GetObject()->RemoveScriptingRef(delref);
		}
	}
	if (!view->AssignScriptingRef(controlId, group)) {
		Log(LogLevel::Error, "GUIScript", "AddAlias {} {} failed", alias, controlId);
	}
}

// GemRB_View_Focus and GemRB_Window_Focus
void Focus(View* view)
{
	if (!view) return;
	Window* win = dynamic_cast<Window*>(view);
	if (win) {
		win->Focus();
		return;
	}
	win = view->GetWindow();
	if (win) win->SetFocused(view);
}

// GemRB_RemoveView for a window
void Close(Window* win)
{
	if (win) win->Close();
}

// GemRB_Scrollable_Scroll (relative = 0)
void ScrollTo(View* view, int x, int y)
{
	Scrollable* scroller = dynamic_cast<Scrollable*>(view);
	if (scroller) scroller->ScrollTo(Point(x, y));
}

// GView.GetControl -> GemRB.GetView(window, id)
Control* GetControl(const Window* win, ScriptingId id)
{
	if (!win) return nullptr;
	return ie::GetControl(id, win);
}

// GemRB_Control_SetText
void SetText(Control* ctrl, ieStrRef strref)
{
	if (ctrl) ctrl->SetText(core->GetString(strref));
}

void SetText(Control* ctrl, const String& text)
{
	if (ctrl) ctrl->SetText(text);
}

// GemRB_Control_SetColor
void SetColor(Control* ctrl, const Color& color, int colorType)
{
	if (!ctrl) return;
	if (ctrl->ControlType == IE_GUI_BUTTON) {
		static_cast<Button*>(ctrl)->SetTextColor(color, colorType == TextArea::COLOR_BACKGROUND);
	} else if (ctrl->ControlType == IE_GUI_LABEL) {
		Label* label = static_cast<Label*>(ctrl);
		label->SetColors(color, ColorBlack);
		label->SetFlags(Label::UseColor, BitOp::OR);
	} else if (ctrl->ControlType == IE_GUI_TEXTAREA) {
		static_cast<TextArea*>(ctrl)->SetColor(color, TextArea::COLOR_TYPE(colorType));
	}
}

// GemRB_Control_SetAction
void SetAction(Control* ctrl, std::function<void(Control*)> handler, Control::Action type, EventButton button, Event::EventMods mod, short count)
{
	if (!ctrl) return;
	ControlEventHandler cb = nullptr;
	if (handler) {
		// a Python exception in a callback is printed and the game goes on (PythonCallback)
		cb = [handler = std::move(handler)](Control* c) {
			try {
				handler(c);
			} catch (const std::exception& e) {
				Log(LogLevel::Error, "GUIScript", "control callback failed: {}", e.what());
			}
		};
	}
	ctrl->SetAction(std::move(cb), type, button, mod, count);
}

// GWindow.SetAction (OnClose, OnFocus...), with the same exception handling
void SetWindowAction(Window* win, std::function<void(Window*)> handler, Window::Action action)
{
	if (!win) return;
	Window::WindowEventHandler cb = nullptr;
	if (handler) {
		cb = [handler = std::move(handler)](Window* w) {
			try {
				handler(w);
			} catch (const std::exception& e) {
				Log(LogLevel::Error, "GUIScript", "window callback failed: {}", e.what());
			}
		};
	}
	win->SetAction(std::move(cb), action);
}

// GControl.OnPress: SetAction(handler, IE_ACT_MOUSE_PRESS, GEM_MB_ACTION, 0, 1)
void OnPress(Control* ctrl, std::function<void(Control*)> handler)
{
	SetAction(ctrl, std::move(handler), Control::Click, GEM_MB_ACTION, 0, 1);
}

// GemRB_Button_SetHotKey with a key
void SetHotKey(Control* ctrl, KeyboardKey key, short mods, bool global)
{
	Button* btn = dynamic_cast<Button*>(ctrl);
	if (btn) btn->SetHotKey(key, mods, global);
}

// GemRB_Button_SetHotKey with None
void ClearHotKey(Control* ctrl, bool global)
{
	SetHotKey(ctrl, 0, 0, global);
}

// GButton.MakeDefault
void MakeDefault(Control* ctrl, bool global)
{
	SetHotKey(ctrl, GEM_RETURN, 0, global);
}

// GemRB_View_SetBackground with an image name (SpriteFromPy loads it)
void SetBackground(View* view, const ResRef& image)
{
	if (!view) return;
	if (image.IsEmpty()) {
		view->SetBackground(nullptr);
		return;
	}
	ResourceHolder<ImageMgr> im = core->gamedata->GetResourceHolder<ImageMgr>(image);
	Holder<Sprite2D> pic = im ? im->GetSprite2D() : nullptr;
	if (!pic) {
		Log(LogLevel::Error, "GUIScript", "Failed to acquire the picture {}!", image);
		return;
	}
	view->SetBackground(std::move(pic));
}

}

// ---- GemRB.* ----
namespace GemRB {

// GemRB_LoadWindow
Window* LoadWindow(ScriptingId id, const ScriptingGroup_t& pack, Window::WindowPosition pos)
{
	Window* win = core->GetWindowManager()->LoadWindow(id, pack, pos);
	if (!win) return nullptr;
	win->SetFlags(Window::AlphaChannel, BitOp::OR);
	return win;
}

// GemRB_GetView with an alias
View* GetView(const char* alias, ScriptingId id)
{
	const ScriptingGroup_t group = ScriptingGroup_t(alias);
	return ScriptingRefCast<View>(ScriptEngine::GetScriptingRef(group, id));
}

// GemRB_HasResource
bool HasResource(const ResRef& name, uint16_t type, bool silent)
{
	return core->gamedata->Exists(name, type, silent);
}

// GemRB_GetSystemVariable
int GetSystemVariable(int var)
{
	switch (var) {
		case SV_BPP: return 32;
		case SV_WIDTH: return core->config.Width;
		case SV_HEIGHT: return core->config.Height;
		default: return -1;
	}
}

// GemRB_GameSetScreenFlags
bool GameSetScreenFlags(unsigned int flags, BitOp op)
{
	ie::Game* game = core->GetGame();
	return game && game->SetControlStatus(flags, op);
}

// GemRB_GetGUIFlags
ieDword GetGUIFlags()
{
	const ie::Game* game = core->GetGame();
	return game ? game->ControlStatus : 0;
}

// GemRB_GameSetPartySize
void GameSetPartySize(int size)
{
	ie::Game* game = core->GetGame();
	if (game) game->SetPartySize(size);
}

// GemRB_GameSetProtagonistMode
void GameSetProtagonistMode(int mode)
{
	ie::Game* game = core->GetGame();
	if (game) game->SetProtagonistMode(ProtagonistMode(mode));
}

// GemRB_GetSprite(name, -1, 0, 0, 1): a BAM frame's size, else the image's (SpriteFromPy)
Size GetSpriteSize(const ResRef& name)
{
	Holder<Sprite2D> spr = core->gamedata->GetAnySprite(name, 0, 0);
	return spr ? spr->Frame.size : Size();
}

void SetVar(const char* name, ieDword value)
{
	core->GetDictionary().Set(name, value);
}

ieDword GetVar(const char* name)
{
	return core->GetDictionary().Get(name, 0);
}

// GemRB.GetVar returns None for an unset variable
std::optional<ieDword> GetVarOpt(const char* name)
{
	const int32_t* v = core->GetDictionary().Get(name);
	if (!v) return std::nullopt;
	return ieDword(*v);
}

// GemRB.SetVar(name, None) removes the variable
void UnsetVar(const char* name)
{
	core->GetDictionary().Erase(name);
}

}

// ---- GameCheck.py ----
namespace GameCheck {

static bool TypeIs(const char* type)
{
	return core->config.GameType == type;
}

bool IsPST() { return TypeIs("pst"); }
bool IsIWD1() { return TypeIs("iwd"); }
bool IsIWD2() { return TypeIs("iwd2"); }
bool IsIWD() { return TypeIs("iwd"); }
bool IsBG1() { return TypeIs("bg1"); }
bool IsBG2() { return TypeIs("bg2"); }
bool IsBG2EE() { return TypeIs("bg2ee"); }
bool IsBGEE() { return TypeIs("bgee"); }
bool IsHOW() { return TypeIs("how"); }
bool HasTOB() { return !IsBGEE() && GemRB::HasResource("worldm25", IE_WMP_CLASS_ID); }
bool IsPSTEE() { return TypeIs("pstee"); }
bool IsBG2OrEE() { return TypeIs("bg2") || TypeIs("bg2ee"); }
bool IsAnyEE() { return TypeIs("bg2ee") || TypeIs("bgee") || TypeIs("pstee"); }
bool IsGemRBDemo() { return TypeIs("demo"); }
bool HasHOW() { return GemRB::HasResource("expmap", IE_WMP_CLASS_ID); }
// bg2/Autodetect.py: GemRB.BG2Demo is set when the demo's two fonts are in the game folder
// (or its data folder, AutodetectCommon's fdict) or among the resources
bool IsBG2Demo()
{
	static const bool demo = [] {
		std::set<std::string> fdict;
		auto add = [&fdict](const std::filesystem::path& dir) {
			std::error_code ec;
			for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
				std::string name = entry.path().filename().string();
				for (auto& ch : name) ch = char(std::toupper(static_cast<unsigned char>(ch)));
				if (name == "DATA") {
					std::error_code ec2;
					for (const auto& entry2 : std::filesystem::directory_iterator(entry.path(), ec2)) {
						std::string name2 = entry2.path().filename().string();
						for (auto& ch : name2) ch = char(std::toupper(static_cast<unsigned char>(ch)));
						fdict.insert(name2);
					}
				} else {
					fdict.insert(name);
				}
			}
		};
		add(core->config.GamePath);
		for (const char* name : { "BENEVENT", "FEINE22" }) {
			if (!fdict.contains(std::string(name) + ".TTF") && !GemRB::HasResource(name, IE_TTF_CLASS_ID, true)) {
				return false;
			}
		}
		return true;
	}();
	return demo;
}
bool IsTOB() { return GemRB::HasResource("worldm25", IE_WMP_CLASS_ID) && GemRB::GetVar("oldgame") == 0; }

// GameCheck.HasMod: a mod's backup folder in the game folder
bool HasMod(const char* folder)
{
	std::error_code ec;
	return std::filesystem::is_directory(std::filesystem::path(core->config.GamePath) / folder, ec);
}

bool HasWideScreenMod() { return HasMod("~WIDESCREEN/"); }

}

}
