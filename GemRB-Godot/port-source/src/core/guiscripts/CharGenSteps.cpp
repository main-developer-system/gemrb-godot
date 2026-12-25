// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB's bg2 character creation: the overview (CharGenCommon.py, CharGen.py to CharGen9.py),
// the steps GUICG1 to GUICG24, ImportFile/ImportGame and CharGenEnd, which finishes the
// character and starts the game. Each script's OnLoad is in CharGenScripts, by module name.
#include "CharGen.h"

#include "Game.h"
#include "Interface.h"
#include "Log.h"
#include "SClassID.h"
#include "ScrollBar.h"
#include "TextArea.h"
#include "ie_stats.h"

#include <array>
#include <format>
#include <stdexcept>

namespace ie::gs {

using namespace GUIClasses;

static std::function<void(Control*)> Run(void (*fn)())
{
	return [fn](Control*) { fn(); };
}

static int Slot()
{
	return int(GemRB::GetVar("Slot"));
}

static void Next(const char* script)
{
	core->SetNextScript(script);
}

static void Token(const char* name, long value)
{
	GemRB::SetToken(name, ToText(value));
}

static void SetLabel(Control* ctrl, int strref)
{
	SetText(ctrl, ieStrRef(strref));
}

static void RadioButton(Button* button)
{
	SetFlags(button, IE_GUI_BUTTON_RADIOBUTTON, BitOp::OR);
}

// the Back (Escape) and Done (Return) buttons every step has
static void BackAndDone(Window* win, ScriptingId back, ScriptingId done, void (*onBack)(), void (*onDone)())
{
	Button* BackButton = GetControl<Button>(win, back);
	SetLabel(BackButton, 15416);
	MakeEscape(BackButton);
	Button* DoneButton = GetControl<Button>(win, done);
	SetLabel(DoneButton, 11973);
	MakeDefault(DoneButton);
	OnPress(DoneButton, Run(onDone));
	OnPress(BackButton, Run(onBack));
}

// ---- CharGenCommon.py ----
namespace CharGenCommon {

static WindowRef CharGenWindow;

void PositionCharGenWin(Window* window, int yOffset, int xOffset)
{
	const Window* main = CharGenWindow.Get();
	if (!main || !window) return;
	const Region CGFrame = GetFrame(main);
	const Region WFrame = GetFrame(window);
	SetPos(window, CGFrame.x + xOffset, yOffset + CGFrame.y + (CGFrame.h - WFrame.h));
}

void CloseCharGenWindow()
{
	CharGenWindow.Close();
}

// Moves to the next step.
static void NextPress()
{
	const int step = int(GemRB::GetVar("Step"));
	switch (step) {
		case 1:
			SetDisabled(GetControl(CharGenWindow.Get(), 15), true);
			Next("GUICG1");
			break;
		case 2: Next("GUICG8"); break;
		case 6: Next("GUICG15"); break;
		case 7: Next("GUICG13"); break;
		case 8: Next("GUICG5"); break;
		case 9: Next("CharGenEnd"); break;
		default: // 3, 4, 5
			Next(std::format("GUICG{}", step - 1).c_str());
	}
}

// Moves to the previous step.
static void BackPress()
{
	CharGenWindow.Close();

	const int step = int(GemRB::GetVar("Step"));
	if (step == 2) {
		Next("CharGen");
	} else if (step != 1) {
		Next(std::format("CharGen{}", step - 1).c_str());
	}
}

// Revert back to the first step; if there, free the actor.
static void CancelPress()
{
	if (GemRB::GetVar("Step") == 1) {
		CharGenWindow.Close();
		// free up the slot before exiting
		GemRB::CreatePlayer(ResRef(), Slot() | 0x8000);
	} else {
		Next("CharGen");
		GemRB::SetToken("LargePortrait", String());
		GemRB::SetToken("SmallPortrait", String());
	}
}

// Opens the character import window.
static void ImportPress()
{
	// TODO: check why this is handled differently
	if (GemRB::GetVar("Step") == 1) {
		Next("GUICG24");
	} else {
		GemRB::SetToken("NextScript", u"CharGen9");
		Next("ImportFile"); // import
	}
}

static void BiographyPress()
{
	Next("GUICG23"); // biography
}

// Updates selectable buttons based upon current step.
static void StepButton(ScriptingId id, int strref, int ownStep, int step)
{
	Button* button = GetControl<Button>(CharGenWindow.Get(), id);
	SetLabel(button, strref);
	int state = IE_GUI_BUTTON_DISABLED;
	if (step == ownStep) {
		state = IE_GUI_BUTTON_ENABLED;
	} else if (ownStep == 9 && GameCheck::IsBG2Demo()) {
		state = IE_GUI_BUTTON_LOCKED;
	}
	SetState(button, state);

	if (state == IE_GUI_BUTTON_ENABLED) {
		Focus(button);
		OnPress(button, Run(NextPress));
	}
}

static void AppendSkills(TextArea* ta, int MyChar)
{
	// thieving and other skills
	String info;
	AutoTable SkillTable = Cell::Load("skills");
	AutoTable SkillPtsTable = Cell::Load("thiefskl");
	AutoTable SkillMapTable = Cell::Load("thiefscl");
	const std::string ClassName = GUICommon::GetClassRowName(MyChar);
	const std::string RangerSkills = Cell::Str(CommonTables::ClassSkills, ClassName, "RANGERSKILL");
	const std::string BardSkills = Cell::Str(CommonTables::ClassSkills, ClassName, "BARDSKILL");
	const std::string KitName = GUICommon::GetKitRowName(MyChar);

	if (Cell::Int(SkillPtsTable, KitName, "LEVEL_POINTS") != 0 || BardSkills != "*" || RangerSkills != "*") {
		for (Table2DA::index_t skill = 0; skill < SkillTable->GetRowCount(); skill++) {
			const std::string skillRow = SkillTable->GetRowName(skill);
			const long available = Cell::Int(SkillMapTable, skillRow, KitName) + Cell::Int(SkillMapTable, skillRow, ClassName);
			const int value = GemRB::GetPlayerStat(MyChar, unsigned(Cell::Int(SkillTable, skillRow, "ID")), true);
			if (value >= 0 && available != 0) {
				info += Cell::Ref(SkillTable, skillRow, "CAP_REF") + u": " + ToText(value) + u"\n";
			}
		}
	}
	if (!info.empty()) {
		Append(ta, u"\n" + GemRB::GetString(ieStrRef(8442)) + u"\n" + info);
	}

	// arcane spells
	info = Spellbook::GetKnownSpellsDescription(MyChar, IE_SPELL_TYPE_WIZARD);
	if (!info.empty()) {
		Append(ta, u"\n" + GemRB::GetString(ieStrRef(11027)) + u"\n" + info);
	}

	// divine spells
	info = Spellbook::GetKnownSpellsDescription(MyChar, IE_SPELL_TYPE_PRIEST);
	if (!info.empty()) {
		Append(ta, u"\n" + GemRB::GetString(ieStrRef(11028)) + u"\n" + info);
	}

	// racial enemy
	if (const ieDword Race = GemRB::GetVar("HatedRace")) {
		AutoTable HateRaceTable = Cell::Load("HATERACE");
		const auto Row = HateRaceTable->FindTableValue(1, long(Race));
		Append(ta, u"\n" + GemRB::GetString(ieStrRef(15982)) + u"\n" + Cell::Ref(HateRaceTable, Row, 0) + u"\n");
	}

	// weapon proficiencies
	Append(ta, u"\n" + GemRB::GetString(ieStrRef(9466)) + u"\n");
	AutoTable TmpTable = Cell::Load("weapprof");
	const int ProfCount = int(TmpTable->GetRowCount());
	// bg2 weapprof.2da contains the bg1 proficiencies too, skipping those
	for (int i = 0; i < ProfCount - 8; i++) {
		// 4294967296 overflows to -1 on some arches, so we use a smaller invalid strref
		const long strref = Cell::Int(TmpTable, i + 8, 1);
		if (strref == -1 || strref > 500000) continue;
		const int Value = GemRB::GetPlayerStat(MyChar, unsigned(Cell::Int(TmpTable, i + 8, 0)));
		if (Value > 0) {
			Append(ta, GemRB::GetString(ieStrRef(strref)) + u" " + String(size_t(Value), u'+') + u"\n");
		}
	}
}

// the stat overview: a part for each step done
static void AppendPart(TextArea* ta, int part, int step, int MyChar)
{
	auto line = [ta](int label, const String& value) {
		Append(ta, GemRB::GetString(ieStrRef(label)) + u": " + value + u"\n");
	};
	switch (part) {
		case 1:
			if (step == 1) {
				SetLabel(ta, 16575);
			} else if (step == 9) {
				SetText(ta, String());
			}
			break;
		case 2:
			if (step == 9) {
				line(1047, GemRB::GetToken("CHARNAME"));
			}
			line(12135, GemRB::GetString(ieStrRef(GemRB::GetPlayerStat(MyChar, IE_SEX) == 1 ? 1050 : 1051)));
			break;
		case 3:
			line(1048, Cell::Ref(CommonTables::Races, GUICommon::GetRaceRowName(MyChar), "UPPERCASE"));
			break;
		case 4:
			line(12136, GUICommon::GetActorClassTitle(MyChar));
			break;
		case 5:
			{
				const auto v = CommonTables::Aligns->FindTableValue(3, long(GemRB::GetPlayerStat(MyChar, IE_ALIGNMENT)));
				line(1049, Cell::Ref(CommonTables::Aligns, v, 2));
				break;
			}
		case 6:
			{
				Append(ta, u"\n");
				const int strextra = GemRB::GetPlayerStat(MyChar, IE_STREXTRA);
				for (int i = 0; i < 6; i++) {
					const int stat = GemRB::GetPlayerStat(MyChar, unsigned(Cell::Int(CommonTables::Ability, i, 3)));
					String value = ToText(stat);
					if (i == 0 && strextra > 0 && stat == 18) {
						value += u"/" + ToText(strextra);
					}
					Append(ta, Cell::Ref(CommonTables::Ability, i, 2) + u": " + value + u"\n");
				}
				break;
			}
		case 7:
			AppendSkills(ta, MyChar);
			break;
		default:
			break;
	}
}

// Sets up the primary character generation window.
void DisplayOverview(int step)
{
	CommonTables::Load();
	Window* win = GemRB::LoadWindow(0, "GUICG");
	CharGenWindow = win;
	GemRB::SetVar("Step", ieDword(step));

	Button* PortraitButton = GetControl<Button>(win, 12);
	SetFlags(PortraitButton, IE_GUI_BUTTON_PICTURE | IE_GUI_BUTTON_NO_IMAGE, BitOp::SET);
	if (core->GetTokenDictionary().count("LargePortrait")) {
		const ResRef PortraitName(MBStringFromString(GemRB::GetToken("LargePortrait")));
		const ResRef Default("NOPORTMD");
		const bool found = !PortraitName.IsEmpty() && GemRB::HasResource(PortraitName, IE_BMP_CLASS_ID, true);
		if (found || GemRB::HasResource(Default, IE_BMP_CLASS_ID, true)) {
			SetPicture(PortraitButton, nullptr, found ? PortraitName : Default);
		}
	}
	SetState(PortraitButton, IE_GUI_BUTTON_LOCKED);

	StepButton(0, 11956, 1, step); // gender
	StepButton(1, 11957, 2, step); // race
	StepButton(2, 11959, 3, step); // class
	StepButton(3, 11958, 4, step); // alignment
	StepButton(4, 11960, 5, step); // abilities
	StepButton(5, 17372, 6, step); // skills
	StepButton(6, 11961, 7, step); // appearance
	StepButton(7, 11963, 8, step); // name

	Button* BackButton = GetControl<Button>(win, 11);
	SetLabel(BackButton, 15416);
	SetState(BackButton, GemRB::GetVar("ImportedChar") ? IE_GUI_BUTTON_DISABLED : IE_GUI_BUTTON_ENABLED);
	OnPress(BackButton, Run(BackPress));
	MakeEscape(BackButton);

	StepButton(8, GemRB::GetVarOpt("PlayMode") ? 11962 : 13956, 9, step); // accept
	OnPress(GetControl<Button>(win, 8), Run(NextPress));

	Button* ImportButton = GetControl<Button>(win, 13);
	SetLabel(ImportButton, 13955);
	SetState(ImportButton, IE_GUI_BUTTON_ENABLED);
	OnPress(ImportButton, Run(ImportPress));

	Button* CancelButton = GetControl<Button>(win, 15);
	SetLabel(CancelButton, step == 1 ? 13727 : 8159); // Cancel, or Start over
	if (step != 1) SetDisabled(CancelButton, false);
	SetState(CancelButton, IE_GUI_BUTTON_ENABLED);
	OnPress(CancelButton, Run(CancelPress));

	Button* BiographyButton = GetControl<Button>(win, 16);
	SetLabel(BiographyButton, 18003);
	OnPress(BiographyButton, Run(BiographyPress));
	SetState(BiographyButton, step == 9 ? IE_GUI_BUTTON_ENABLED : IE_GUI_BUTTON_DISABLED);

	TextArea* ta = GetControl<TextArea>(win, 9);
	SetText(ta, String());
	for (int part = 1; part <= step; part++) {
		AppendPart(ta, part, step, Slot());
	}

	Focus(win);
}

}

using CharGenCommon::DisplayOverview;
using CharGenCommon::PositionCharGenWin;

// ---- CharGen.py to CharGen9.py: what each step back to the overview forgets ----
namespace CharGen {
static void OnLoad()
{
	GemRB::SetVar("Gender", 0);
	GemRB::SetVar("Race", 0);
	GemRB::SetVar("Class", 0);
	GemRB::SetVar("Class Kit", 0);
	GemRB::UnsetVar("Alignment");

	GemRB::CreatePlayer("charbase", Slot() | 0x8000, false, 11); // 11 = force bg2
	GemRB::SetVar("ImportedChar", 0);
	DisplayOverview(1);
}
}

namespace CharGen2 {
static void OnLoad()
{
	GemRB::SetVar("Race", 0);
	GemRB::SetPlayerStat(Slot(), IE_RACE, 0);
	DisplayOverview(2);
}
}

namespace CharGen3 {
static void OnLoad()
{
	GemRB::SetVar("Class", 0);
	GemRB::SetVar("Class Kit", 0);
	// reset all the levels too (assigned in CharGen4)
	for (unsigned int stat : { IE_CLASS, IE_KIT, IE_LEVEL, IE_LEVEL2, IE_LEVEL3 }) {
		GemRB::SetPlayerStat(Slot(), stat, 0);
	}
	DisplayOverview(3);
}
}

namespace CharGen4 {
static void OnLoad()
{
	GemRB::UnsetVar("Alignment");
	GemRB::SetPlayerStat(Slot(), IE_ALIGNMENT, 0);
	GemRB::SetPlayerStat(Slot(), IE_REPUTATION, 0);
	DisplayOverview(4);
}
}

namespace CharGen5 {
static void OnLoad()
{
	// set all our abilites to zero
	GemRB::SetVar("Ability -1", 0);
	GemRB::SetVar("StrExtra", 0);
	GemRB::SetPlayerStat(Slot(), IE_STREXTRA, 0);
	for (int i = 0; i < int(CommonTables::Ability->GetRowCount()); i++) {
		GemRB::SetVar(std::format("Ability {}", i).c_str(), 0);
		GemRB::SetPlayerStat(Slot(), unsigned(Cell::Int(CommonTables::Ability, i, 3)), 0);
	}
	DisplayOverview(5);
}
}

namespace CharGen6 {
static bool HasSpellTable(int classID, const char* column)
{
	return Cell::Str(CommonTables::ClassSkills, GUICommon::GetClassRowNameByClass(classID), column) != "*";
}

static void SetupPriestSpells(int MyChar, const std::array<int, 3>& Levels)
{
	const std::string ClassName = GUICommon::GetClassRowName(MyChar);
	std::string TableName = Cell::Str(CommonTables::ClassSkills, ClassName, "CLERICSPELL");
	const std::string DruidTable = Cell::Str(CommonTables::ClassSkills, ClassName, "DRUIDSPELL");
	if (TableName == "*" && DruidTable == "*") return;

	int ClassFlag = Spellbook::GetClassFlag(TableName);
	if (DruidTable != "*" && TableName == "*") { // only druid spells
		ClassFlag = Spellbook::GetClassFlag(DruidTable);
		TableName = Spellbook::GetPriestSpellTable(DruidTable);
	} else if (DruidTable != "*") { // cleric and druid spells
		ClassFlag = 0;
	}

	// figure out which class casts spells and use the level of the class to setup the
	// priest spells. Because clerics have a lower id than rangers, they should
	// be looked at first in Cleric/Ranger multi's, which is correct
	int index = 0;
	const auto IsMulti = GUICommon::IsMultiClassed(MyChar, true);
	for (int i = 0; i < IsMulti[0]; i++) {
		if (HasSpellTable(IsMulti[i + 1], "CLERICSPELL") || HasSpellTable(IsMulti[i + 1], "DRUIDSPELL")) {
			index = i;
			break;
		}
	}

	// set our memorizable counts
	Spellbook::SetupSpellLevels(MyChar, TableName, IE_SPELL_TYPE_PRIEST, Levels[index]);

	// learn all our priest spells up to the level we can learn
	for (int level = 0; level < 8; level++) {
		if (GemRB::GetMemorizableSpellsCount(MyChar, IE_SPELL_TYPE_PRIEST, level, false) <= 0) {
			Spellbook::LearnPriestSpells(MyChar, level, ClassFlag);
			break;
		}
	}
}

static void OnLoad()
{
	const int MyChar = Slot();

	LUSkillsSelection::SkillsNullify(MyChar);
	LUProfsSelection::ProfsNullify();
	GemRB::SetVar("HatedRace", 0);

	// remove all known spells and nullify the memorizable counts
	Spellbook::RemoveKnownSpells(MyChar, IE_SPELL_TYPE_WIZARD, 1, 9, true);
	Spellbook::RemoveKnownSpells(MyChar, IE_SPELL_TYPE_PRIEST, 1, 7, true);

	// mage spells
	const auto IsMulti = GUICommon::IsMultiClassed(MyChar, true);
	const std::array<int, 3> Levels { GemRB::GetPlayerStat(MyChar, IE_LEVEL), GemRB::GetPlayerStat(MyChar, IE_LEVEL2), GemRB::GetPlayerStat(MyChar, IE_LEVEL3) };
	std::string TableName = Cell::Str(CommonTables::ClassSkills, GUICommon::GetClassRowName(MyChar), "MAGESPELL");
	if (Spellbook::IsSorcererKit(MyChar)) {
		TableName = "MXSPLDD";
	}
	if (TableName != "*") {
		int levelIdx = 0;
		// find out which class gets mage spells
		for (int i = 0; i < IsMulti[0]; i++) {
			if (HasSpellTable(IsMulti[i + 1], "MAGESPELL")) {
				levelIdx = i;
				break;
			}
		}
		Spellbook::SetupSpellLevels(MyChar, TableName, IE_SPELL_TYPE_WIZARD, Levels[levelIdx]);
	}

	// learn divine spells if appropriate
	SetupPriestSpells(MyChar, Levels);
	DisplayOverview(6);
}
}

// ---- GUICG1.py: gender ----
namespace GUICG1 {
static WindowRef GenderWindow;

static void Clicked(int strref)
{
	SetLabel(GetControl(GenderWindow.Get(), 5), strref);
	SetDisabled(GetControl(GenderWindow.Get(), 0), false);
}

static void BackPress()
{
	GenderWindow.Close();
	Next("CharGen");
	GemRB::SetPlayerStat(Slot(), IE_SEX, 0);
	GemRB::SetVar("Gender", 0); // scrapping the gender value
}

static void NextPress()
{
	GenderWindow.Close();
	GemRB::SetPlayerStat(Slot(), IE_SEX, long(GemRB::GetVar("Gender")));
	Next("GUIPortraitCommon"); // appearance
}

static void OnLoad()
{
	Window* win = GemRB::LoadWindow(1, "GUICG");
	GenderWindow = win;
	PositionCharGenWin(win);

	BackAndDone(win, 6, 0, BackPress, NextPress);
	SetLabel(GetControl(win, 5), 17236);

	Button* MaleButton = GetControl<Button>(win, 2);
	RadioButton(MaleButton);
	Button* FemaleButton = GetControl<Button>(win, 3);
	RadioButton(FemaleButton);

	SetVarAssoc(MaleButton, "Gender", 1);
	SetVarAssoc(FemaleButton, "Gender", 2);
	OnPress(MaleButton, [](Control*) { Clicked(13083); });
	OnPress(FemaleButton, [](Control*) { Clicked(13084); });
	SetDisabled(GetControl(win, 0), true);
	Focus(win);
}
}

// ---- GUICG8.py: race ----
namespace GUICG8 {
static WindowRef RaceWindow;

static void RacePress(Control*)
{
	const std::string RaceName = CommonTables::Races->GetRowName(GemRB::GetVar("Race"));
	SetText(GetControl(RaceWindow.Get(), 12), Cell::Str(CommonTables::Races, RaceName, "DESCSTR"));
	SetDisabled(GetControl(RaceWindow.Get(), 0), false);
}

static void BackPress()
{
	RaceWindow.Close();
	Next("CharGen2");
	GemRB::SetVar("Race", 0); // scrapping the race value
}

static void NextPress()
{
	RaceWindow.Close();
	const std::string RaceName = CommonTables::Races->GetRowName(GemRB::GetVar("Race"));
	GemRB::SetPlayerStat(Slot(), IE_RACE, Cell::Int(CommonTables::Races, RaceName, "ID"));
	Next("CharGen3"); // class
}

static void OnLoad()
{
	Window* win = GemRB::LoadWindow(8, "GUICG");
	RaceWindow = win;
	PositionCharGenWin(win);

	int RaceCount = int(CommonTables::Races->GetRowCount());
	for (int i = 2; i < RaceCount + 2; i++) {
		// hack to stop if the race table has more entries than the gui resource
		// this needs to be done because the race table has non-selectable entries
		Button* button = GetControl<Button>(win, i);
		if (!button) {
			RaceCount = i - 2;
			break;
		}
		RadioButton(button);
	}

	GemRB::UnsetVar("Race");
	for (int i = 2; i < RaceCount + 2; i++) {
		Button* button = GetControl<Button>(win, i);
		const std::string RaceName = CommonTables::Races->GetRowName(Table2DA::index_t(i - 2));
		SetText(button, Cell::Str(CommonTables::Races, RaceName, "NAME"));
		SetState(button, IE_GUI_BUTTON_ENABLED);
		OnPress(button, RacePress);
		SetVarAssoc(button, "Race", Control::value_t(i - 2));
	}

	BackAndDone(win, RaceCount + 3, 0, BackPress, NextPress);
	SetDisabled(GetControl(win, 0), true);
	SetLabel(GetControl(win, 12), 17237);
	Focus(win);
}
}

// ---- GUICG2.py: class ----
namespace GUICG2 {
static WindowRef ClassWindow;

static std::string ChosenClass()
{
	return GUICommon::GetClassRowNameByIndex(int(GemRB::GetVar("Class")) - 1);
}

static int StartingXP(const std::string& ClassName)
{
	// bgt does this substitution for starting a game: soa->bg1, tutorial->soa, (tob->tob)
	if (GameCheck::IsTOB()) return int(Cell::Int(CommonTables::ClassSkills, ClassName, "STARTXP2"));
	// not tutorial (=soa->bg1, tob would be caught before)
	if (GameCheck::IsBGT("bg1")) return 0;
	if (GameCheck::HasCA()) return 100; // classic adventures starts at 100 ...
	return int(Cell::Int(CommonTables::ClassSkills, ClassName, "STARTXP"));
}

static void SetClass()
{
	const int MyChar = Slot();
	// find the class from the class table
	const int ClassIndex = int(GemRB::GetVar("Class")) - 1;
	std::string ClassName = ChosenClass();
	GemRB::SetPlayerStat(MyChar, IE_CLASS, Cell::Int(CommonTables::ClassText, ClassName, "CLASSID"));
	const int MageSchool = int(GemRB::GetVar("MAGESCHOOL"));
	// multiclassed gnomes
	if (MageSchool && !GemRB::GetVar("Class Kit") && ClassName.find("MAGE") != std::string::npos) {
		GemRB::SetPlayerStat(MyChar, IE_KIT, Cell::Int(Cell::Load("magesch"), MageSchool, 3));
	}

	// protect against barbarians; this stat will be overwritten later
	GemRB::SetPlayerStat(MyChar, IE_HITPOINTS, ClassIndex);

	// assign the correct XP
	if (ClassName == "BARBARIAN") {
		ClassName = "FIGHTER";
	}
	GemRB::SetPlayerStat(MyChar, IE_XP, StartingXP(ClassName));

	// create an array to get all the classes from
	int NumClasses = 1;
	std::array<int, 3> Classes { GemRB::GetPlayerStat(MyChar, IE_CLASS), 0, 0 };
	const auto IsMulti = GUICommon::IsMultiClassed(MyChar, true);
	if (IsMulti[0] > 1) {
		NumClasses = IsMulti[0];
		Classes = { IsMulti[1], IsMulti[2], IsMulti[3] };
	}

	// loop through each class and update it's level
	const double xp = double(GemRB::GetPlayerStat(MyChar, IE_XP)) / NumClasses;
	for (int i = 0; i < NumClasses && i < 3; i++) {
		const int CurrentLevel = LUCommon::GetNextLevelFromExp(xp, Classes[i]);
		GemRB::SetPlayerStat(MyChar, i == 0 ? IE_LEVEL : unsigned(IE_LEVEL2 + i - 1), CurrentLevel);
	}
}

static void MultiClassPress(Control*)
{
	GemRB::SetVar("Class Kit", 0);
	ClassWindow.Close();
	Next("GUICG10");
}

static void ClassPress(Control*)
{
	SetClass();
	ClassWindow.Close();
	Next("GUICG22");
}

static void BackPress()
{
	ClassWindow.Close();
	Next("CharGen3");
	GemRB::SetVar("Class", 0); // scrapping the class value
}

static void NextPress()
{
	SetClass();
	ClassWindow.Close();
	Next("CharGen4"); // alignment
}

static void OnLoad()
{
	Window* win = GemRB::LoadWindow(2, "GUICG");
	ClassWindow = win;
	PositionCharGenWin(win);

	const int ClassCount = int(CommonTables::Classes->GetRowCount());
	const int ButtonCount = 11 + int(GameCheck::IsAnyEE());
	// bgee ids 2-9, 15-18, bg2ee is missing 18
	auto classButton = [win](int j) { return GetControl<Button>(win, j > 7 ? j + 7 : j + 2); };
	// radiobutton groups must be set up before doing anything else to them
	int j = 0;
	for (int i = 0; i < ClassCount && j < ButtonCount; i++) {
		if (Cell::True(CommonTables::Classes, CommonTables::Classes->GetRowName(i), "MULTI")) continue;
		Button* button = classButton(j);
		if (GameCheck::IsAnyEE()) { // make room for another button for shaman; ideally we'd add another scrollbar
			if (button) {
				const Region btnFrame = GetFrame(button);
				SetPos(button, btnFrame.x, btnFrame.y - 10);
			} else {
				button = CreateButton(win, j + 7, Region(22, 416, 340, 32));
				SetSprites(button, "guichlng", 0, 0, 1, 2, 3);
				SetFlags(button, IE_GUI_BUTTON_PICTURE, BitOp::OR);
				SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::NAND);
			}
		}
		RadioButton(button);
		SetState(button, IE_GUI_BUTTON_DISABLED);
		j++;
	}

