// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/GUISAVE.py: the save window, its confirm and delete windows and the
// quick save, with the GemRB bindings they call (GetGamePreview, GetSaveGames, SaveGame,
// DeleteSaveGame, CanSave).
#include "GUIScripts.h"
#include "GUIDefines.h"

#include "Button.h"
#include "Game.h"
#include "Interface.h"
#include "SaveGameIterator.h"
#include "TextEdit.h"
#include "Window.h"
#include "WindowManager.h"

namespace ie::gs {

using namespace GUIClasses;

namespace GemRB {

// GemRB_GetGamePreview
Holder<Sprite2D> GetGamePreview()
{
	// we need this also for new saves, where the preview has not been generated yet
	// it's done as part of the saving process and results in a file, so creating a temporary
	// save just to grab its screenshot is overkill
	WindowManager* wm = core->GetWindowManager();
	if (!wm) return nullptr;

	// scale down to get more of the screen and reduce the size
	return wm->GetScreenshotPreview();
}

// GemRB_GetSaveGames
std::vector<Holder<ie::SaveGame>> GetSaveGames()
{
	return core->GetSaveGameIterator()->GetSaveGames();
}

// GemRB_SaveGame (a save object and a name, or a quick-save slot)
int SaveGame(const Holder<ie::SaveGame>& save, const String& folder, int Version, Holder<Sprite2D> areaPic)
{
	ie::Game* game = core->GetGame();
	if (!game) throw std::runtime_error("No game loaded!");
	const auto& sgip = core->GetSaveGameIterator();

	// close any container first, so empty piles don't cause problems
	core->CloseCurrentContainer();

	if (Version > 0) {
		game->version = static_cast<GAMVersion>(Version);
	}
	return sgip->CreateSaveGame(save, folder, std::move(areaPic));
}

int SaveGame(int slot, int Version, Holder<Sprite2D> areaPic)
{
	ie::Game* game = core->GetGame();
	if (!game) throw std::runtime_error("No game loaded!");
	const auto& sgip = core->GetSaveGameIterator();

	// close any container first, so empty piles don't cause problems
	core->CloseCurrentContainer();

	if (Version > 0) {
		game->version = static_cast<GAMVersion>(Version);
	}
	return sgip->CreateSaveGame(slot, core->config.MultipleQuickSaves, std::move(areaPic));
}

// GemRB_DeleteSaveGame
void DeleteSaveGame(const Holder<ie::SaveGame>& game)
{
	core->GetSaveGameIterator()->DeleteSaveGame(game);
}

// GemRB_CanSave
bool CanSave()
{
	return SaveGameIterator::CanSave() == 0;
}

}

namespace GUICommon {
// GUICommon.SetSaveDir
void SetSaveDir()
{
	if (GameCheck::IsIWD1() || GameCheck::IsIWD2()) {
		GemRB::SetToken("SaveDir", u"mpsave");
	} else if (GameCheck::IsBG1() && GemRB::GetVar("PlayMode") == 1) {
		GemRB::SetToken("SaveDir", u"mpsave");
	} else {
		GemRB::SetToken("SaveDir", u"save");
	}
}
}

namespace GUISAVE {

static Window* SaveWindow = nullptr;
static Window* ConfirmWindow = nullptr;
static Button* SaveButton = nullptr;
static std::vector<Holder<SaveGame>> Games;
static Holder<Sprite2D> CurrentPreview;
static Control* ScrollBar = nullptr;
static const std::array<ieStrRef, 10> str_chapter = { ieStrRef(48007), ieStrRef(48006), ieStrRef(16205), ieStrRef(16206), ieStrRef(16207), ieStrRef(16208), ieStrRef(16209), ieStrRef(71020), ieStrRef(71021), ieStrRef(71022) };
static int num_rows = 4;
static std::array<ScriptingId, 13> ctrl_offset = { 26, 30, 40, 0x10000008, 0x10000010, 25, 34, 3, 0x10000004, 40, 7, 8, 2 };
static int sav_version = 0;
struct Strs {
	ieStrRef cancel, save, del, empty, overwrite, yousure;
};
static Strs strs = { ieStrRef(13727), ieStrRef(15588), ieStrRef(13957), ieStrRef(15304), ieStrRef(15306), ieStrRef(15305) };

static int MaxPartySize()
{
	return int(GemRB::GetVar("MaxPartySize")); // GameCheck.MAX_PARTY_SIZE
}

static void CloseSaveWindow();
static void OpenConfirmWindow(Control* btn);
static void DeleteGamePress(Control* btn);
static void ScrollBarPress();

void OpenSaveWindow()
{
	View* GameWin = GemRB::GetView("GAMEWIN");
	SetDisabled(GameWin, false);
	CurrentPreview = GemRB::GetGamePreview();
	SetDisabled(GameWin, true);

	if (GameCheck::IsIWD2()) {
		num_rows = 5;
		ctrl_offset = { 55, 60, 25, 0x10000005, 0x1000000a, 23, 22, 3, 0x10000004, 40, 7, 8, 2 };
		sav_version = 22;
	} else if (GameCheck::IsPST()) {
		ctrl_offset = { 14, 18, 22, 0x10000004, 0x10000008, 13, 46, 1, 0x10000002, 6, 4, 5, 3 };
		strs = { ieStrRef(4196), ieStrRef(28645), ieStrRef(28640), ieStrRef(28647), ieStrRef(28644), ieStrRef(28639) };
	}

	Window* window = SaveWindow = GemRB::LoadWindow(0, "GUISAVE");

	Button* CancelButton = GetControl<Button>(window, ctrl_offset[6]);
	SetText(CancelButton, strs.cancel);
	OnPress(CancelButton, [](Control*) { CloseSaveWindow(); });
	MakeEscape(CancelButton);

	const int partyCols = std::min(6, MaxPartySize());
	for (int i = 0; i < num_rows; i++) {
		Button* button = GetControl<Button>(window, ScriptingId(ctrl_offset[0] + i));
		SetText(button, strs.save);
		OnPress(button, [](Control* btn) { OpenConfirmWindow(btn); });
		SetState(button, IE_GUI_BUTTON_DISABLED);
		button->SetValue(Control::value_t(i));

		button = GetControl<Button>(window, ScriptingId(ctrl_offset[1] + i));
		SetText(button, strs.del);
		OnPress(button, [](Control* btn) { DeleteGamePress(btn); });
		SetState(button, IE_GUI_BUTTON_DISABLED);
		button->SetValue(Control::value_t(i));

		// area previews
		button = GetControl<Button>(window, ScriptingId(1 + i));
		SetState(button, IE_GUI_BUTTON_LOCKED);
		SetFlags(button, IE_GUI_BUTTON_NO_IMAGE | IE_GUI_BUTTON_PICTURE, BitOp::SET);

		// PC portraits
		for (int j = 0; j < partyCols; j++) {
			button = GetControl<Button>(window, ScriptingId(ctrl_offset[2] + i * partyCols + j));
			SetState(button, IE_GUI_BUTTON_LOCKED);
			SetFlags(button, IE_GUI_BUTTON_NO_IMAGE | IE_GUI_BUTTON_PICTURE, BitOp::SET);
			if (GameCheck::IsIWD2()) {
				SetSize(button, 21, 21);
			}
		}
	}

	ScrollBar = GetControl(window, ctrl_offset[5]);
	SetAction(ScrollBar, [](Control*) { ScrollBarPress(); }, Control::ValueChange);
	GUICommon::SetSaveDir();
	Games = GemRB::GetSaveGames();
	const int TopIndex = std::max(0, int(Games.size()) - num_rows + 1); //one more for the 'new game'
	SetVarAssoc(ScrollBar, "TopIndex", Control::value_t(TopIndex), 0, Control::value_t(TopIndex));
	window->SetEventProxy(ScrollBar);
	ScrollBarPress();
	Focus(window);
}

static String GetSaveTime(size_t Pos)
{
	String GameDate = StringFromUtf8(Games[Pos]->GetGameDate());
	if (GameCheck::IsBG2OrEE()) {
		const ieDword Chapter = GemRB::GetGameVar("CHAPTER") & 0x7fffffff;
		// Python's str_chapter[Chapter-1]: chapter 0 (before the first is set) wraps to the last entry
		const int idx = int(Chapter) - 1;
		const size_t at = idx < 0 ? str_chapter.size() + size_t(idx) % str_chapter.size() : size_t(idx);
		if (at < str_chapter.size()) {
			GameDate = GemRB::GetString(str_chapter[at]) + u" " + GameDate;
		} else {
			Log(ERROR, "GUISAVE", "list index out of range: chapter {}", Chapter); // Python's IndexError
		}
	} else if (GameCheck::IsBG1()) {
		const String chapter0 = core->GetToken("CHAPTER0");
		const ieStrRef ChapterTitle = ieStrRef(16202 + std::stoi(std::string(chapter0.begin(), chapter0.end())));
		GameDate = GemRB::GetString(ChapterTitle) + u". " + GameDate;
	}
	return GameDate;
}

static void ScrollBarPress()
{
	Window* window = SaveWindow;
	//draw load game portraits
	const int Pos = int(GemRB::GetVar("TopIndex"));
	const int partyCols = std::min(6, MaxPartySize());
	for (int i = 0; i < num_rows; i++) {
		const int ActPos = Pos + i;

		Button* Button1 = GetControl<Button>(window, ScriptingId(ctrl_offset[0] + i));
		Button* Button2 = GetControl<Button>(window, ScriptingId(ctrl_offset[1] + i));
		if (ActPos <= int(Games.size())) {
			SetState(Button1, IE_GUI_BUTTON_ENABLED);
		} else {
			SetState(Button1, IE_GUI_BUTTON_DISABLED);
		}

		String Slotname;
		String Slottime;
		if (ActPos < int(Games.size())) {
			Slotname = Games[ActPos]->GetName();
			Slottime = GetSaveTime(size_t(ActPos));
			SetState(Button2, IE_GUI_BUTTON_ENABLED);
		} else if (ActPos == int(Games.size())) {
			Slotname = GemRB::GetString(strs.empty);
			SetState(Button2, IE_GUI_BUTTON_DISABLED);
		} else {
			SetState(Button2, IE_GUI_BUTTON_DISABLED);
		}

		SetText(GetControl(window, ScriptingId(ctrl_offset[3] + i)), Slotname);
		SetText(GetControl(window, ScriptingId(ctrl_offset[4] + i)), Slottime);

		Button* button = GetControl<Button>(window, ScriptingId(1 + i));
		if (ActPos < int(Games.size())) {
			SetPicture(button, Games[ActPos]->GetPreview());
		} else {
			SetPicture(button, nullptr);
		}

		for (int j = 0; j < partyCols; j++) {
			button = GetControl<Button>(window, ScriptingId(ctrl_offset[2] + i * partyCols + j));
			if (ActPos < int(Games.size())) {
				SetPicture(button, Games[ActPos]->GetPortrait(j));
			} else {
				SetPicture(button, nullptr);
			}
		}
	}
}

void QuickSavePressed()
{
	if (!GemRB::CanSave()) {
		return;
	}

	int Slot = 1;
	GUICommon::SetSaveDir();
	if (GameCheck::IsTOB()) {
		Slot = 4;
	}
	GemRB::SaveGame(Slot, -1, GemRB::GetGamePreview());
}

static void CloseConfirmWindow()
{
	if (ConfirmWindow) {
		ConfirmWindow->Close();
		ConfirmWindow = nullptr;
	}
	Focus(SaveWindow);
}

static void ConfirmedSaveGame(size_t Pos)
{
	Control* Label = GetControl(ConfirmWindow, ctrl_offset[7]);
	String Slotname = Label->QueryText();
	std::replace(Slotname.begin(), Slotname.end(), u'/', u'|'); // can't have path separators in the name
	// Save game
	if (Slotname.empty()) {
		return;
	}
	CloseConfirmWindow();
	CloseSaveWindow();
	GUICommonWindows::CloseTopWindow();

	Holder<SaveGame> game;
	if (Pos < Games.size()) {
		game = Games[Pos];
	}
	GemRB::SaveGame(game, Slotname, sav_version, CurrentPreview);
}

static void EditChange(Control* NameField)
{
	const String Name = NameField->QueryText();
	if (Name.empty()) {
		SetState(SaveButton, IE_GUI_BUTTON_DISABLED);
	} else {
		SetState(SaveButton, IE_GUI_BUTTON_ENABLED);
	}
}

static void OpenConfirmWindow(Control* btn)
{
	const size_t Pos = size_t(GemRB::GetVar("TopIndex") + GetValue(btn));
	ConfirmWindow = GemRB::LoadWindow(1, "GUISAVE");
	Button* AreaPreview = GetControl<Button>(ConfirmWindow, 0);

	String Slotname;
	String GameDate;
	ieStrRef save_strref;
	if (Pos < Games.size()) {
		Slotname = Games[Pos]->GetName();
		save_strref = strs.overwrite;
		GameDate = GetSaveTime(Pos);
		if (AreaPreview) {
			SetPicture(AreaPreview, Games[Pos]->GetPreview());
		}
	} else {
		save_strref = strs.save;
		if (AreaPreview) {
			SetPicture(AreaPreview, CurrentPreview);
		}
	}

	Control* NameField = GetControl(ConfirmWindow, ctrl_offset[7]);
	SetText(NameField, Slotname);
	SetAction(NameField, [](Control* c) { EditChange(c); }, Control::ValueChange);

	SetText(GetControl(ConfirmWindow, ctrl_offset[8]), GameDate);

	// PST portraits
	for (int j = 0; j < std::min(6, MaxPartySize()); j++) {
		Button* Portrait = GetControl<Button>(ConfirmWindow, ScriptingId(ctrl_offset[9] + j));
		if (!Portrait) {
			continue;
		}
		if (Pos < Games.size()) {
			SetPicture(Portrait, Games[Pos]->GetPortrait(j));
		} else {
			SetPicture(Portrait, nullptr);
		}
	}

	SaveButton = GetControl<Button>(ConfirmWindow, ctrl_offset[10]);
	SetText(SaveButton, save_strref);
	OnPress(SaveButton, [Pos](Control*) { ConfirmedSaveGame(Pos); });
	MakeDefault(SaveButton);
	if (Slotname.empty()) {
		SetState(SaveButton, IE_GUI_BUTTON_DISABLED);
	}

	Button* CancelButton = GetControl<Button>(ConfirmWindow, ctrl_offset[11]);
	SetText(CancelButton, strs.cancel);
	OnPress(CancelButton, [](Control*) { CloseConfirmWindow(); });
	MakeEscape(CancelButton);

	Focus(ConfirmWindow);
	ConfirmWindow->DisplayModal(Window::ModalShadow::None);
	Focus(NameField); // ShowModal will happily reset this..
}

static void DeleteGameConfirm(Control::value_t delIndex)
{
	int TopIndex = int(GemRB::GetVar("TopIndex"));
	const size_t Pos = size_t(TopIndex) + size_t(delIndex);
	GemRB::DeleteSaveGame(Games[Pos]);
	Games.erase(Games.begin() + std::ptrdiff_t(Pos));
	if (TopIndex > 0) {
		TopIndex = TopIndex - 1;
	}
	SetVarAssoc(ScrollBar, "TopIndex", Control::value_t(TopIndex), 0, Control::value_t(std::max(0, int(Games.size()) - num_rows + 1)));
	ScrollBarPress();
	CloseConfirmWindow();
}

static void DeleteGamePress(Control* btn)
{
	ConfirmWindow = GemRB::LoadWindow(ctrl_offset[12], "GUISAVE");
	SetFlags(ConfirmWindow, WF_ALPHA_CHANNEL, BitOp::OR);
	ConfirmWindow->DisplayModal(Window::ModalShadow::Gray);

	SetText(GetControl(ConfirmWindow, 0), strs.yousure);

	Button* DeleteButton = GetControl<Button>(ConfirmWindow, 1);
	SetText(DeleteButton, strs.del);
	const Control::value_t value = GetValue(btn);
	OnPress(DeleteButton, [value](Control*) { DeleteGameConfirm(value); });
	MakeDefault(DeleteButton);

	Button* CancelButton = GetControl<Button>(ConfirmWindow, 2);
	SetText(CancelButton, strs.cancel);
	OnPress(CancelButton, [](Control*) { CloseConfirmWindow(); });
	MakeEscape(CancelButton);

	Focus(ConfirmWindow);
}

static void CloseSaveWindow()
{
	if (SaveWindow) {
		SaveWindow->Close();
		SaveWindow = nullptr;
	}
	if (GemRB::GetVar("QuitAfterSave")) {
		core->QuitFlag = QF_QUITGAME; // GemRB.QuitGame
		// GemRB.SetNextScript ("Start"): the start screen is not ported yet
		RunPending("Start", "OnLoad");
	}
}

}
}
