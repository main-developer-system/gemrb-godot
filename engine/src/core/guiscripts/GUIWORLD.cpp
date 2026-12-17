// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/GUIWORLD.py: the dialog flow's windows (continue/end button), and
// GUIScripts/bg2/Game.py's EnterGame. The death windows come with the GUIWORLD rest.
#include "GUIScripts.h"

#include "Game.h"
#include "Interface.h"

namespace ie::gs {

namespace GUIWORLD {

using namespace GUIClasses;

static Window* ContinueWindow = nullptr;

Window* OpenDialogButton(ScriptingId id)
{
	Window* window = GemRB::LoadWindow(id, GUICommon::GetWindowPack());
	if (!window) return nullptr;
	SetFlags(window, IE_GUI_VIEW_IGNORE_EVENTS, BitOp::OR);

	const View* MsgWin = GemRB::GetView("MSGWIN");

	const Region frame = GetFrame(MsgWin);
	int offset = 0;
	if (GameCheck::IsGemRBDemo()) {
		offset = GetFrame(window).h;
	}
	SetPos(window, frame.x, frame.y + frame.h - offset);

	// Dialog button shouldnt be in front
	View* win = GemRB::GetView("OPTWIN");
	if (win) {
		Focus(win);
	}
	win = GemRB::GetView("PORTWIN");
	if (win) {
		Focus(win);
	}

	return window;
}

void DialogStarted()
{
	// try to force-close anything which is open
	RunPending("GUICommonWindows", "CloseTopWindow");
	RunPending("Container", "CloseContainerWindow");

	// opening control size to maximum, enabling dialog window
	CommonWindow::SetGameGUIHidden(false);
	GemRB::GameSetScreenFlags(GS_DIALOG, BitOp::OR);

	ContinueWindow = OpenDialogButton(9);
}

void DialogEnded()
{
	RunPending("ActionsWindow", "UpdateActionsWindow");
	if (!ContinueWindow) {
		return;
	}

	// reset the global hotkey, so it doesn't interfere with console use afterwards
	ClearHotKey(GetControl(ContinueWindow, 0), true);
	Close(ContinueWindow);
	ContinueWindow = nullptr;
}

void CloseContinueWindow()
{
	// don't close the actual window now to avoid flickering: we might still want it open
	GemRB::SetVar("DialogChoose", GemRB::GetVar("DialogOption"));
}

void NextDialogState()
{
	if (!ContinueWindow) {
		return;
	}

	Control* button = GetControl(ContinueWindow, 0);
	SetVisible(button, false);
	SetDisabled(button, true);
	Focus(GemRB::GetView("MSGWIN"));
}

void OpenEndMessageWindow()
{
	Control* button = GetControl(ContinueWindow, 0);
	SetVisible(button, true);
	SetDisabled(button, false);
	ieStrRef EndDLGStrref = ieStrRef(9371);
	if (GameCheck::IsGemRBDemo()) {
		EndDLGStrref = ieStrRef(67);
	}
	SetText(button, EndDLGStrref);
	OnPress(button, [](Control*) { CloseContinueWindow(); });
	SetFlags(button, IE_GUI_BUTTON_NO_TOOLTIP, BitOp::OR);
	MakeDefault(button, true);
}

void OpenContinueMessageWindow()
{
	// continue button
	Control* button = GetControl(ContinueWindow, 0);
	SetVisible(button, true);
	SetDisabled(button, false);
	Focus(ContinueWindow);
	ieStrRef ContinueStrref = ieStrRef(9372);
	if (GameCheck::IsGemRBDemo()) {
		ContinueStrref = ieStrRef(66);
	}
	SetText(button, ContinueStrref);
	OnPress(button, [](Control*) { CloseContinueWindow(); });
	SetFlags(button, IE_GUI_BUTTON_NO_TOOLTIP, BitOp::OR);
	MakeDefault(button, true);
}

}

namespace Game {

// GUIScripts/bg2/Game.py
void EnterGame()
{
	GemRB::GameSetPartySize(int(GemRB::GetVar("MaxPartySize"))); // GameCheck.MAX_PARTY_SIZE
	GemRB::GameSetProtagonistMode(1);

	MessageWindow::OnLoad();
}

}

}