	j = 0;
	GemRB::SetVar("MAGESCHOOL", 0);
	bool HasMulti = false;
	const std::string RaceName = GUICommon::GetRaceRowName(Slot());
	AutoTable ClassRaceTable = Cell::Load("clsrcreq");
	for (int i = 0; i < ClassCount && j < ButtonCount; i++) {
		const std::string ClassName = CommonTables::Classes->GetRowName(i);
		const long Allowed = Cell::Int(ClassRaceTable, ClassName, RaceName);
		if (Cell::True(CommonTables::Classes, ClassName, "MULTI")) {
			if (Allowed != 0) HasMulti = true;
			continue;
		}
		Button* button = classButton(j);
		j++;
		SetText(button, Cell::Str(CommonTables::ClassText, ClassName, "LOWER"));

		if (Allowed == 0) continue;
		if (Allowed == 2) {
			GemRB::SetVar("MAGESCHOOL", 5); // illusionist
		}
		SetState(button, IE_GUI_BUTTON_ENABLED);
		OnPress(button, ClassPress);
		SetVarAssoc(button, "Class", Control::value_t(i + 1));
	}

	Button* MultiClassButton = GetControl<Button>(win, 10);
	SetLabel(MultiClassButton, 11993);
	if (!HasMulti) {
		SetState(MultiClassButton, IE_GUI_BUTTON_DISABLED);
	}

