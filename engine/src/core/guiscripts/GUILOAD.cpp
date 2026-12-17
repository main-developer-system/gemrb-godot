// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/GUILOAD.py: the load window, its delete confirmation, the "abandon the
// running game" message, and the quick load; with the GemRB bindings they call (LoadGame,
// EnterGame, QuitGame, HardEndPL).
#include "GUIScripts.h"
#include "GUIDefines.h"

#include "Button.h"
#include "Interface.h"
#include "MusicMgr.h"
#include "SaveGameIterator.h"
#include "Window.h"

namespace ie::gs {

using namespace GUIClasses;

namespace GemRB {
// GemRB_LoadGame
void LoadGame(const Holder<ie::SaveGame>& save, int VersionOverride)
{
	core->SetupLoadGame(save, static_cast<GAMVersion>(VersionOverride));
}

// GemRB_EnterGame
void EnterGame()
{
	core->QuitFlag |= QF_ENTERGAME;
}

// GemRB_QuitGame
void QuitGame()
{
	core->QuitFlag = QF_QUITGAME;
}

// GemRB_HardEndPL
void HardEndPL()
{
	core->GetMusicMgr()->HardEnd();
}
}

namespace GUILOAD {

static Window* LoadWindow = nullptr;
static std::vector<Holder<SaveGame>> Games;
static Control* ScrollBar = nullptr;
static Window* ConfirmWindow = nullptr;

static int MaxPartySize()
{
	return int(GemRB::GetVar("MaxPartySize")); // GameCheck.MAX_PARTY_SIZE
}

static void ScrollBarUpdated(Control* sb);
static void LoadGamePress(Control::value_t value);
static void DeleteGamePress(Control* btn);

void OnLoad()
{
	if (GameCheck::IsIWD1()) {
		GemRB::SetVar("PlayMode", 0); // old code, not sure if needed
	}

	GUICommon::SetSaveDir();
	Window* window = LoadWindow = GemRB::LoadWindow(0, "GUILOAD");
	Button* CancelButton = GetControl<Button>(window, 34);
	SetText(CancelButton, ieStrRef(13727));
	OnPress(CancelButton, [](Control*) {
		if (LoadWindow) {
			LoadWindow->Close();
			LoadWindow = nullptr;
		}
	});
	MakeEscape(CancelButton);

	const int partyCols = std::min(6, MaxPartySize());
	for (int i = 0; i < 4; i++) {
		Button* button = GetControl<Button>(window, ScriptingId(26 + i));
		SetText(button, ieStrRef(15590));
		OnPress(button, [](Control* btn) { LoadGamePress(GetValue(btn)); });
		SetState(button, IE_GUI_BUTTON_DISABLED);
		button->SetValue(Control::value_t(i));

		button = GetControl<Button>(window, ScriptingId(30 + i));
		SetText(button, ieStrRef(13957));
		OnPress(button, [](Control* btn) { DeleteGamePress(btn); });
		SetState(button, IE_GUI_BUTTON_DISABLED);
		button->SetValue(Control::value_t(i));

		// area previews
		button = GetControl<Button>(window, ScriptingId(1 + i));
		SetState(button, IE_GUI_BUTTON_LOCKED);
		SetFlags(button, IE_GUI_BUTTON_NO_IMAGE | IE_GUI_BUTTON_PICTURE, BitOp::SET);

		// PC portraits
		for (int j = 0; j < partyCols; j++) {
			button = GetControl<Button>(window, ScriptingId(40 + i * partyCols + j));
			SetState(button, IE_GUI_BUTTON_LOCKED);
			SetFlags(button, IE_GUI_BUTTON_NO_IMAGE | IE_GUI_BUTTON_PICTURE, BitOp::SET);
		}
	}

	ScrollBar = GetControl(window, 25);
	SetAction(ScrollBar, [](Control* sb) { ScrollBarUpdated(sb); }, Control::ValueChange);
	Games = GemRB::GetSaveGames();
	const int TopIndex = std::max(0, int(Games.size()) - 4);
	SetVarAssoc(ScrollBar, "TopIndex", Control::value_t(TopIndex), 0, Control::value_t(TopIndex));
	window->SetEventProxy(ScrollBar);
	Focus(window);
}

static void ScrollBarUpdated(Control* sb)
{
	Window* window = LoadWindow;
	const int partyCols = std::min(6, MaxPartySize());
	for (int i = 0; i < 4; i++) {
		const int ActPos = int(GetValue(sb)) + i;

		Button* Button1 = GetControl<Button>(window, ScriptingId(26 + i));
		Button* Button2 = GetControl<Button>(window, ScriptingId(30 + i));
		Button* PreviewButton = GetControl<Button>(window, ScriptingId(1 + i));
		String SlotName;
		String SlotDate;
		if (ActPos < int(Games.size())) {
			SetState(Button1, IE_GUI_BUTTON_ENABLED);
			SetState(Button2, IE_GUI_BUTTON_ENABLED);
			SlotName = Games[ActPos]->GetName();
			SlotDate = StringFromUtf8(Games[ActPos]->GetGameDate());
			if (GameCheck::IsBG1()) {
				const String chapter0 = core->GetToken("CHAPTER0");
				const ieStrRef ChapterTitle = ieStrRef(16202 + std::stoi(std::string(chapter0.begin(), chapter0.end())));
				SlotDate = GemRB::GetString(ChapterTitle) + u". " + SlotDate;
			}
			SetPicture(PreviewButton, Games[ActPos]->GetPreview());
		} else {
			SetState(Button1, IE_GUI_BUTTON_DISABLED);
			SetState(Button2, IE_GUI_BUTTON_DISABLED);
			SetPicture(PreviewButton, nullptr);
		}

		SetText(GetControl(window, ScriptingId(0x10000008 + i)), SlotName);
		SetText(GetControl(window, ScriptingId(0x10000010 + i)), SlotDate);

		for (int j = 0; j < partyCols; j++) {
			Button* button = GetControl<Button>(window, ScriptingId(40 + i * partyCols + j));
			if (ActPos < int(Games.size())) {
				SetPicture(button, Games[ActPos]->GetPortrait(j));
			} else {
				SetPicture(button, nullptr);
			}
		}
	}
}

static void OpenLoadMsgWindow(Control::value_t value)
{
	Window* LoadMsgWindow = GemRB::LoadWindow(4, "GUIOPT");
	SetFlags(LoadMsgWindow, WF_BORDERLESS, BitOp::OR);

	Button* button = GetControl<Button>(LoadMsgWindow, 0);
	SetText(button, ieStrRef(15590));
	OnPress(button, [value](Control*) {
		// AbandonGame
		GemRB::QuitGame();
		core->SetTimer([value]() { LoadGamePress(value); }, 0, 0);
	});
	MakeDefault(button);

	button = GetControl<Button>(LoadMsgWindow, 1);
	SetText(button, GUIOPTControls::STR_OPT_CANCEL());
	OnPress(button, [LoadMsgWindow](Control*) { LoadMsgWindow->Close(); });
	MakeEscape(button);

	SetText(GetControl(LoadMsgWindow, 3), ieStrRef(19531));
	LoadMsgWindow->DisplayModal(Window::ModalShadow::Gray);
}

static void LoadGamePress(Control::value_t value)
{
	if (GemRB::GetView("GC")) { // FIXME: is this the best way to know if we are ingame?
		OpenLoadMsgWindow(value);
		return;
	}

	const size_t Pos = size_t(GemRB::GetVar("TopIndex") + value);
	GemRB::LoadGame(Games[Pos], 0);
	if (GameCheck::IsIWD1()) {
		// GemRB.SetNextScript ("PartyFormation")
		core->SetNextScript("PartyFormation");
	} else {
		// LoadScreen.StartLoadScreen (): the loading screen is not ported yet
		RunPending("LoadScreen", "StartLoadScreen");
		GemRB::EnterGame();
		GemRB::HardEndPL();
	}
}

static Holder<SaveGame> GetQuickLoadSlot()
{
	Games = GemRB::GetSaveGames();
	Holder<SaveGame> QuickLoadSlot;
	int idx = 0;
	for (const auto& game : Games) {
		const int Slotname = game->GetSaveID();
		if (Slotname == 1 || (Slotname > 1 && idx == 1)) {
			QuickLoadSlot = game;
			break;
		}
		idx = idx + 1;
	}
	return QuickLoadSlot;
}

void QuickLoadPressed()
{
	Holder<SaveGame> QuickLoadSlot = GetQuickLoadSlot();
	if (QuickLoadSlot) {
		GUIContainer::CloseContainerWindow();
		// LoadScreen.StartLoadScreen (): the loading screen is not ported yet
		RunPending("LoadScreen", "StartLoadScreen");
		GemRB::LoadGame(QuickLoadSlot, 0);
		GemRB::EnterGame();
	}
}

static void DeleteGameConfirm(Control::value_t value)
{
	int TopIndex = int(GemRB::GetVar("TopIndex"));
	const size_t Pos = size_t(TopIndex) + size_t(value);
	GemRB::DeleteSaveGame(Games[Pos]);
	Games.erase(Games.begin() + std::ptrdiff_t(Pos));
	if (TopIndex > 0) {
		TopIndex = TopIndex - 1;
	}
	SetVarAssoc(ScrollBar, "TopIndex", Control::value_t(TopIndex), 0, Control::value_t(std::max(0, int(Games.size()) - 4)));
	if (ConfirmWindow) {
		ConfirmWindow->Close();
		ConfirmWindow = nullptr;
	}
	Focus(LoadWindow);
}

static void DeleteGameCancel()
{
	if (ConfirmWindow) {
		ConfirmWindow->Close();
		ConfirmWindow = nullptr;
	}
	Focus(LoadWindow);
}

static void DeleteGamePress(Control* btn)
{
	ConfirmWindow = GemRB::LoadWindow(1, "GUILOAD");
	SetFlags(ConfirmWindow, WF_ALPHA_CHANNEL, BitOp::OR);
	SetText(GetControl(ConfirmWindow, 0), ieStrRef(15305));
	Button* DeleteButton = GetControl<Button>(ConfirmWindow, 1);
	SetText(DeleteButton, ieStrRef(13957));
	const Control::value_t value = GetValue(btn);
	OnPress(DeleteButton, [value](Control*) { DeleteGameConfirm(value); });
	DeleteButton->SetValue(value);
	Button* CancelButton = GetControl<Button>(ConfirmWindow, 2);
	SetText(CancelButton, ieStrRef(13727));
	OnPress(CancelButton, [](Control*) { DeleteGameCancel(); });
	MakeEscape(CancelButton);
	ConfirmWindow->DisplayModal(Window::ModalShadow::Gray);
}

}
}
