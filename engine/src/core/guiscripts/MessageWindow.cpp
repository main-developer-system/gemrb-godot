// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/MessageWindow.py - scripts and GUI for the main (walk) window
#include "GUIScripts.h"

#include "SClassID.h"

#include <map>
#include <optional>
#include <stdexcept>

namespace ie::gs::MessageWindow {

using namespace GUIClasses;

static std::map<unsigned int, int> WinSizes = { { GS_SMALLDIALOG, 0 }, { GS_MEDIUMDIALOG, 0 }, { GS_LARGEDIALOG, 0 } };
static Button* ContractButton = nullptr;
static Button* ExpandButton = nullptr;

static ScriptingId ViewID(const View* view)
{
	const ViewScriptingRef* ref = view ? view->GetScriptingRef() : nullptr;
	return ref ? ref->Id : ScriptingId(-1);
}

void OnLoad()
{
	// just load the medium window always. we can shrink/expand it, but it is the one with both controls
	// this saves us from having to bend over backwards to load the new window and move the text to it (its also shorter code)
	// for reference: medium = 12 = guiwdmb8, large = 7 = guwbtp38, small = 4 = guwbtp28
	const ScriptingGroup_t pack = GUICommon::GetWindowPack();
	Window* MessageWindow = GemRB::LoadWindow(12, pack, Window::WindowPosition(WINDOW_BOTTOM | WINDOW_HCENTER));
	if (!MessageWindow) return;
	SetFlags(MessageWindow, WF_BORDERLESS | IE_GUI_VIEW_IGNORE_EVENTS, BitOp::OR);
	AddAlias(MessageWindow, "MSGWIN");
	AddAlias(MessageWindow, "HIDE_CUT", 0);

	TextArea* TMessageTA = GetControl<TextArea>(MessageWindow, 1);
	SetFlags(TMessageTA, IE_GUI_TEXTAREA_AUTOSCROLL | IE_GUI_TEXTAREA_HISTORY);
	SetResizeFlags(TMessageTA, IE_GUI_VIEW_RESIZE_ALL);
	AddAlias(TMessageTA, "MsgSys", 0);
	SetColor(TMessageTA, ColorRed, TA_COLOR_OPTIONS);
	SetColor(TMessageTA, ColorWhite, TA_COLOR_HOVER);

	Control* sbar = GetControl(MessageWindow, 2);
	SetResizeFlags(sbar, IE_GUI_VIEW_RESIZE_VERTICAL);

	Window* ActionsWindow = GemRB::LoadWindow(3, pack, Window::WindowPosition(WINDOW_BOTTOM | WINDOW_HCENTER));
	RunPending("ActionsWindow", "OpenActionsWindowControls"); // ActionsWindowModule.OpenActionsWindowControls (ActionsWindow)
	SetFlags(ActionsWindow, WF_BORDERLESS | IE_GUI_VIEW_IGNORE_EVENTS, BitOp::OR);
	AddAlias(ActionsWindow, "HIDE_CUT", 1);
	AddAlias(ActionsWindow, "NOT_DLG", 0);

	const Region aFrame = GetFrame(ActionsWindow);
	const Region mFrame = GetFrame(MessageWindow);
	SetPos(MessageWindow, mFrame.x, mFrame.y - aFrame.h);

	Window* OptionsWindow = GemRB::LoadWindow(GameCheck::HasHOW() ? 25 : 0, pack, Window::WindowPosition(WINDOW_LEFT | WINDOW_VCENTER));
	SetFlags(OptionsWindow, WF_BORDERLESS | IE_GUI_VIEW_IGNORE_EVENTS, BitOp::OR);
	AddAlias(OptionsWindow, "OPTWIN");
	AddAlias(OptionsWindow, "HIDE_CUT", 2);
	AddAlias(OptionsWindow, "NOT_DLG", 1);

	RunPending("MenuWindow", "SetupMenuWindowControls"); // MenuWindow.SetupMenuWindowControls (OptionsWindow, True)
	// PortraitWin = PortraitWindow.OpenPortraitWindow(1), aliased HIDE_CUT 3 and NOT_DLG 2
	RunPending("PortraitWindow", "OpenPortraitWindow");
	Window* PortraitWin = nullptr;

	Control* button = GetControl(ActionsWindow, 60);
	if (button) {
		OnPress(button, [](Control*) { ToggleMenuWindow(); });
		button = GetControl(ActionsWindow, 61);
		OnPress(button, [PortraitWin](Control*) { ToggleWindowMinimize(PortraitWin, GS_PORTRAITPANE); });
	}

	// 1280 and higher don't have this control
	button = GetControl(OptionsWindow, 10);
	if (button) {
		OnPress(button, [](Control*) { ToggleMenuWindow(); });
		button = GetControl(PortraitWin, 8);
		OnPress(button, [PortraitWin](Control*) { ToggleWindowMinimize(PortraitWin, GS_PORTRAITPANE); });
	}

	UpdateControlStatus(true);
}

// also used by keybindings
void ToggleMenuWindow()
{
	ToggleWindowMinimize(GemRB::GetView<Window>("OPTWIN"), GS_OPTIONPANE);
}

static int tries = 0;
ResRef MWinBG(int size, const char* packArg)
{
	const ScriptingGroup_t pack = packArg ? ScriptingGroup_t(packArg) : GUICommon::GetWindowPack();

	std::string bg;
	if (pack == "GUIW") {
		bg = size == GS_SMALLDIALOG ? "guiwbtp2" : size == GS_MEDIUMDIALOG ? "guiwdmb" : "guiwbtp3";
	} else {
		bg = size == GS_SMALLDIALOG ? "guwbtp2" : size == GS_MEDIUMDIALOG ? "guiwdmb" : "guwbtp3";

		if (pack == "GUIW08") {
			bg += "8";
		} else if (pack == "GUIW10") {
			bg += "0";
		} else if (GameCheck::IsAnyEE()) { // "GUIW13" ... "GUIW20"
			bg += "9"; // 1160px wide
		} else {
			throw std::invalid_argument(std::string("Unexpected window pack: ") + pack.c_str());
		}
	}

	if (GemRB::HasResource(ResRef(bg), IE_MOS_CLASS_ID)) {
		tries = 0;
	} else {
		tries += 1;
		if (tries > 1) {
			throw std::runtime_error(std::string("Cannot find message window background for ") + pack.c_str());
		}
		if (GameCheck::IsBG2OrEE()) {
			return MWinBG(size, "GUIW08");
		} else {
			return MWinBG(size, "GUIW");
		}
	}

	if (WinSizes[size] == 0) {
		WinSizes[size] = GemRB::GetSpriteSize(ResRef(bg)).h;
	}

	return ResRef(bg);
}

static std::map<ScriptingId, Size> MinimizedWindows;
void ToggleWindowMinimize(Window* win, int GSFlag)
{
	if (!win) return; // the Python raises here; the window may be one not ported yet
	const ScriptingId key = ViewID(win);
	const bool maximize = MinimizedWindows.count(key) != 0;
	if (maximize) {
		// restore to original size
		const Size size = MinimizedWindows[key];
		SetSize(win, size.w, size.h);
		MinimizedWindows.erase(key);

		if (GSFlag) { // stored in save
			GemRB::GameSetScreenFlags(GSFlag, BitOp::NAND);
		}
	} else { // minimize
		const Size size = GetSize(win);
		MinimizedWindows[key] = size;
		SetSize(win, size.w, 5);
		ScrollTo(win, 0, 0);

		if (GSFlag) { // stored in save
			GemRB::GameSetScreenFlags(GSFlag, BitOp::OR);
		}
	}

	if (key == ViewID(GemRB::GetView("OPTWIN"))) {
		ToggleActionbarClock(!maximize);
	}
}

void ToggleActionbarClock(bool show)
{
	const Window* actwin = GemRB::GetView<Window>("ACTWIN");
	Control* clock = GetControl(actwin, 62);
	if (clock) {
		SetVisible(clock, show);
	}
}

void SetMWSize(int size, ieDword GSFlags)
{
	if (!WinSizes.count(size)) {
		return;
	}

	if (WinSizes[size] == 0) {
		MWinBG(size);
	}

	Region frame = GetFrame(ContractButton);
	if (size != GS_SMALLDIALOG) {
		frame.y -= (frame.h + 6);
	}
	SetFrame(ExpandButton, frame);

	Window* MessageWindow = GemRB::GetView<Window>("MSGWIN");
	frame = GetFrame(MessageWindow);
	const int diff = frame.h - WinSizes[size];
	frame.y += diff;
	frame.h = WinSizes[size];
	SetFrame(MessageWindow, frame);
	SetBackground(MessageWindow, MWinBG(size));

	GemRB::GameSetScreenFlags(size + GSFlags, BitOp::SET);
}

static std::optional<int> MTARestoreSize;

static std::pair<ieDword, ieDword> GetGSFlags()
{
	ieDword GSFlags = GemRB::GetGUIFlags();
	const ieDword Expand = GSFlags & GS_DIALOGMASK;
	GSFlags = GSFlags - Expand;
	return { GSFlags, Expand };
}

static void OnIncreaseSize()
{
	auto [GSFlags, Expand] = GetGSFlags();
	Expand = (Expand + 1) * 2; // next size up

	SetMWSize(int(Expand), GSFlags);
}

static void OnDecreaseSize()
{
	auto [GSFlags, Expand] = GetGSFlags();
	const int next = int(Expand) / 2 - 1; // next size down: 6->2, 2->0

	SetMWSize(next, GSFlags);
}

void UpdateControlStatus(bool init)
{
	Window* MessageWindow = GemRB::GetView<Window>("MSGWIN");

	if (!MessageWindow) {
		// exit if we get called from core without the right window pack being loaded
		return;
	}

	ExpandButton = GetControl<Button>(MessageWindow, 0);
	SetDisabled(ExpandButton, false);
	SetResizeFlags(ExpandButton, IE_GUI_VIEW_RESIZE_TOP);
	SetHotKey(ExpandButton, GEM_PGUP, 0, true);

	ContractButton = GetControl<Button>(MessageWindow, 3);
	SetFlags(ContractButton, IE_GUI_VIEW_INVISIBLE | IE_GUI_VIEW_DISABLED, BitOp::NAND);
	SetResizeFlags(ContractButton, IE_GUI_VIEW_RESIZE_BOTTOM);
	SetHotKey(ContractButton, GEM_PGDOWN, 0, true);

	OnPress(ContractButton, [](Control*) { OnDecreaseSize(); });
	OnPress(ExpandButton, [](Control*) { OnIncreaseSize(); });

	auto [GSFlags, Expand] = GetGSFlags();
	if (init) {
		SetMWSize(int(Expand), GSFlags);
		if (GSFlags & GS_OPTIONPANE) {
			ToggleWindowMinimize(GemRB::GetView<Window>("OPTWIN"));
		} else {
			ToggleActionbarClock(false);
		}
		if (GSFlags & GS_PORTRAITPANE) {
			ToggleWindowMinimize(GemRB::GetView<Window>("PORTWIN"));
		}
	} else {
		if (Expand == GS_LARGEDIALOG) {
			if (MTARestoreSize && (GSFlags & GS_DIALOG) == 0) {
				SetMWSize(*MTARestoreSize, GSFlags);
				MTARestoreSize.reset();
			} else {
				SetDisabled(ExpandButton, true);
			}
		} else if (GSFlags & GS_DIALOG) {
			MTARestoreSize = int(Expand);
			// a dialogue is running, setting messagewindow size to maximum
			SetMWSize(GS_LARGEDIALOG, GSFlags);
		} else if (Expand == GS_SMALLDIALOG) {
			SetFlags(ContractButton, IE_GUI_VIEW_INVISIBLE | IE_GUI_VIEW_DISABLED, BitOp::OR);
		}
	}
}

}