	BackAndDone(win, 14, 0, BackPress, NextPress);

	const std::string ClassName = ChosenClass();
	if (ClassName.empty()) {
		SetLabel(GetControl(win, 13), 17242);
		SetDisabled(GetControl(win, 0), true);
	} else {
		SetText(GetControl(win, 13), Cell::Str(CommonTables::ClassText, ClassName, "DESCSTR"));
		SetDisabled(GetControl(win, 0), false);
	}

	OnPress(MultiClassButton, MultiClassPress);
	Focus(win);
}
}

// ---- GUICG10.py: multiclass ----
namespace GUICG10 {
static WindowRef ClassWindow;
static int ButtonCount = 0;
static std::vector<std::pair<int, long>> MCRowIndices; // the class row, and whether the race may

static void ClassPress(Control*)
{
	GUICG2::SetClass();
	SetText(GetControl(ClassWindow.Get(), 12), Cell::Str(CommonTables::ClassText, GUICG2::ChosenClass(), "DESCSTR"));
	SetDisabled(GetControl(ClassWindow.Get(), 0), false);
}

static void BackPress()
{
	GemRB::SetVar("Class", 0); // scrapping it
	ClassWindow.Close();
	Next("GUICG2");
}

static void NextPress()
{
	GUICG2::SetClass();
	ClassWindow.Close();

	// find the class from the class table
	GemRB::SetPlayerStat(Slot(), IE_CLASS, Cell::Int(CommonTables::ClassText, GUICG2::ChosenClass(), "CLASSID"));
	Next("CharGen4"); // alignment
}

static void RedrawMCs(Control* = nullptr)
{
	const size_t offset = GemRB::GetVar("TopIndex");
	for (int i = 0; i < ButtonCount; i++) { // loop over the available buttons
		Button* button = GetControl<Button>(ClassWindow.Get(), i == 10 ? 15 : i + 2); // the extra button
		SetState(button, IE_GUI_BUTTON_ENABLED);
		RadioButton(button);

		const auto& [row, allowed] = MCRowIndices.at(i + offset);
		SetText(button, Cell::Str(CommonTables::ClassText, GUICommon::GetClassRowNameByIndex(row), "LOWER"));
		if (!allowed) {
			SetState(button, IE_GUI_BUTTON_DISABLED);
			continue;
		}
		SetState(button, IE_GUI_BUTTON_ENABLED);
		OnPress(button, ClassPress);
		SetVarAssoc(button, "Class", Control::value_t(row + 1)); // multiclass, actually; just a weird system
	}
}

static void OnLoad()
{
	Window* win = GemRB::LoadWindow(10, "GUICG");
	ClassWindow = win;
	PositionCharGenWin(win);

	const std::string RaceName = GUICommon::GetRaceRowName(Slot());
	MCRowIndices.clear();
	AutoTable ClassRaceTable = Cell::Load("clsrcreq");
	for (int i = 0; i < int(CommonTables::Classes->GetRowCount()); i++) {
		const std::string ClassName = CommonTables::Classes->GetRowName(i);
		if (!Cell::True(CommonTables::Classes, ClassName, "MULTI")) continue; // not a multiclass
		MCRowIndices.emplace_back(i, Cell::Int(ClassRaceTable, ClassName, RaceName));
	}

	ButtonCount = 10;
	if (MCRowIndices.size() > 10) {
		// add another button, there's another slot left
		Button* extramc = CreateButton(win, 15, Region(18, 250, 271, 20));
		SetState(extramc, IE_GUI_BUTTON_DISABLED);
		RadioButton(extramc);
		SetSprites(extramc, "GUICGBC", 0, 0, 1, 2, 3);
		ButtonCount = 11;
	}
	if (MCRowIndices.size() > 11) {
		// bah, also add a scrollbar
		ScrollBar* sb = CreateScrollBar(win, 1000, Region(290, 50, 16, 220), "GUISCRCW");
		SetScrollVarAssoc(sb, "TopIndex", 0, 0, int(MCRowIndices.size()) - 11);
		OnChange(sb, RedrawMCs);
		win->SetEventProxy(sb);
	}

	BackAndDone(win, 14, 0, BackPress, NextPress);
	SetLabel(GetControl(win, 12), 17244);
	SetDisabled(GetControl(win, 0), true);
	RedrawMCs();
	Focus(win);
}
}

