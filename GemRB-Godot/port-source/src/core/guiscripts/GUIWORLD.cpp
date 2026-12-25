// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/GUIWORLD.py: the dialog flow's windows (continue/end button), and
// GUIScripts/bg2/Game.py's EnterGame.
#include "GUIScripts.h"

#include "Game.h"
#include "GameControl.h"
#include "Interface.h"
#include "TextArea.h"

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
	GUICommonWindows::CloseTopWindow();
	GUIContainer::CloseContainerWindow();

	// opening control size to maximum, enabling dialog window
	CommonWindow::SetGameGUIHidden(false);
	GemRB::GameSetScreenFlags(GS_DIALOG, BitOp::OR);

	ContinueWindow = OpenDialogButton(9);
}

void DialogEnded()
{
	ActionsWindow::UpdateActionsWindow();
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

static void QuitPress()
{
	GemRB::QuitGame();
	core->SetNextScript("Start");
}

static void LoadPress()
{
	GemRB::QuitGame();
	core->SetNextScript("GUILOAD");
}

static void DeathWindowEnd()
{
	// playing death movie before continuing
	if (!GameCheck::IsIWD1()) {
		core->PlayMovie("deathand");
	}
	GemRB::GamePause(1, 3);

	Window* window = GemRB::LoadWindow(17, GUICommon::GetWindowPack(), Window::WindowPosition(WINDOW_BOTTOM | WINDOW_HCENTER));
	if (!window) return;

	// reason for death
	SetText(GetControl(window, 0x0fffffff), ieStrRef(16498));

	// load
	Control* button = GetControl(window, 1);
	SetText(button, ieStrRef(15590));
	OnPress(button, [](Control*) { LoadPress(); });

	// quit
	button = GetControl(window, 2);
	SetText(button, ieStrRef(15417));
	OnPress(button, [](Control*) { QuitPress(); });

	window->DisplayModal(Window::ModalShadow::Gray);
}

void DeathWindow()
{
	// break out of any cutscenes, so we get mouse input back
	// can also happen in "cutscene lite" mode, eg. with wk spirit warrior dream #715
	core->SetCutSceneMode(false);
	GemRB::ExecuteString("SetCursorState(0)");
	if (GameCheck::IsIWD1()) {
		// no death movie, but music is changed
		GemRB::LoadMusicPL("Theme.mus", true);
	}
	CommonWindow::SetGameGUIHidden(true);
	GemRB::SetTimedEvent(DeathWindowEnd, 10, true);
}

}

namespace CommonWindow {

void ToggleGUIHidden()
{
	SetGameGUIHidden(!IsGameGUIHidden());
}

// Toggles the portraits pane
void PortraitPanePress()
{
	GemRB::GameSetScreenFlags(GS_PORTRAITPANE, GemRB::GetGUIFlags() & GS_PORTRAITPANE ? BitOp::NAND : BitOp::OR);
}

}

namespace GUICommon {

void LocationPressed()
{
	const ie::Game* game = core->GetGame();
	const GameControl* gc = core->GetGameControl();
	if (!game || !gc) return;
	const Point mouse = gc->GameMousePos();
	if (TextArea* messages = GemRB::GetView<TextArea>("MsgSys", 0)) {
		messages->AppendText(StringFromUtf8(std::format("[color=ff0000]Mouse:[/color] x={}, y={}\n[color=ff0000]Area:[/color] {}\n", mouse.x, mouse.y, game->CurrentArea)));
	} else {
		fmt::println("{} [{}.{}]\n", game->CurrentArea, mouse.x, mouse.y);
	}
}

}

namespace MenuWindow {

using namespace GUIClasses;

void OnLockViewPress()
{
	static int counter = 1;
	GameControl* gc = core->GetGameControl();
	if (!gc) return;
	gc->SetScreenFlags(ScreenFlags::CenterOnActor, BitOp::XOR);
	gc->SetScreenFlags(ScreenFlags::AlwaysCenter, BitOp::XOR);

	Button* button = GetControl<Button>(GemRB::GetView<Window>("OPTWIN"), 0);
	// no way to get the screen flags
	if (counter % 2) {
		// unlock
		SetTooltip(button, ieStrRef(41648));
		SetState(button, IE_GUI_BUTTON_SELECTED); // dont ask
	} else {
		// lock
		SetTooltip(button, ieStrRef(41647));
		SetState(button, IE_GUI_BUTTON_NORMAL);
	}
	counter += 1;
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
