// SPDX-FileCopyrightText: 2022 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/PartyReform.py: the window that sends party members away, opened from
// the record screen and when the party has grown too large.
#include "CharGen.h"
#include "GUIDefines.h"

#include "Button.h"
#include "ie_stats.h"

namespace ie::gs {

using namespace GUIClasses;

namespace PartyReform {

static WindowRef ReformWindow;
static WindowRef ConfirmWindow;

static void RemovePlayer(int select)
{
	ScriptingId winID = 25;
	if (GameCheck::IsHOW()) {
		winID = 0; // at least in guiw08, this is the correct window
	} else if (GameCheck::IsPST()) {
		winID = 26; // so we get two buttons
	}
	Window* win = GemRB::LoadWindow(winID, GUICommon::GetWindowPack(), Window::WindowPosition(WINDOW_BOTTOM | WINDOW_HCENTER));
	ConfirmWindow = win;

	// are you sure
	SetText(GetControl(win, 0x0fffffff), ieStrRef(GameCheck::IsPST() ? 28071 : 17518));

	// confirm
	Button* button = GetControl<Button>(win, 1);
	SetText(button, ieStrRef(GameCheck::IsPST() ? 42514 : 17507));
	OnPress(button, [select](Control*) {
		GemRB::LeaveParty(select, GameCheck::IsBG2OrEE() ? 2 : GameCheck::IsBG1() ? 1 : 0);
		ConfirmWindow.Close();
		ReformWindow.Close();
	});
	MakeDefault(button);

	// cancel
	button = GetControl<Button>(win, 2);
	SetText(button, ieStrRef(GameCheck::IsPST() ? 4196 : 13727));
	OnPress(button, [](Control*) { ConfirmWindow.Close(); });
	MakeEscape(button);
}

static void UpdateReformWindow(Window* win, int select)
{
	const int needToDrop = std::max(0, GemRB::GetPartySize() - int(GemRB::GetVar("MaxPartySize")));

	// excess player number
	SetText(GetControl(win, 0x1000000f), ToText(needToDrop));

	// done
	SetState(GetControl<Button>(win, 8), needToDrop ? IE_GUI_BUTTON_DISABLED : IE_GUI_BUTTON_ENABLED);

	// remove
	Button* remove = GetControl<Button>(win, 15);
	SetText(remove, ieStrRef(GameCheck::IsPST() ? 42514 : 17507));
	if (!(GemRB::GetPlayerStat(select, IE_MC_FLAGS) & MC_EXPORTABLE)) {
		OnPress(remove, [select](Control*) { RemovePlayer(select); });
	}

	bool canRemove = false;
	for (Button* button : PortraitWindow::GetPortraitButtons(win, 1)) {
		const int pc = int(GetValue(button));
		if (pc > GemRB::GetPartySize()) {
			// GemRB stops at the first one, which leaves the rest showing empty frames
			SetVisible(button, false);
			continue;
		}

		if (GemRB::GetPlayerStat(pc, IE_MC_FLAGS) & MC_EXPORTABLE) {
			SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::SET);
			SetState(button, IE_GUI_BUTTON_LOCKED);
		} else {
			canRemove = true;
			SetState(button, select ? IE_GUI_BUTTON_ENABLED : IE_GUI_BUTTON_DISABLED);
			EnableBorder(button, PortraitWindow::FRAME_PC_SELECTED, select == pc);
		}

		SetVisible(button, true);
		SetPicture(button, GemRB::GetPlayerPortrait(pc, 1), ResRef()) /* a creature without a portrait shows none: its Sprite is None, which clears the picture before the default is looked at */;
	}

	// if nobody can be removed, just close the window
	if (!canRemove) win->Close();
}

void OpenReformPartyWindow()
{
	const bool hideFlag = CommonWindow::IsGameGUIHidden();

	Window* win = GemRB::LoadWindow(24, GUICommon::GetWindowPack(), Window::WindowPosition(WINDOW_HCENTER | WINDOW_BOTTOM));
	ReformWindow = win;
	AddAlias(win, "WIN_REFORM", 0);

	// PC portraits
	for (Button* button : PortraitWindow::GetPortraitButtons(win, 1)) {
		SetFlags(button, IE_GUI_BUTTON_PICTURE | IE_GUI_BUTTON_ALIGN_BOTTOM | IE_GUI_BUTTON_ALIGN_LEFT, BitOp::SET);
		const Region frame = GetInsetFrame(button, 1, 1, 2, 2);
		SetBorder(button, PortraitWindow::FRAME_PC_SELECTED, Color(0, 255, 0, 255), false, false, &frame);
		OnPress(button, [](Control* btn) { UpdateReformWindow(ReformWindow.Get(), int(GetValue(btn))); });
	}

	// Done
	Button* done = GetControl<Button>(win, 8);
	SetText(done, ieStrRef(GameCheck::IsPST() ? 1403 : 11973));
	OnPress(done, [](Control*) { ReformWindow.Close(); });
	// deliberately (re)bind escape, so it doesn't close the window if there is party overflow to resolve
	MakeEscape(done);

	CommonWindow::SetGameGUIHidden(hideFlag);
	win->DisplayModal(Window::ModalShadow::Gray);

	UpdateReformWindow(win, 1);
}

}

}