// ---- GUICG22.py: kit ----
namespace GUICG22 {
static WindowRef KitWindow;
static std::string ClassName, RaceName;
static AutoTable KitTable, SchoolList;
static int TopIndex = 0;
static int RowCount = 10;
static bool Init = false;
static int KitSelected = 0; // store clicked kit on redraw as number within RowCount

static Button* KitButton(int i)
{
	return GetControl<Button>(KitWindow.Get(), i < 4 ? i + 1 : i + 5);
}

static bool RaceAllowsKit(const String& KitName)
{
	AutoTable ClassRaceTable = Cell::Load("clsrcreq");
	std::string CRKitName = MBStringFromString(KitName);
	if (ClassRaceTable->GetRowIndex(CRKitName) == Table2DA::npos) { // no kit entry, look at class
		CRKitName = ClassName;
	}
	return Cell::Int(ClassRaceTable, CRKitName, RaceName) != 0;
}

static void RedrawKits(Control* = nullptr)
{
	TopIndex = int(GemRB::GetVar("TopIndex"));
	std::vector<long> EnabledButtons;
	for (int i = 0; i < RowCount; i++) {
		Button* button = KitButton(i);
		SetState(button, IE_GUI_BUTTON_DISABLED);
		std::optional<long> KitIndex = 0; // none for "*"
		String KitName;
		if (!KitTable) {
			KitName = Cell::Ref(CommonTables::ClassText, ClassName, "LOWER");
		} else {
			KitIndex = Cell::Number(Cell::Str(KitTable, i + TopIndex, 0));
			if (ClassName == "MAGE") {
				KitName = Cell::Ref(SchoolList, i + TopIndex, 0);
				if (KitIndex == 0) {
					KitName = Cell::Ref(SchoolList, "GENERALIST", "NAME_REF");
					SetState(button, IE_GUI_BUTTON_ENABLED);
					if (Init) { // preselection of mage plain kit
						SetState(button, IE_GUI_BUTTON_SELECTED);
						KitSelected = i + TopIndex;
						Init = false;
					}
				}
				if (KitIndex && RaceAllowsKit(KitName)) {
					EnabledButtons.push_back(*KitIndex - 21);
				}
			} else if (KitIndex.value_or(0)) {
				KitName = Cell::Ref(CommonTables::KitList, int(*KitIndex), 1);
			} else {
				KitName = Cell::Ref(CommonTables::ClassText, ClassName, "LOWER");
			}
		}
		SetText(button, KitName);
		const bool listed = std::find(EnabledButtons.begin(), EnabledButtons.end(), i + TopIndex) != EnabledButtons.end();
		if ((EnabledButtons.empty() && RaceAllowsKit(KitName)) || listed) {
			SetState(button, IE_GUI_BUTTON_ENABLED);
			if (Init && i + TopIndex > 0) {
				SetState(button, IE_GUI_BUTTON_SELECTED);
				KitSelected = i + TopIndex;
				Init = false;
			}
		}
		if (!KitIndex) continue;
		if (Init && i + TopIndex == 0) {
			if (!EnabledButtons.empty()) {
				GemRB::SetVar("ButtonPressed", ieDword(EnabledButtons[0])); // but leave Init==1
			} else {
				GemRB::SetVar("ButtonPressed", 0);
				SetState(button, IE_GUI_BUTTON_SELECTED);
				KitSelected = i + TopIndex;
				Init = false;
			}
		}
		if (!Init && i + TopIndex == KitSelected) { // remark selection state on redraw
			SetState(button, IE_GUI_BUTTON_SELECTED);
		}
	}
}

static void KitPress(Control* = nullptr)
{
	KitSelected = int(GemRB::GetVar("ButtonPressed")) + TopIndex;
	int KitIndex = 0;
	if (KitTable) {
		KitIndex = int(Cell::Int(KitTable, KitSelected, 0));
		if (ClassName == "MAGE") {
			KitIndex = KitSelected == 0 ? 0 : KitSelected + 21;
		}
	}

	// hack: -21 to make the generalist 0; 0 so bards don't get schools
	GemRB::SetVar("MAGESCHOOL", ClassName == "MAGE" && KitIndex != 0 ? ieDword(KitIndex - 21) : 0);

	TextArea* ta = GetControl<TextArea>(KitWindow.Get(), 5);
	if (KitIndex == 0) {
		SetText(ta, Cell::Str(CommonTables::ClassText, ClassName, "DESCSTR"));
	} else {
		SetText(ta, Cell::Str(CommonTables::KitList, KitIndex, 3));
	}
	SetState(GetControl<Button>(KitWindow.Get(), 7), IE_GUI_BUTTON_ENABLED);
	GemRB::SetVar("Class Kit", ieDword(KitIndex));
}

static void BackPress()
{
	GemRB::SetVar("Class Kit", 0); // reverting the value so we are idempotent
	GemRB::SetVar("MAGESCHOOL", 0);
	KitWindow.Close();
	Next("GUICG2");
}

static void NextPress()
{
	KitWindow.Close();

	// make gnomes always kitted
	const int KitIndex = int(GemRB::GetVar("Class Kit"));
	const int MageSchool = int(GemRB::GetVar("MAGESCHOOL"));
	long KitValue = 0;
	if (MageSchool && !KitIndex) {
		KitValue = Cell::Int(SchoolList, MageSchool, 3);
	} else if (KitIndex) {
		// ees added another column, simplifying the mage mess
		// all new kits rely on it
		const std::string KitRowName = CommonTables::KitList->GetRowName(KitIndex);
		KitValue = Cell::Int(CommonTables::KitList, KitRowName, GameCheck::IsAnyEE() ? "KITIDS" : "UNUSABLE");
	}

	// save the kit
	GemRB::SetPlayerStat(Slot(), IE_KIT, KitValue);
	Next("CharGen4"); // abilities
}

static void OnLoad()
{
	const int MyChar = Slot();
	RaceName = GUICommon::GetRaceRowName(MyChar);
	ClassName = CommonTables::Classes->GetRowName(GemRB::GetPlayerStat(MyChar, IE_HITPOINTS)); // barbarian hack

	KitTable = Cell::Load(Cell::Str(Cell::Load("kittable"), ClassName, RaceName), true);
	SchoolList = Cell::Load("magesch");

	// there is a specialist mage window, but it is easier to use
	// the class kit window for both
	Window* win = GemRB::LoadWindow(22, "GUICG");
	KitWindow = win;
	PositionCharGenWin(win);

	if (ClassName == "MAGE") {
		SetLabel(GetControl(win, 0xfffffff), 595);
	}

	for (int i = 0; i < 10; i++) {
		SetState(KitButton(i), IE_GUI_BUTTON_DISABLED);
		RadioButton(KitButton(i));
	}

	if (!KitTable) { // sorcerer or monk
		RowCount = 1;
	} else if (ClassName == "MAGE") { // mages
		RowCount = int(SchoolList->GetRowCount());
	} else {
		RowCount = int(KitTable->GetRowCount());
	}

	TopIndex = 0;
	GemRB::SetVar("TopIndex", 0);

	const int tmpRowCount = RowCount;
	if (RowCount > 10) { // create 11th kit button
		Button* extrakit = CreateButton(win, 15, Region(18, 250, 271, 20));
		SetState(extrakit, IE_GUI_BUTTON_DISABLED);
		SetFlags(extrakit, IE_GUI_BUTTON_RADIOBUTTON | IE_GUI_BUTTON_CAPS, BitOp::OR);
		SetSprites(extrakit, "GUICGBC", 0, 0, 1, 2, 3);
		RowCount = 11;
	}

	if (tmpRowCount > 11) { // create scrollbar
		ScrollBar* sb = CreateScrollBar(win, 1000, Region(290, 50, 16, 220), "GUISCRCW");
		SetScrollVarAssoc(sb, "TopIndex", tmpRowCount - 10, 0, tmpRowCount - 10);
		OnChange(sb, RedrawKits);
		win->SetEventProxy(sb);
	}

	for (int i = 0; i < RowCount; i++) {
		SetVarAssoc(KitButton(i), "ButtonPressed", Control::value_t(i));
		OnPress(KitButton(i), KitPress);
	}

	BackAndDone(win, 8, 7, BackPress, NextPress);
	SetLabel(GetControl(win, 5), 17247);

	Init = true;
	RedrawKits();
	KitPress();
	Focus(win);
}
}

