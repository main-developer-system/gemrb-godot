// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// A character's looks and voice: GUIPortraitCommon.py (creation and the record's Customize),
// PaperDoll.py's colour window, GUICG13.py (colours) and GUICG19.py (voice).
#include "CharGen.h"

#include "Interface.h"
#include "Playback.h"
#include "SClassID.h"
#include "TextArea.h"
#include "ie_stats.h"

#include <array>
#include <format>
#include <stdexcept>
#include <strings.h>

namespace ie::gs {

using namespace GUIClasses;

static void SetLabel(Control* ctrl, int strref)
{
	SetText(ctrl, ieStrRef(strref));
}

// ---- GUIPortraitCommon.py ----
namespace GUIPortraitCommon {

static WindowRef AppearanceWindow;
static WindowRef CustomWindow;
static AutoTable PortraitsTable;
static int LastPortrait = 0;
static int Gender = 0;
static size_t RowCount1 = 0;
static size_t RowCount2 = 0;
static bool InGUIRECMode = false; // It's default in false when in chargen.

static ResRef EmptyPortrait(char size)
{
	if (size == 'b') return GameCheck::IsAnyEE() ? "NOPORTLL" : "NOPORTLG";
	if (size == 'm') return GameCheck::IsBG1() ? "NOPORTLG" : "NOPORTMD";
	return GameCheck::IsAnyEE() ? "NOPORTLS" : "NOPORTSM";
}

static std::string PortraitName(const char* kind)
{
	const std::string_view k = kind;
	const char* suffix = "S";
	if (k == "large") {
		suffix = GameCheck::UsesBG2GUI() ? "M" : "L";
	} else if (k == "set") {
		suffix = GameCheck::IsBG1() || GameCheck::IsIWD1() ? "G" : "L";
	}
	return PortraitsTable->GetRowName(Table2DA::index_t(LastPortrait)) + suffix;
}

// GButton.SetPicture (resref, default)
static void SetPortrait(Button* button, const std::string& name, const ResRef& fallback)
{
	const bool found = !name.empty() && GemRB::HasResource(ResRef(name), IE_BMP_CLASS_ID, true);
	SetPicture(button, nullptr, found ? ResRef(name) : fallback);
}

// the window's control ids: creation's GUICG and the record's GUIREC differ
struct ButtonIDs {
	ScriptingId Portrait, Left, Right, Custom, Done, BackOrCancel, CustomDone, CustomCancel, CustomPortraitList;
};
static ButtonIDs IDs()
{
	if (InGUIRECMode) return { 0, 1, 2, 5, 3, 4, 10, 11, 3 };
	return { 1, 2, 3, 6, 0, 5, 6, 7, 4 };
}

static int PC()
{
	return InGUIRECMode ? GemRB::GameGetSelectedPCSingle() : int(GemRB::GetVar("Slot"));
}

static int FindPortraitRow(std::string name)
{
	// the suffix goes, as Python's rstrip("[ms]") or rstrip("[ls]") does it
	const std::string strip = GameCheck::IsBG2OrEE() ? "[ms]" : "[ls]";
	name.erase(name.find_last_not_of(strip) + 1);
	for (Table2DA::index_t i = 0; i < PortraitsTable->GetRowCount(); i++) {
		if (strcasecmp(name.c_str(), PortraitsTable->GetRowName(i).c_str()) == 0) return int(i);
	}
	return 0;
}

static void RandomPortrait()
{
	const int PortraitsStart = int(PortraitsTable->FindTableValue(0, 2L));
	const int Rows = int(PortraitsTable->GetRowCount());
	const bool iwd2 = GameCheck::IsIWD2();
	const int FemaleCount = Rows - PortraitsStart + (iwd2 ? 0 : 1);
	if (Gender == 2) {
		LastPortrait = GemRB::Roll(1, FemaleCount, PortraitsStart - 1);
	} else {
		LastPortrait = GemRB::Roll(1, Rows - FemaleCount, iwd2 ? -1 : 0);
	}
}

static void PortraitSetPicture()
{
	SetPortrait(GetControl<Button>(AppearanceWindow.Get(), IDs().Portrait), PortraitName("set"), EmptyPortrait('b'));
}

// the next portrait of the character's gender, either way round the table
static void Turn(int step)
{
	const int Rows = int(PortraitsTable->GetRowCount());
	for (int tries = 0; tries < Rows; tries++) {
		LastPortrait = (LastPortrait + step + Rows) % Rows;
		if (Cell::Int(PortraitsTable, LastPortrait, 0) == Gender) break;
	}
	PortraitSetPicture();
}

// what Done does with the names: the record's character, or creation's tokens
static void Apply(const std::string& large, const std::string& small)
{
	if (InGUIRECMode) {
		GemRB::FillPlayerInfo(PC(), ResRef(large), ResRef(small));
		return;
	}
	GemRB::SetToken("LargePortrait", StringFromUtf8(large));
	GemRB::SetToken("SmallPortrait", StringFromUtf8(small));
	if (GameCheck::IsIWD2() || GameCheck::UsesBG2GUI()) {
		core->SetNextScript("CharGen2"); // Before race
	} else {
		RunPending("CharGen", "next"); // bg1 and iwd go on inside their own CharGen
	}
}

static void PortraitButtonNextPress(Control*)
{
	AppearanceWindow.Close();
	Apply(PortraitName("large"), PortraitName("small"));
}

static void PortraitButtonCustomDone(Control*)
{
	const std::string large = MBStringFromString(GetControl(CustomWindow.Get(), 2)->QueryText());
	const std::string small = MBStringFromString(GetControl(CustomWindow.Get(), IDs().CustomPortraitList)->QueryText());
	CustomWindow.Close();
	AppearanceWindow.Close();
	Apply(large, small);
}

static void PortraitCustomAbort(Control*)
{
	CustomWindow.Close();

	Window* win = AppearanceWindow.Get();
	if (InGUIRECMode || !win) return;
	// narrower than CustomWindow, so borders will remain
	if (GameCheck::IsBG1OrEE()) {
		win->DisplayModal(Window::ModalShadow::Gray);
	} else if (GameCheck::UsesBG2GUI()) {
		win->DisplayModal(Window::ModalShadow::None);
	}
}

// a portrait picked from one of the two lists
static void PortraitCommonCustom(bool medium)
{
	Window* win = CustomWindow.Get();
	const String list1 = GetControl(win, 2)->QueryText();
	const String list2 = GetControl(win, IDs().CustomPortraitList)->QueryText();
	const String& chosen = medium ? list1 : list2;
	const String& other = medium ? list2 : list1;
	const ResRef empty = EmptyPortrait(medium ? 'm' : 's');

	// small hack
	if (GemRB::GetVar(medium ? "Row1" : "Row2") == (medium ? RowCount1 : RowCount2)) return;

	SetText(GetControl(win, medium ? 0x10000007 : 0x10000008), chosen);

	Button* done = GetControl<Button>(win, IDs().CustomDone);
	if (chosen.empty()) {
		SetState(done, IE_GUI_BUTTON_DISABLED);
	} else if (!other.empty()) {
		SetState(done, IE_GUI_BUTTON_ENABLED);
	}
	SetPortrait(GetControl<Button>(win, medium ? 0 : 1), MBStringFromString(chosen), empty);
}

static void PortraitCustomPress(Control*)
{
	Window* win = InGUIRECMode ? GemRB::LoadWindow(19, "GUIREC") : GemRB::LoadWindow(18, "GUICG");
	CustomWindow = win;

	Button* ButtonDone = GetControl<Button>(win, IDs().CustomDone);
	SetLabel(ButtonDone, 11973);
	MakeDefault(ButtonDone);
	OnPress(ButtonDone, PortraitButtonCustomDone);
	SetState(ButtonDone, IE_GUI_BUTTON_DISABLED);

	Button* ButtonCancel = GetControl<Button>(win, IDs().CustomCancel);
	SetLabel(ButtonCancel, InGUIRECMode ? 13727 : 15416);
	MakeEscape(ButtonCancel);
	OnPress(ButtonCancel, PortraitCustomAbort);

	for (int i = 0; i < 2; i++) {
		Button* preview = GetControl<Button>(win, i);
		if (!InGUIRECMode) {
			SetPortrait(preview, PortraitName(i == 0 ? "large" : "small"), EmptyPortrait(i == 0 ? 'm' : 's'));
			SetState(preview, IE_GUI_BUTTON_LOCKED);
		} else if (!GameCheck::IsIWD1()) {
			SetFlags(preview, IE_GUI_BUTTON_PICTURE | IE_GUI_BUTTON_NO_IMAGE, BitOp::SET);
		}
	}

	TextArea* PortraitList1 = GetControl<TextArea>(win, 2);
	RowCount1 = ListResources(PortraitList1, DIRECTORY_CHR_PORTRAITS, GameCheck::IsIWD2() ? 2 : 1).size();
	OnSelect(PortraitList1, [](Control*) { PortraitCommonCustom(true); });
	SetVarAssoc(PortraitList1, "Row1", Control::value_t(RowCount1));

	TextArea* PortraitList2 = GetControl<TextArea>(win, IDs().CustomPortraitList);
	RowCount2 = ListResources(PortraitList2, DIRECTORY_CHR_PORTRAITS, 0).size();
	OnSelect(PortraitList2, [](Control*) { PortraitCommonCustom(false); });
	SetVarAssoc(PortraitList2, "Row2", Control::value_t(RowCount2));

	win->DisplayModal(InGUIRECMode || GameCheck::IsBG1OrEE() ? Window::ModalShadow::Gray : Window::ModalShadow::None);
}

static void PortraitBackPress(Control*)
{
	AppearanceWindow.Close();
	if (InGUIRECMode || GameCheck::IsIWD1()) return;
	core->SetNextScript(GameCheck::IsIWD2() ? "CharGen" : "GUICG1");
	GemRB::SetVar("Gender", 0); // scrapping the gender value
}

void OnLoad(bool PortraitModification)
{
	InGUIRECMode = PortraitModification;
	Gender = GemRB::GetPlayerStat(PC(), IE_SEX);

	Window* win = InGUIRECMode ? GemRB::LoadWindow(18, "GUIREC") : GemRB::LoadWindow(11, "GUICG");
	AppearanceWindow = win;
	if (!InGUIRECMode && GameCheck::UsesBG2GUI()) {
		CharGenCommon::PositionCharGenWin(win, -6);
		SetText(GetControl(win, 7), String());
	}

	PortraitsTable = Cell::Load("PICTURES");
	if (InGUIRECMode) {
		LastPortrait = FindPortraitRow(GemRB::GetPlayerPortraitRef(PC(), 0).c_str());
	} else {
		RandomPortrait();
	}

	const ButtonIDs ids = IDs();
	Button* PortraitButton = GetControl<Button>(win, ids.Portrait);
	SetFlags(PortraitButton, IE_GUI_BUTTON_PICTURE | IE_GUI_BUTTON_NO_IMAGE, BitOp::SET);
	SetState(PortraitButton, IE_GUI_BUTTON_LOCKED);

	for (int step : { -1, 1 }) {
		Button* button = GetControl<Button>(win, step < 0 ? ids.Left : ids.Right);
		SetState(button, IE_GUI_BUTTON_ENABLED);
		SetFlags(button, IE_GUI_BUTTON_RADIOBUTTON, BitOp::OR);
		OnPress(button, [step](Control*) { Turn(step); });
	}

	Button* BackOrCancelButton = GetControl<Button>(win, ids.BackOrCancel);
	MakeEscape(BackOrCancelButton);
	SetState(BackOrCancelButton, IE_GUI_BUTTON_ENABLED);
	SetLabel(BackOrCancelButton, InGUIRECMode ? 13727 : 15416);
	OnPress(BackOrCancelButton, PortraitBackPress);

	Button* CustomButton = GetControl<Button>(win, ids.Custom);
	SetLabel(CustomButton, 17545);
	SetState(CustomButton, IE_GUI_BUTTON_ENABLED);
	OnPress(CustomButton, PortraitCustomPress);

	Button* DoneButton = GetControl<Button>(win, ids.Done);
	if (!InGUIRECMode && GameCheck::IsIWD2()) {
		SetLabel(DoneButton, 36789);
	} else {
		SetLabel(DoneButton, 11973);
		SetState(DoneButton, IE_GUI_BUTTON_ENABLED);
	}
	MakeDefault(DoneButton);
	OnPress(DoneButton, PortraitButtonNextPress);
	PortraitSetPicture();
	Focus(win);
	if (InGUIRECMode || GameCheck::IsBG1OrEE()) {
		win->DisplayModal(Window::ModalShadow::Gray);
	} else if (GameCheck::IsIWD1()) {
		win->DisplayModal(Window::ModalShadow::None);
	}
}

}

// ---- PaperDoll.py ----
namespace PaperDoll {

static ColorStats ColorStatsFromEETables()
{
	AutoTable RaceColorTable = Cell::Load("racecolr");
	AutoTable ClassColorTable = Cell::Load("clascolr");
	const int pc = int(GemRB::GetVar("Slot"));
	std::string RaceName = GUICommon::GetRaceRowName(pc);
	// why be consistent?
	if (RaceName == "HALF_ORC") RaceName = "HALFORC";
	// class or kit name
	const std::string ClassName = GUICommon::GetKitRowName(pc);

	return {
		{ IE_METAL_COLOR, int(Cell::Int(ClassColorTable, "METAL", ClassName)) },
		{ IE_MINOR_COLOR, int(Cell::Int(ClassColorTable, "MINOR_CLOTH", ClassName)) },
		{ IE_MAJOR_COLOR, int(Cell::Int(ClassColorTable, "MAIN_CLOTH", ClassName)) },
		{ IE_SKIN_COLOR, int(Cell::Int(RaceColorTable, "SKIN", RaceName)) },
		{ IE_LEATHER_COLOR, int(Cell::Int(ClassColorTable, "LEATHER", ClassName)) },
		{ IE_ARMOR_COLOR, int(Cell::Int(ClassColorTable, "ARMOR", ClassName)) },
		{ IE_HAIR_COLOR, int(Cell::Int(RaceColorTable, "HAIR", RaceName)) }
	};
}

ColorStats ColorStatsFromPortrait(const std::string& PortraitName)
{
	if (GameCheck::IsAnyEE()) return ColorStatsFromEETables();
	AutoTable table = Cell::Load(GameCheck::IsIWD1() ? "PORTCOLR" : "pictures");
	return {
		{ IE_METAL_COLOR, 0x17171717 }, // not editable in GUI, but part of the SetPLT payload
		{ IE_MINOR_COLOR, int(Cell::Int(table, PortraitName, "MINOR")) },
		{ IE_MAJOR_COLOR, int(Cell::Int(table, PortraitName, "MAJOR")) },
		{ IE_SKIN_COLOR, int(Cell::Int(table, PortraitName, "SKIN")) },
		{ IE_LEATHER_COLOR, 0x1B1B1B1B },
		{ IE_ARMOR_COLOR, 0x16161616 },
		{ IE_HAIR_COLOR, int(Cell::Int(table, PortraitName, "HAIR")) }
	};
}

Window* OpenPaperDollWindow(int pc, const std::string& pack, std::shared_ptr<ColorStats> stats)
{
	if (GameCheck::IsIWD2()) {
		RunPending("PaperDoll", "OpenPaperDollWindow (iwd2)");
		return nullptr;
	}
	const bool creation = pack == "GUICG";
	// only GUIREC remains valid so treat everything else as GUIREC
	Window* win = creation ? GemRB::LoadWindow(13, "GUICG") : GemRB::LoadWindow(21, "GUIREC");
	if (creation) {
		AliasControls(win, { { "DOLL", 1 }, { "HAIR", 2 }, { "SKIN", 3 }, { "MAJOR", 4 }, { "MINOR", 5 }, { "DONE", 0 }, { "CANCEL", 13 } });
	} else {
		AliasControls(win, { { "DOLL", 0 }, { "HAIR", 3 }, { "SKIN", 4 }, { "MAJOR", 5 }, { "MINOR", 6 }, { "DONE", 12 }, { "CANCEL", 13 } });
	}

	Button* PDollButton = GetControlAlias<Button>(win, "DOLL");
	SetFlags(PDollButton, IE_GUI_BUTTON_PICTURE, BitOp::OR);
	SetState(PDollButton, IE_GUI_BUTTON_LOCKED);

	static const std::array<std::pair<const char*, unsigned int>, 4> swatches { {
		{ "HAIR", IE_HAIR_COLOR }, { "SKIN", IE_SKIN_COLOR }, { "MAJOR", IE_MAJOR_COLOR }, { "MINOR", IE_MINOR_COLOR }
	} };

	auto UpdatePaperDoll = [win, pc, stats]() {
		SetPLT(GetControlAlias<Button>(win, "DOLL"), GetActorPaperDoll(pc), *stats, 0);
		for (const auto& [alias, stat] : swatches) {
			SetBAM(GetControlAlias<Button>(win, alias), "COLGRAD", 0, 0, stats->at(stat));
		}
	};

	for (const auto& [alias, stat] : swatches) {
		const unsigned int which = stat;
		OnPress(GetControlAlias(win, alias), [which, pc, pack, stats, UpdatePaperDoll](Control*) {
			Window* Picker = SelectColorForPC(which, pc, pack);
			SetWindowAction(Picker, [which, stats, UpdatePaperDoll](Window*) {
				(*stats)[which] = int(GemRB::GetVar("PickedColor"));
				UpdatePaperDoll();
			}, Window::Closed);
		});
	}

	Control* BackButton = GetControlAlias(win, "CANCEL");
	SetLabel(BackButton, 13727);
	MakeEscape(BackButton);
	OnPress(BackButton, [win](Control*) { win->Close(); });

	Control* DoneButton = GetControlAlias(win, "DONE");
	SetLabel(DoneButton, 11973);
	MakeDefault(DoneButton);
	OnPress(DoneButton, [win, pc, stats](Control*) {
		SaveStats(*stats, pc);
		win->Close();
	});

	UpdatePaperDoll();

	if (!GameCheck::IsBG2()) {
		win->DisplayModal(Window::ModalShadow::Gray);
	}
	return win;
}

}

// ---- GUICG13.py: colours ----
namespace GUICG13 {
void OnLoad()
{
	std::string PortraitName = MBStringFromString(GemRB::GetToken("LargePortrait"));
	if (!PortraitName.empty()) PortraitName.pop_back();
	auto stats = std::make_shared<PaperDoll::ColorStats>(PaperDoll::ColorStatsFromPortrait(PortraitName));
	const int pc = int(GemRB::GetVar("Slot"));
	Window* win = PaperDoll::OpenPaperDollWindow(pc, "GUICG", stats);
	if (!win) return;
	if (GameCheck::IsBG2()) {
		CharGenCommon::PositionCharGenWin(win, -6);
	}

	Control* BackButton = GetControl(win, 13);
	SetLabel(BackButton, 15416);
	OnPress(BackButton, [win](Control*) {
		win->Close();
		core->SetNextScript("CharGen7");
	});
	MakeEscape(BackButton);

	Control* DoneButton = GetControl(win, 0);
	SetLabel(DoneButton, 11973);
	OnPress(DoneButton, [win, pc, stats](Control*) {
		win->Close();
		PaperDoll::SaveStats(*stats, pc);
		core->SetNextScript("GUICG19"); // sounds
	});
}
}

// ---- GUICG19.py: voice ----
namespace GUICG19 {
static WindowRef CharSoundWindow;
static size_t SoundIndex = 0;
static constexpr std::string_view SoundSequence = "abcdefghijklmstuv_xyz0123456789";

static std::string ChosenVoice()
{
	const int Gender = GemRB::GetPlayerStat(int(GemRB::GetVar("Slot")), IE_SEX);
	return GUICommon::OverrideDefaultVoiceSet(Gender, MBStringFromString(GetControl(CharSoundWindow.Get(), 45)->QueryText()));
}

static void NextSound()
{
	SoundIndex = (SoundIndex + 1) % SoundSequence.length();
}

static void PlayPress(Control*)
{
	const std::string CharSound = ChosenVoice();
	for (int limit = 30; limit > 0 && !GemRB::HasResource(ResRef(CharSound + SoundSequence[SoundIndex]), IE_WAV_CLASS_ID, true); limit--) {
		NextSound();
	}
	GemRB::PlaySound((CharSound + SoundSequence[SoundIndex]).c_str(), "CHARACT1");
	NextSound();
}

void OnLoad()
{
	Window* win = GemRB::LoadWindow(19, "GUICG");
	CharSoundWindow = win;
	CharGenCommon::PositionCharGenWin(win);

	TextArea* VoiceList = GetControl<TextArea>(win, 45);
	GUICommon::AddDefaultVoiceSet(VoiceList, ListResources(VoiceList, DIRECTORY_CHR_SOUNDS));
	OnSelect(VoiceList, [](Control*) { SoundIndex = 0; });
	// preselect the default entry to avoid an infinite loop if Play is pressed immediately
	VoiceList->SetValue(0);

	Button* PlayButton = GetControl<Button>(win, 47);
	SetState(PlayButton, IE_GUI_BUTTON_ENABLED);
	OnPress(PlayButton, PlayPress);
	SetLabel(PlayButton, 17318);

	SetLabel(GetControl(win, 50), 11315);

	Control* BackButton = GetControl(win, 10);
	SetLabel(BackButton, 15416);
	MakeEscape(BackButton);
	Control* DoneButton = GetControl(win, 0);
	SetLabel(DoneButton, 11973);
	MakeDefault(DoneButton);

	OnPress(DoneButton, [](Control*) {
		GemRB::SetPlayerSound(int(GemRB::GetVar("Slot")), StringFromUtf8(ChosenVoice()));
		CharSoundWindow.Close();
		core->SetNextScript("CharGen8"); // name
	});
	OnPress(BackButton, [](Control*) {
		CharSoundWindow.Close();
		core->SetNextScript("GUICG13");
	});
	Focus(win);
}
}

}