// ---- GUICG3.py: alignment ----
namespace GUICG3 {
static WindowRef AlignmentWindow;

static void AlignmentPress(Control*)
{
	const int Alignment = int(GemRB::GetVar("Alignment"));
	SetText(GetControl(AlignmentWindow.Get(), 11), Cell::Str(CommonTables::Aligns, Alignment, 1));
	SetDisabled(GetControl(AlignmentWindow.Get(), 0), false);
	GemRB::SetVar("Alignment", ieDword(Cell::Int(CommonTables::Aligns, Alignment, 3)));
}

static void BackPress()
{
	AlignmentWindow.Close();
	GemRB::SetVar("Alignment", ieDword(-1)); // scrapping the alignment value
	Next("CharGen4");
}

static void NextPress()
{
	AlignmentWindow.Close();
	GemRB::SetPlayerStat(Slot(), IE_ALIGNMENT, long(GemRB::GetVar("Alignment")));
	Next("CharGen5"); // appearance
}

static void OnLoad()
{
	const std::string KitName = GUICommon::GetKitRowName(Slot());
	AutoTable AlignmentOk = Cell::Load("ALIGNMNT");

	Window* win = GemRB::LoadWindow(3, "GUICG");
	AlignmentWindow = win;
	PositionCharGenWin(win);

	for (int i = 0; i < 9; i++) {
		Button* button = GetControl<Button>(win, i + 2);
		RadioButton(button);
		SetState(button, IE_GUI_BUTTON_DISABLED);
		SetText(button, Cell::Str(CommonTables::Aligns, i, 0));

		if (Cell::True(AlignmentOk, KitName, Cell::Str(CommonTables::Aligns, i, 4))) {
			SetState(button, IE_GUI_BUTTON_ENABLED);
			OnPress(button, AlignmentPress);
			SetVarAssoc(button, "Alignment", Control::value_t(i));
		}
	}

	BackAndDone(win, 13, 0, BackPress, NextPress);
	SetLabel(GetControl(win, 11), 9602);
	SetDisabled(GetControl(win, 0), true);
	Focus(win);
}
}

// ---- GUICG4.py: abilities ----
namespace GUICG4 {
static WindowRef AbilityWindow;
static int Minimum = 0;
static int Maximum = 0;
static int Add = 0;
static int KitIndex = 0;
static bool HasStrExtra = false;
static bool AllPoints18 = false;

static std::string AbilityVar(int index)
{
	return std::format("Ability {}", index);
}

static void CalcLimits(int Abidx)
{
	static AutoTable Abracead = Cell::Load("ABRACEAD");
	static AutoTable Abclsmod = Cell::Load("ABCLSMOD", true);
	static AutoTable Abclasrq = Cell::Load("ABCLASRQ");
	static AutoTable Abracerq = Cell::Load("ABRACERQ");

	const std::string RaceName = GUICommon::GetRaceRowName(Slot());
	const auto Race = Abracerq->GetRowIndex(RaceName);
	Minimum = std::max(3, int(Cell::Int(Abracerq, Race, Abidx * 2)));
	Maximum = std::max(18, int(Cell::Int(Abracerq, Race, Abidx * 2 + 1)));
	Minimum = std::max(Minimum, int(Cell::Int(Abclasrq, KitIndex, Abidx)));

	Add = int(Cell::Int(Abracead, Abracead->GetRowIndex(RaceName), Abidx));
	Minimum += Add;
	Maximum += Add;

	if (Abclsmod) {
		const int tmp = int(Cell::Int(Abclsmod, KitIndex, Abidx));
		Maximum += tmp;
		Add += tmp;
	}

	Minimum = std::max(Minimum, 1);
	Maximum = std::min(Maximum, 25);
}

// add a counter to the title label
static void UpdatePointsLabel(int points)
{
	SetText(GetControl(AbilityWindow.Get(), 0x10000000), GemRB::GetString(ieStrRef(11976)) + u": " + ToText(points));
	SetText(GetControl(AbilityWindow.Get(), 0x10000000 + 40), ToText(points));
}

static void SetAbilityScoreLabel(int index, int score, int strExtra, int mod = 0)
{
	Control* label = GetControl(AbilityWindow.Get(), ScriptingId(0x10000003 + index));
	if (index == 0 && HasStrExtra && score == 18 - mod && (mod == 1 || strExtra > 0)) {
		// display 2 digits of exceptional strength, with 00 for 100
		SetText(label, StringFromASCII(std::format("18/{:02}", strExtra % 100)));
	} else {
		SetText(label, ToText(score + mod));
	}

	// reusing logic here since both +, -, rolling and recalling needs it
	SetState(GetControl<Button>(AbilityWindow.Get(), 0), GemRB::GetVar("Ability -1") == 0 ? IE_GUI_BUTTON_ENABLED : IE_GUI_BUTTON_DISABLED);
}

static void SetPointsLeft(int points)
{
	GemRB::SetVar("Ability -1", ieDword(points)); // holds the points available to distribute
	SetText(GetControl(AbilityWindow.Get(), 0x10000002), ToText(points));
}

static void RollPress(Control* = nullptr)
{
	GemRB::SetVar("Ability", 0);
	SetPointsLeft(0);

	int e = 0;
	if (HasStrExtra) {
		e = AllPoints18 ? 100 : GemRB::Roll(1, 100, 0);
	}
	GemRB::SetVar("StrExtra", ieDword(e));

	int total = 0;
	int totMax = 108; // ensure the loop will complete
	// roll stats until total points are 75 or above
	while (total < 75 && totMax >= 75) {
		total = 0;
		totMax = 0;

		for (int i = 0; i < 6; i++) {
			CalcLimits(i);
			totMax += Maximum;

			int v = 0;
			if (AllPoints18) {
				v = 18;
			} else if (Maximum <= Minimum) {
				// this is what the code used to do in this degenerate situation
				v = Maximum;
			} else {
				// roll until the result falls in the allowed range
				while (v < Minimum || v > Maximum) {
					v = GemRB::Roll(3, 6, Add);
				}
			}

			GemRB::SetVar(AbilityVar(i).c_str(), ieDword(v));
			total += v;
			SetAbilityScoreLabel(i, v, e);
		}
	}

	UpdatePointsLabel(total);
	AllPoints18 = false;
}

static void GiveAll18(Control*)
{
	AllPoints18 = true;
	RollPress();
}

static void Describe(int Abidx)
{
	CalcLimits(Abidx);
	Token("MINIMUM", Minimum);
	Token("MAXIMUM", Maximum);
	SetText(GetControl(AbilityWindow.Get(), 29), Cell::Ref(CommonTables::Ability, Abidx, 1));
}

static void JustPress(Control* button)
{
	Describe(int(button->GetValue()));
}

static void MinusPress(Control* button)
{
	const int Abidx = int(button->GetValue());
	const int Ability = int(GemRB::GetVar(AbilityVar(Abidx).c_str()));
	Describe(Abidx);
	if (Ability <= Minimum) return;
	GemRB::SetVar(AbilityVar(Abidx).c_str(), ieDword(Ability - 1));
	SetPointsLeft(int(GemRB::GetVar("Ability -1")) + 1);
	SetAbilityScoreLabel(Abidx, Ability, int(GemRB::GetVar("StrExtra")), -1);
}

static void PlusPress(Control* button)
{
	const int Abidx = int(button->GetValue());
	const int Ability = int(GemRB::GetVar(AbilityVar(Abidx).c_str()));
	Describe(Abidx);
	const int PointsLeft = int(GemRB::GetVar("Ability -1")) - 1;
	if (PointsLeft == -1 || Ability >= Maximum) return;
	GemRB::SetVar(AbilityVar(Abidx).c_str(), ieDword(Ability + 1));
	SetPointsLeft(PointsLeft);
	SetAbilityScoreLabel(Abidx, Ability, int(GemRB::GetVar("StrExtra")), 1);
}

static void EmptyPress(Control*)
{
	SetLabel(GetControl(AbilityWindow.Get(), 29), 17247);
}

static void StorePress(Control*)
{
	GemRB::SetVar("StoredStrExtra", GemRB::GetVar("StrExtra"));
	for (int i = -1; i < 6; i++) {
		GemRB::SetVar(std::format("Stored {}", i).c_str(), GemRB::GetVar(AbilityVar(i).c_str()));
	}
	// enable recall
	SetState(GetControl<Button>(AbilityWindow.Get(), 38), IE_GUI_BUTTON_ENABLED);
}

static void RecallPress(Control*)
{
	const int e = int(GemRB::GetVar("StoredStrExtra"));
	GemRB::SetVar("StrExtra", ieDword(e));
	int Total = 0;
	for (int i = -1; i < 6; i++) {
		const int v = int(GemRB::GetVar(std::format("Stored {}", i).c_str()));
		Total += v;
		GemRB::SetVar(AbilityVar(i).c_str(), ieDword(v));
		// for i = -1 this is the label 0x10000002: the points left
		SetAbilityScoreLabel(i, v, e);
	}
	UpdatePointsLabel(Total);
}

static void BackPress()
{
	AbilityWindow.Close();
	Next("CharGen5");
}

static void NextPress()
{
	AbilityWindow.Close();
	for (int i = 0; i < int(CommonTables::Ability->GetRowCount()); i++) {
		GemRB::SetPlayerStat(Slot(), unsigned(Cell::Int(CommonTables::Ability, i, 3)), long(GemRB::GetVar(AbilityVar(i).c_str())));
	}
	GemRB::SetPlayerStat(Slot(), IE_STREXTRA, long(GemRB::GetVar("StrExtra")));
	Next("CharGen6");
}

static void OnLoad()
{
	AllPoints18 = false;
	const int MyChar = Slot();

	// if the class uses the warrior table for saves, then it may have the extra strength
	HasStrExtra = Cell::Int(CommonTables::Classes, GUICommon::GetClassRowName(MyChar), "STREXTRA") == 1;

	// a missing row reads the 0 defaults, which work fine
	KitIndex = int(Cell::Load("ABCLASRQ")->GetRowIndex(GUICommon::GetKitRowName(MyChar)));

	Window* win = GemRB::LoadWindow(4, "GUICG");
	AbilityWindow = win;
	if (GameCheck::IsBG2()) {
		PositionCharGenWin(win);
	}

	Button* cheat = CreateButton(win, 2000, Region(0, 0, 0, 0));
	OnPress(cheat, GiveAll18);
	SetHotKey(cheat, KeyboardKey('8'), GEM_MOD_CTRL, true);

	SetLabel(GetControl(win, 2), 11982); // reroll
	SetLabel(GetControl(win, 37), 17373); // store
	SetLabel(GetControl(win, 38), 17374); // recall
	SetState(GetControl<Button>(win, 38), IE_GUI_BUTTON_DISABLED);
	BackAndDone(win, 36, 0, BackPress, NextPress);

	RollPress();
	for (int i = 0; i < 6; i++) {
		Button* button = GetControl<Button>(win, i + 30);
		OnPress(button, JustPress);
		button->SetValue(Control::value_t(i));
		// delete the labels and use the buttons instead
		if (GameCheck::IsBG2()) {
			OnMouseLeave(button, EmptyPress);
			DeleteControl(win, ScriptingId(i + 0x10000009));
			SetText(button, Cell::Ref(CommonTables::Ability, i, 0));
			SetFlags(button, IE_GUI_BUTTON_ALIGN_RIGHT, BitOp::OR);
			SetState(button, IE_GUI_BUTTON_LOCKED);
		}

		button = GetControl<Button>(win, i * 2 + 16);
		OnPress(button, PlusPress);
		button->SetValue(Control::value_t(i));
		button->SetActionInterval(200);

		button = GetControl<Button>(win, i * 2 + 17);
		OnPress(button, MinusPress);
		button->SetValue(Control::value_t(i));
		button->SetActionInterval(200);
	}

	SetLabel(GetControl(win, 29), 17247);
	OnPress(GetControl(win, 37), StorePress);
	OnPress(GetControl(win, 38), RecallPress);
	OnPress(GetControl(win, 2), RollPress);
	Focus(win);
}
}

// ---- GUICG15.py: racial enemy ----
namespace GUICG15 {
static WindowRef RaceWindow;
static AutoTable RaceTable;
constexpr int LISTSIZE = 11;

static void RacePress(Control*)
{
	const auto Row = RaceTable->FindTableValue(1, long(GemRB::GetVar("HatedRace")));
	SetText(GetControl(RaceWindow.Get(), 2), Cell::Str(RaceTable, Row, 2));
	SetState(GetControl<Button>(RaceWindow.Get(), 5), IE_GUI_BUTTON_ENABLED);
}

static void DisplayRaces(Control* = nullptr)
{
	const int TopIndex = int(GemRB::GetVar("TopIndex"));
	for (int i = 0; i < LISTSIZE; i++) {
		Button* button = GetControl<Button>(RaceWindow.Get(), i + 6);
		if (!Cell::True(RaceTable, i + TopIndex, 0)) {
			SetText(button, String());
			SetDisabled(button, true);
		} else {
			SetText(button, Cell::Str(RaceTable, i + TopIndex, 0));
			SetDisabled(button, false);
			OnPress(button, RacePress);
			SetVarAssoc(button, "HatedRace", Control::value_t(Cell::Int(RaceTable, i + TopIndex, 1)));
		}
	}
}

static void BackPress()
{
	RaceWindow.Close();
	GemRB::SetPlayerStat(Slot(), IE_HATEDRACE, 0); // scrapping the race value
	Next("CharGen6");
}

static void NextPress()
{
	RaceWindow.Close();
	GemRB::SetPlayerStat(Slot(), IE_HATEDRACE, long(GemRB::GetVar("HatedRace")));
	Next("GUICG7"); // mage spells
}

static void OnLoad()
{
	const std::string TableName = Cell::Str(CommonTables::ClassSkills, GUICommon::GetClassRowName(Slot()), "HATERACE");
	if (TableName == "*") {
		Next("GUICG7");
		return;
	}
	Window* win = GemRB::LoadWindow(15, "GUICG");
	RaceWindow = win;
	PositionCharGenWin(win);
	RaceTable = Cell::Load(TableName);

	GemRB::SetVar("TopIndex", 0);
	ScrollBar* sb = GetControl<ScrollBar>(win, 1);
	SetScrollVarAssoc(sb, "TopIndex", std::max(0, int(RaceTable->GetRowCount()) - LISTSIZE));
	OnChange(sb, DisplayRaces);
	win->SetEventProxy(sb);

	for (int i = 0; i < LISTSIZE; i++) {
		RadioButton(GetControl<Button>(win, i + 6));
	}

	GemRB::SetVar("HatedRace", 0);

	BackAndDone(win, 4, 5, BackPress, NextPress);
	SetState(GetControl<Button>(win, 5), IE_GUI_BUTTON_DISABLED);
	SetLabel(GetControl(win, 2), 17256);
	Focus(win);
	DisplayRaces();
}
}

// ---- GUICG7.py: mage spells ----
namespace GUICG7 {
static void OnLoad()
{
	const int MyChar = Slot();
	std::string TableName = Cell::Str(CommonTables::ClassSkills, GUICommon::GetClassRowName(MyChar), "MAGESPELL");

	// make sure we have a correct table
	if (TableName == "*") {
		Next("GUICG6");
		return;
	}

	// get our kit index
	const int KitIndex = GUICommon::GetKitIndex(MyChar);
	long KitValue = 0x4000;
	if (KitIndex) {
		if (GameCheck::IsAnyEE()) {
			KitValue = Cell::Int(CommonTables::KitList, CommonTables::KitList->GetRowName(KitIndex), "KITIDS");
		} else {
			KitValue = Cell::Int(Cell::Load("magesch"), KitIndex - 21, 3);
		}

		// bards have kits too
		if (KitValue == -1) {
			KitValue = 0x4000; // we only need it for the spells, so this is ok
		}
	}

	// dragon disciples have their own table for the -1 spells per level penalty
	// howevere as kits they're treated as specialists, so get +1, therefore the table has -2
	// currently all such kits get treated the same way, since the table is not in kitlist.2da
	if (Spellbook::IsSorcererKit(MyChar)) {
		TableName = "MXSPLDD";
	}

	// open up the spell selection window
	const auto IsMulti = GUICommon::IsMultiClassed(MyChar, true);
	int Level = GemRB::GetPlayerStat(MyChar, IE_LEVEL);
	if (IsMulti[0] > 1) {
		// GemRB looks only at the first class here: it breaks out of its loop right away
		const std::string ClassName = GUICommon::GetClassRowNameByClass(IsMulti[1]);
		if (Cell::Str(CommonTables::ClassSkills, ClassName, "MAGESPELL") != "*") {
			Level = GemRB::GetPlayerStat(MyChar, IE_LEVEL2);
		}
	}

	LUSpellSelection::OpenSpellsWindow(MyChar, TableName, Level, Level, int(KitValue), true);
}
}

static std::vector<int> CurrentLevels()
{
	return { GemRB::GetPlayerStat(Slot(), IE_LEVEL), GemRB::GetPlayerStat(Slot(), IE_LEVEL2), GemRB::GetPlayerStat(Slot(), IE_LEVEL3) };
}

// ---- GUICG6.py: thief skills ----
namespace GUICG6 {
static WindowRef SkillWindow;

static void RedrawSkills()
{
	SetDisabled(GetControl(SkillWindow.Get(), 0), GemRB::GetVar("SkillPointsLeft") != 0);
}

static void BackPress()
{
	SkillWindow.Close();
	Next("CharGen6");
}

static void NextPress()
{
	SkillWindow.Close();
	LUSkillsSelection::SkillsSave(Slot());
	Next("GUICG9"); // weapon proficiencies
}

static void OnLoad()
{
	Window* win = GemRB::LoadWindow(6, "GUICG");
	SkillWindow = win;
	PositionCharGenWin(win);

	LUSkillsSelection::SetupSkillsWindow(Slot(), LUSkillsSelection::LUSKILLS_TYPE_CHARGEN, win, RedrawSkills, { 0, 0, 0 }, CurrentLevels());

	// can't be moved earlier as this var will be set in the setup call above
	if (!GemRB::GetVar("SkillPointsLeft")) { // skipping
		SkillWindow.Close();
		Next("GUICG9");
		return;
	}

	BackAndDone(win, GameCheck::IsAnyEE() ? 31 : 25, 0, BackPress, NextPress);
	RedrawSkills();
	Focus(win);
}
}

// ---- GUICG9.py: weapon proficiencies ----
namespace GUICG9 {
static WindowRef SkillWindow;

static void RedrawSkills()
{
	SetDisabled(GetControl(SkillWindow.Get(), 0), GemRB::GetVar("ProfsPointsLeft") > 0);
}

static void BackPress()
{
	SkillWindow.Close();
	Next("CharGen6");
}

static void NextPress()
{
	SkillWindow.Close();
	LUProfsSelection::ProfsSave(Slot(), LUProfsSelection::LUPROFS_TYPE_CHARGEN);
	Next("CharGen7"); // appearance
}

static void OnLoad()
{
	Window* win = GemRB::LoadWindow(9, "GUICG");
	SkillWindow = win;
	LUProfsSelection::SetupProfsWindow(Slot(), LUProfsSelection::LUPROFS_TYPE_CHARGEN, win, RedrawSkills, { 0, 0, 0 }, CurrentLevels());
	BackAndDone(win, 77, 0, BackPress, NextPress);
	RedrawSkills();
	Focus(win);
}
}

// ---- GUICG5.py: name ----
namespace GUICG5 {
static WindowRef NameWindow;

static void EditChange(Control* = nullptr)
{
	SetDisabled(GetControl(NameWindow.Get(), 0), GetControl(NameWindow.Get(), 2)->QueryText().empty());
}

static void OnLoad()
{
	Window* win = GemRB::LoadWindow(5, "GUICG");
	NameWindow = win;

	Button* BackButton = GetControl<Button>(win, 3);
	SetLabel(BackButton, 15416);
	OnPress(BackButton, [](Control*) { NameWindow.Close(); });

	Button* DoneButton = GetControl<Button>(win, 0);
	SetLabel(DoneButton, 11973);
	MakeDefault(DoneButton);

	Control* NameField = GetControl(win, 2);
	SetText(NameField, GemRB::GetToken("CHARNAME"));
	EditChange();

	OnPress(DoneButton, [](Control*) {
		// seems like a good idea to store it here for the time being
		GemRB::SetToken("CHARNAME", GetControl(NameWindow.Get(), 2)->QueryText());
		NameWindow.Close();
		Next("CharGen9");
	});
	OnChange(NameField, EditChange);

	win->DisplayModal(Window::ModalShadow::Gray);
	Focus(NameField);
}
}

// ---- GUICG23.py: biography ----
namespace GUICG23 {
static WindowRef BioWindow;

static void CancelPress(Control*)
{
	BioWindow.Close();
	Next("CharGen9");
}

static void OnLoad()
{
	Window* win = GemRB::LoadWindow(23, "GUICG");
	BioWindow = win;
	PositionCharGenWin(win);
	DeleteControl(win, 5);

	TextArea* EditTextArea = ReplaceWithTextArea(win, 3, "NORMAL");
	AddAlias(EditTextArea, "BIO", 0, true);
	SetFlags(EditTextArea, IE_GUI_TEXTAREA_EDITABLE, BitOp::OR);
	SetColor(EditTextArea, Color(215, 215, 215, 255), TA_COLOR_NORMAL);

	const String BIO = GemRB::GetToken("BIO");
	if (!BIO.empty()) {
		SetText(EditTextArea, BIO);
	} else {
		SetLabel(EditTextArea, 15882);
	}

	Control* OkButton = GetControl(win, 1);
	SetLabel(OkButton, 11973);
	Control* ClearButton = GetControl(win, 4);
	SetLabel(ClearButton, 34881);
	Control* CancelButton = GetControl(win, 2);
	SetLabel(CancelButton, 12896);
	MakeEscape(CancelButton);

	OnPress(OkButton, [](Control*) {
		GemRB::SetToken("BIO", GemRB::GetView<TextArea>("BIO", 0)->QueryText());
		CancelPress(nullptr);
	});
	OnPress(ClearButton, [](Control*) {
		TextArea* ta = GemRB::GetView<TextArea>("BIO", 0);
		SetText(ta, String());
		Focus(ta);
	});
	OnPress(CancelButton, CancelPress);
	Focus(EditTextArea);
}
}

// ---- GUICG24.py: where to import from ----
namespace GUICG24 {
static WindowRef ImportWindow;

static void OnLoad()
{
	Window* win = GemRB::LoadWindow(24, "GUICG");
	ImportWindow = win;

	SetLabel(GetControl(win, 0), 53605);
	auto choice = [win](ScriptingId id, int strref, const char* script) {
		Control* button = GetControl(win, id);
		SetLabel(button, strref);
		OnPress(button, [script](Control*) {
			ImportWindow.Close();
			Next(script);
		});
		return button;
	};
	choice(1, 53604, "ImportFile");
	choice(2, 53602, "ImportGame");
	MakeEscape(choice(3, 13727, "CharGen"));
	win->DisplayModal(Window::ModalShadow::Gray);
}
}

// ---- ImportFile.py ----
namespace ImportFile {
static WindowRef ImportWindow;

static void CancelPress()
{
	ImportWindow.Close();
	Next("CharGen");
}

static void DonePress()
{
	const int MyChar = Slot();
	const std::string FileName = MBStringFromString(GetControl(ImportWindow.Get(), 2)->QueryText());
	GemRB::CreatePlayer(ResRef(FileName), MyChar | 0x8000, true, 11); // 11 = force bg2
	GemRB::SetToken("CHARNAME", GemRB::GetPlayerName(MyChar));
	ImportWindow.Close();
	// the medium portrait isn't available, so we copy the original hack
	const std::string SmallPortrait = GemRB::GetPlayerPortraitRef(MyChar, 1).c_str();
	const std::string MediumPortrait = SmallPortrait.substr(0, SmallPortrait.empty() ? 0 : SmallPortrait.length() - 1) + "M";
	GemRB::SetToken("SmallPortrait", StringFromASCII(SmallPortrait));
	GemRB::SetToken("LargePortrait", StringFromASCII(MediumPortrait));
	Next("CharGen7");
	GemRB::SetVar("ImportedChar", 1);
}

static Window* Open(int strref, void (*onDone)())
{
	Window* win = GemRB::LoadWindow(20, "GUICG");
	PositionCharGenWin(win);
	SetLabel(GetControl(win, 4), strref);
	BackAndDone(win, 1, 0, CancelPress, onDone);
	SetLabel(GetControl(win, 0), 2610);
	SetDisabled(GetControl(win, 0), true);
	return win;
}

static void OnLoad()
{
	Window* win = Open(10963, DonePress);
	ImportWindow = win;
	TextArea* list = GetControl<TextArea>(win, 2);
	ListResources(list, DIRECTORY_CHR_EXPORTS);
	OnSelect(list, [](Control*) { SetDisabled(GetControl(ImportWindow.Get(), 0), false); });
	Focus(win);
}
}

// ---- ImportGame.py: GemRB itself only has the window ----
namespace ImportGame {
static void Done2Press(Control*)
{
	ImportFile::ImportWindow.Close();
	Next("Start");
}

static void Done1Press()
{
	Button* DoneButton = GetControl<Button>(ImportFile::ImportWindow.Get(), 0);
	SetLabel(DoneButton, 11973);
	SetState(DoneButton, IE_GUI_BUTTON_DISABLED);
	OnPress(DoneButton, Done2Press);
}

static void OnLoad()
{
	Window* win = ImportFile::Open(53774, Done1Press);
	ImportFile::ImportWindow = win;
	Focus(win);
}
}

// ---- CharGenEnd.py ----
namespace CharGenEnd {

static void CustomizeChar(int MyChar)
{
	// save the name and starting xp (can level right away in game)
	GemRB::SetPlayerName(MyChar, GemRB::GetToken("CHARNAME"), 0);

	// does all the rest
	const ResRef LargePortrait(MBStringFromString(GemRB::GetToken("LargePortrait")));
	const ResRef SmallPortrait(MBStringFromString(GemRB::GetToken("SmallPortrait")));
	GemRB::FillPlayerInfo(MyChar, LargePortrait, SmallPortrait);

	// biography
	const String Bio = GemRB::GetToken("BIO");
	ieStrRef BioStrRef = ieStrRef(33347);
	if (!Bio.empty()) {
		BioStrRef = ieStrRef(62016);
		GemRB::CreateString(BioStrRef, Bio);
	}
	GemRB::SetPlayerString(MyChar, 74, BioStrRef);
}

static void RunGame(int MyChar)
{
	if (GameCheck::IsTOB()) {
		// will also add the starting inventory for tob
		GemRB::GameSetExpansion(4);
	}

	if (!GemRB::GetVarOpt("PlayMode")) {
		// when export is done, go to start
		GemRB::SetToken("NextScript", GameCheck::HasTOB() ? u"Start2" : u"Start");
		Next("ExportFile"); // export
		return;
	}

	GemRB::SaveCharacter(MyChar, "gembak");
	// LETS PLAY!!
	CharGenCommon::CloseCharGenWindow();

	// avoid briefly showing the GUI before the bg2 intro cutscene starts
	// however BGT and TUTU users can start bg1 through the same code and
	// that definitely should not hide the GUI
	if (!GameCheck::IsBGT("bg1") && !GameCheck::IsBGEE()) {
		CommonWindow::SetGameGUIHidden(true);
	}

	GemRB::EnterGame();
	if (GemRB::GetVar("ImportedChar")) return;

	// delay equip and sorcerer memo (class pcf needs to run first to set up their spellbook properly)
	GemRB::SetTimedEvent([MyChar]() {
		GemRB::ExecuteString("EquipWeapon()", MyChar);
		if (Spellbook::HasSorcererBook(MyChar) && (GameCheck::IsTOB() || GameCheck::IsBGEE())) {
			GemRB::ChargeSpells(MyChar);
		}
	}, 1);
}

static int StartingGold(const std::string& ClassName)
{
	// setup starting gold (uses a roll dictated by class
	AutoTable GoldTable = Cell::Load("strtgold");
	std::string Closest = ClassName;
	long multiplier = Cell::Int(GoldTable, ClassName, "MULTIPLIER");
	if (multiplier == 0) {
		// bg2 is missing entries
		if (ClassName == "MONK") {
			Closest = "FIGHTER";
		} else if (ClassName == "SORCERER") {
			Closest = "MAGE";
		}
		multiplier = Cell::Int(GoldTable, Closest, "MULTIPLIER");
	}
	return int(GemRB::Roll(int(Cell::Int(GoldTable, Closest, "ROLLS")), int(Cell::Int(GoldTable, Closest, "SIDES")), int(Cell::Int(GoldTable, Closest, "MODIFIER"))) * multiplier);
}

static void OnLoad()
{
	// Lay on hands, turn undead and backstab multiplier get set by the core
	// set my character up
	const int MyChar = Slot();

	BGCommon::SetReputation();

	// don't reset most stats of imported chars
	if (GemRB::GetVar("ImportedChar")) {
		CustomizeChar(MyChar);
		RunGame(MyChar);
		return;
	}

	const std::string ClassName = GUICommon::GetClassRowName(MyChar);

	// weapon proficiencies
	// set the base number of attacks; effects will add the proficiency bonus
	// 2 means 1 attack, because this is the number of attacks in 2 rounds
	GemRB::SetPlayerStat(MyChar, IE_NUMBEROFATTACKS, 2);

	// lore, thac0, hp, and saves
	GemRB::SetPlayerStat(MyChar, IE_MAXHITPOINTS, 0);
	GemRB::SetPlayerStat(MyChar, IE_HITPOINTS, 0);
	LUCommon::SetupSavingThrows(MyChar);
	LUCommon::SetupThaco(MyChar);
	LUCommon::SetupLore(MyChar);
	LUCommon::SetupHP(MyChar);

	// apply class/kit abilities
	GUICommon::ResolveClassAbilities(MyChar, ClassName);

	// alignment based bhaal powers are added in FixInnates later
	// unless we're starting with SoA
	if (GemRB::GetVar("oldgame") == 1 && !GameCheck::IsBGEE()) {
		const auto AlignmentAbbrev = CommonTables::Aligns->FindTableValue("VALUE", long(GemRB::GetPlayerStat(MyChar, IE_ALIGNMENT)));
		GUICommon::AddClassAbilities(MyChar, "abstart", 6, 6, int(AlignmentAbbrev));
	}

	GemRB::SetPlayerStat(MyChar, IE_GOLD, StartingGold(ClassName));

	// bgee added stweapon.2da to disable monks getting the plain staff
	if (GameCheck::IsBGEE()) {
		// 10 is a weapon slot (see slottype.2da row 10)
		AutoTable table = Cell::Load("stweapon");
		const std::string cell = Cell::Str(table, ClassName, "WEAPON");
		// but it has invalid format ...
		if (table->GetRowIndex(ClassName) == Table2DA::npos || cell != table->QueryDefault()) {
			GemRB::CreateItem(MyChar, ResRef(cell), 10, 1, 0, 0);
			GemRB::SetEquippedQuickSlot(MyChar, 0, -1);
		}
	}

	GemRB::SetPlayerStat(MyChar, IE_EA, 2);

	CustomizeChar(MyChar);
	RunGame(MyChar);
}
}

// the steps in CharGenLooks.cpp
namespace GUICG13 { void OnLoad(); }
namespace GUICG19 { void OnLoad(); }

const std::map<std::string, std::function<void()>>& CharGenScripts()
{
	static const std::map<std::string, std::function<void()>> scripts {
		{ "CharGen", CharGen::OnLoad },
		{ "CharGen2", CharGen2::OnLoad },
		{ "CharGen3", CharGen3::OnLoad },
		{ "CharGen4", CharGen4::OnLoad },
		{ "CharGen5", CharGen5::OnLoad },
		{ "CharGen6", CharGen6::OnLoad },
		{ "CharGen7", [] { DisplayOverview(7); } },
		{ "CharGen8", [] { DisplayOverview(8); } },
		{ "CharGen9", [] { DisplayOverview(9); } },
		{ "GUICG1", GUICG1::OnLoad },
		{ "GUICG2", GUICG2::OnLoad },
		{ "GUICG3", GUICG3::OnLoad },
		{ "GUICG4", GUICG4::OnLoad },
		{ "GUICG5", GUICG5::OnLoad },
		{ "GUICG6", GUICG6::OnLoad },
		{ "GUICG7", GUICG7::OnLoad },
		{ "GUICG8", GUICG8::OnLoad },
		{ "GUICG9", GUICG9::OnLoad },
		{ "GUICG10", GUICG10::OnLoad },
		{ "GUICG13", GUICG13::OnLoad },
		{ "GUICG15", GUICG15::OnLoad },
		{ "GUICG19", GUICG19::OnLoad },
		{ "GUICG22", GUICG22::OnLoad },
		{ "GUICG23", GUICG23::OnLoad },
		{ "GUICG24", GUICG24::OnLoad },
		{ "GUIPortraitCommon", [] { GUIPortraitCommon::OnLoad(); } },
		{ "ImportFile", ImportFile::OnLoad },
		{ "ImportGame", ImportGame::OnLoad },
		{ "CharGenEnd", CharGenEnd::OnLoad },
	};
	return scripts;
}

}
