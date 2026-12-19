// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// What character creation, levelling up and dual-classing choose alike: LUProfsSelection.py
// (weapon proficiencies), LUSkillsSelection.py (thief skills), LUSpellSelection.py (mage
// spells) and LUCommon.py's saving throws, THAC0, lore and hit points.
#include "CharGen.h"

#include "Interface.h"
#include "Log.h"
#include "SClassID.h"
#include "ScrollBar.h"
#include "Spellbook.h"
#include "TextArea.h"
#include "ie_stats.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numeric>
#include <stdexcept>
#include <strings.h>

namespace ie::gs {

using namespace GUIClasses;

constexpr ScriptingId LABEL = 0x10000000;

static int Var(const std::string& name)
{
	return int(GemRB::GetVar(name.c_str()));
}

static void SetVar(const std::string& name, int value)
{
	GemRB::SetVar(name.c_str(), ieDword(value));
}

static int Sum(const std::vector<int>& v)
{
	return std::accumulate(v.begin(), v.end(), 0);
}

// a +/- button that can't be used is hidden too
static void ShowStepButton(Button* button, bool on)
{
	SetState(button, on ? IE_GUI_BUTTON_ENABLED : IE_GUI_BUTTON_DISABLED);
	SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, on ? BitOp::NAND : BitOp::OR);
}

// the class whose skills count: the one dualled to, the newer of a dual, or the class
static std::string ActiveClassName(int pc, int classid, const GUICommon::DualInfo& IsDual)
{
	if (classid) return GUICommon::GetClassRowNameByClass(classid);
	if (IsDual.status) return IsDual.second;
	return GUICommon::GetClassRowName(pc);
}

static bool IsBG2Window()
{
	return GameCheck::IsBG2() || GameCheck::IsAnyEE();
}

// ---- LUProfsSelection.py ----
namespace LUProfsSelection {

static WindowRef ProfsWindow;
static std::function<void()> ProfsCallback;
static int OffsetSum = 0, OffsetButton1 = 0, OffsetLabel = 0, OffsetStar = 0, OffsetPress = 0;
static int SecondButton1 = -1, SecondStar = -1, SecondLabel = -1; // iwd's second column
static bool OddIDs = false;
static ScriptingId TextAreaID = 0;
static std::string ClassNameSave;
static int PointsLeft = 0;
static int NumButtons = 0;
static int ProfsColumn = 0;
static AutoTable ProfsTable;
static AutoTable ClassWeaponsTable;
static int TableOffset = 0;
static int ProfsType = 0;

static void Describe(int Pos)
{
	SetText(GetControl(ProfsWindow.Get(), TextAreaID), Cell::Str(ProfsTable, Pos + TableOffset, 2));
}

// the first visible proficiency after the ones the class can't have
static int Redraw(int TopIndex)
{
	Window* win = ProfsWindow.Get();
	SetText(GetControl(win, LABEL + OffsetSum), ToText(PointsLeft));
	std::vector<int> SkipProfs;

	for (int i = 0; i < NumButtons; i++) {
		const int Pos = TopIndex + i;
		const std::string ProfName = Cell::Str(ProfsTable, Pos + TableOffset, 1); // we add the bg1 skill count offset
		long MaxProf;
		if (ClassWeaponsTable) { // iwd
			MaxProf = Cell::Int(ClassWeaponsTable, ClassNameSave, ProfsTable->GetRowName(Pos));
		} else {
			MaxProf = Cell::Int(ProfsTable, Pos + TableOffset, ProfsColumn);
			const long ref = Cell::Number(ProfName).value_or(-1);
			if (ref > 0x1000000 || ref < 0) MaxProf = 0;
		}

		const bool second = i > 7;
		const int cid = second && SecondButton1 != -1 ? (i - 8) * 2 + SecondButton1 : i * 2 + OffsetButton1;
		ShowStepButton(GetControl<Button>(win, cid), MaxProf != 0);
		ShowStepButton(GetControl<Button>(win, cid + 1), MaxProf != 0);
		if (MaxProf == 0 && IsBG2Window() && (i == 0 || (!SkipProfs.empty() && SkipProfs.back() == i - 1))) {
			SkipProfs.push_back(i);
		}

		int label = OffsetLabel + i;
		if (second && SecondLabel != -1) {
			label = SecondLabel + (OddIDs ? 2 : 1) * (i - 8);
		}
		SetText(GetControl(win, LABEL + label), ProfName);

		const int ActPoint = Var(std::format("Prof {}", Pos));
		for (int j = 0; j < 5; j++) { // 5 is maximum distributable
			const int star = second && SecondStar != -1 ? (i - 8) * 5 + j + SecondStar : i * 5 + j + OffsetStar;
			Button* Star = GetControl<Button>(win, star);
			SetSprites(Star, "GUIPFC", 0, 0, 0, 0, 0);
			SetFlags(Star, IE_GUI_BUTTON_NO_IMAGE, ActPoint > j ? BitOp::NAND : BitOp::OR);
		}
	}
	return SkipProfs.empty() ? TopIndex : TopIndex + SkipProfs.back() + 1;
}

static void Change(int Pos, int points)
{
	SetVar(std::format("Prof {}", Pos), Var(std::format("Prof {}", Pos)) + points);
	PointsLeft -= points;
	SetVar("ProfsPointsLeft", PointsLeft);
	Redraw(Var("ProfsTopIndex"));
	ProfsCallback();
}

static int Position(const Control* btn)
{
	return int(btn->GetValue()) + Var("ProfsTopIndex");
}

// Decrease the current proficiency by one.
static void RightPress(Control* btn)
{
	const int Pos = Position(btn);
	Describe(Pos);
	const int ActPoint = Var(std::format("Prof {}", Pos));
	if (ActPoint <= 0 || ActPoint <= Var(std::format("ProfBase {}", Pos))) return;
	Change(Pos, -1);
}

// Increases the current proficiency by one.
static void LeftPress(Control* btn)
{
	const int Pos = Position(btn);
	Describe(Pos);
	if (PointsLeft == 0) return;
	long MaxProf;
	if (GameCheck::IsIWD1() || GameCheck::IsBG1()) {
		MaxProf = Cell::Int(Cell::Load("profsmax"), ClassNameSave, ProfsType == LUPROFS_TYPE_CHARGEN ? "FIRST_LEVEL" : "OTHER_LEVELS");
	} else {
		MaxProf = Cell::Int(ProfsTable, Pos + TableOffset, ProfsColumn);
	}
	if (Var(std::format("Prof {}", Pos)) >= std::min(MaxProf, 5L)) return;
	Change(Pos, 1);
}

// the window's control ids for this game and occasion; its scrollbar's, or -1
static std::optional<int> SetupOffsets(int type)
{
	SecondButton1 = SecondStar = SecondLabel = -1;
	OddIDs = false;
	auto set = [](int sum, int button1, int star, int label, int press, int count, int text) {
		OffsetSum = sum;
		OffsetButton1 = button1;
		OffsetStar = star;
		OffsetLabel = label;
		OffsetPress = press;
		NumButtons = count;
		TextAreaID = ScriptingId(text);
	};
	if (type == LUPROFS_TYPE_CHARGEN && (GameCheck::IsBG1OrEE() || GameCheck::IsBG2OrEE())) {
		set(9, 11, 27, 1, 69, 8, 68);
		return 78;
	}
	if (type == LUPROFS_TYPE_LEVELUP && IsBG2Window()) {
		set(36, 1, 48, 24, 112, 7, 110);
		return 108;
	}
	if (type == LUPROFS_TYPE_LEVELUP && GameCheck::IsBG1()) {
		set(36, 1, 48, 24, 17, 8, 42);
		return 108;
	}
	if (type == LUPROFS_TYPE_LEVELUP && GameCheck::IsIWD1()) {
		set(36, 1, 48, 24, -1, 15, 42); // 8+7, the 7 are done with the following vars
		SecondButton1 = 150;
		SecondStar = 115;
		SecondLabel = 108;
		return 108;
	}
	if (type == LUPROFS_TYPE_DUALCLASS) {
		if (GameCheck::IsIWD1()) {
			set(40, 50, 0, 41, -1, 15, 74);
			SecondButton1 = 78;
			SecondStar = 92;
			SecondLabel = 126;
			OddIDs = true;
			return -1;
		}
		if (GameCheck::IsBG1()) {
			set(40, 50, 0, 41, -1, 8, 74); // FIXME
			return -1;
		}
		set(40, 50, 0, 41, 66, 8, 74);
		return 78;
	}
	return std::nullopt; // unknown
}

// how many points the new levels bring
static int CountPoints(int pc, const std::string& ClassName, const std::vector<int>& level1, const std::vector<int>& level2, const std::array<int, 4>& IsMulti)
{
	// profs.2da has entries for everyone, so no need to muck around
	AutoTable Rates = Cell::Load("profs");
	const int ProfsRate = std::max(1, int(Cell::Int(Rates, ClassName, "RATE")));
	// character is being generated (either chargen or dual)
	const bool fresh = Sum(level1) == 0;
	int points = fresh ? int(Cell::Int(Rates, ClassName, "FIRST_LEVEL")) : 0;

	size_t ProfIndex = 0;
	if (IsMulti[0] > 1) {
		if (fresh) {
			// don't give too many points; exact formula unknown, but this works with f/m and f/m/t
			return points + Sum(level2) / IsMulti[0] / ProfsRate;
		}
		// just look at the fastest prof-gaining class in the bunch and consider their level
		// eg. a m/t should get a point at 3/4 and 7/8 (rate of 4)
		long BestRate = 100;
		for (size_t i = 1; i < 4 && IsMulti[i]; i++) {
			const long Rate = Cell::Int(Rates, GUICommon::GetClassRowNameByClass(IsMulti[i]), "RATE");
			if (Rate < BestRate) {
				BestRate = Rate;
				ProfIndex = i - 1;
			}
		}
	} else if (GUICommon::IsDualSwap(pc)) {
		ProfIndex = 1;
	}
	// we need these 2 number to floor before subtracting
	return points + level2[ProfIndex] / ProfsRate - level1[ProfIndex] / ProfsRate;
}

void SetupProfsWindow(int pc, int type, Window* window, std::function<void()> callback, const std::vector<int>& level1, const std::vector<int>& level2, int classid, bool scroll, int profTableOffset)
{
	// make sure we're within ranges
	SetVar("ProfsPointsLeft", 0);
	if (!window || !callback || level1.size() != level2.size()) return;

	// save the values we'll point to
	ProfsWindow = window;
	ProfsCallback = std::move(callback);
	TableOffset = profTableOffset;
	ProfsType = type;
	const std::optional<int> scrollID = SetupOffsets(type);
	if (!scrollID) return;
	if (type == LUPROFS_TYPE_CHARGEN && !GameCheck::IsBG1()) {
		CharGenCommon::PositionCharGenWin(window);
	}
	ScrollBar* ProfsScrollBar = scroll && *scrollID != -1 ? GetControl<ScrollBar>(window, *scrollID) : nullptr;

	// nullify internal variables
	SetVar("ProfsTopIndex", 0);
	ClassWeaponsTable = GameCheck::IsIWD1() || GameCheck::IsBG1() ? Cell::Load("clasweap") : AutoTable();

	// get the class name
	const auto IsDual = GUICommon::IsDualClassedDetailed(pc);
	const auto IsMulti = GUICommon::IsMultiClassed(pc, true);
	std::string ClassName = ActiveClassName(pc, classid, IsDual);
	PointsLeft = CountPoints(pc, ClassName, level1, level2, IsMulti);

	// setup prof vars for passing between functions
	ProfsTable = Cell::Load("weapprof");

	// weapprof has no sorcerer entry
	if (ClassName == "SORCERER") ClassName = "MAGE";
	ClassNameSave = ClassName;

	// if we have the classweapons table, use it
	if (ClassWeaponsTable) {
		ProfsColumn = int(ClassWeaponsTable->GetRowIndex(ClassName));
	} else {
		const int Kit = GUICommon::GetKitIndex(pc);
		if (Kit && type != LUPROFS_TYPE_DUALCLASS && IsMulti[0] < 2 && (IsDual.status == 0 || IsDual.status == 3)) {
			// if we do kit with dualclass, we'll get the old kit (usually)
			// also don't want to worry about kitted multis
			ProfsColumn = int(Cell::Int(CommonTables::KitList, Kit, 5));
		} else {
			ProfsColumn = int(ProfsTable->GetColumnIndex(ClassName));
		}
	}

	// setup some basic counts
	const int RowCount = int(ProfsTable->GetRowCount()) - TableOffset;
	int ProfCount = RowCount - NumButtons; // decrease it with the number of controls
	int Assignable = 0;
	const int TwoWeapIndex = int(ProfsTable->GetRowIndex("2WEAPON"));
	for (int i = 0; i < RowCount; i++) {
		const int row = i + TableOffset;
		const long ProfName = Cell::Int(ProfsTable, row, 1);
		// decrease it with the number of invalid proficiencies
		if (ProfName > 0x1000000 || ProfName <= 0) ProfCount--;

		// we only need the low 3 bits for proficiencies on levelup; otherwise
		// we just set them all to 0
		int currentprof = 0;
		if (type == LUPROFS_TYPE_LEVELUP) {
			const int stat = int(Cell::Int(ProfsTable, row, 0)) + (GameCheck::IsBG1() ? IE_PROFICIENCYBASTARDSWORD : 0);
			currentprof = GemRB::GetPlayerStat(pc, unsigned(stat)) & 0x07;
		} else if (row == TwoWeapIndex && ("_" + ClassName + "_").find("_RANGER_") != std::string::npos) {
			// rangers always get 2 points in 2 weapons style
			currentprof = 2;
		}
		SetVar(std::format("Prof {}", i), currentprof);
		SetVar(std::format("ProfBase {}", i), currentprof);

		// see if we can assign to this prof
		long maxprof;
		if (ClassWeaponsTable) {
			// this table has profs as rows, so ignore the weird use of the column var
			// it also has different ordering than ProfsTable
			maxprof = Cell::Int(ClassWeaponsTable, ProfsColumn, ProfsTable->GetRowName(i));
		} else {
			maxprof = Cell::Int(ProfsTable, row, ProfsColumn);
		}
		if (maxprof > currentprof) Assignable += int(maxprof) - currentprof;
	}

	// correct the profs left if we can't assign that much
	PointsLeft = std::min(PointsLeft, Assignable);
	SetVar("ProfsPointsLeft", PointsLeft);
	if (type != LUPROFS_TYPE_LEVELUP) {
		// the text counts the proficiencies; GemRB leaves its <number> blank
		GemRB::SetToken("number", ToText(PointsLeft));
		SetText(GetControl(window, TextAreaID), ieStrRef(9588));
	}

	// setup the +/- and info controls
	for (int i = 0; i < NumButtons; i++) {
		if (OffsetPress != -1) {
			Button* button = GetControl<Button>(window, i + OffsetPress);
			SetVarAssoc(button, "Prof", Control::value_t(i));
			OnPress(button, [](Control* btn) { Describe(Position(btn)); });
		}

		const int cid = SecondButton1 != -1 && i > 7 ? (i - 8) * 2 + SecondButton1 : i * 2 + OffsetButton1;
		for (int side : { 0, 1 }) {
			Button* button = GetControl<Button>(window, cid + side);
			SetVarAssoc(button, "Prof", Control::value_t(i));
			OnPress(button, side ? RightPress : LeftPress);
			button->SetActionInterval(200);
		}
	}

	const int value = Redraw(0);
	if (ProfsScrollBar) {
		// proficiencies scrollbar
		OnChange(ProfsScrollBar, [](Control* sb) { Redraw(int(sb->GetValue())); });
		CommonWindow::AddScrollbarProxy(window, ProfsScrollBar, GetControl(window, OffsetPress));
		SetScrollVarAssoc(ProfsScrollBar, "ProfsTopIndex", value, 0, ProfCount);
	}
}

// Updates the actor with the new proficiencies.
void ProfsSave(int pc, int type)
{
	const int ProfCount = int(ProfsTable->GetRowCount()) - TableOffset;
	for (int i = 0; i < ProfCount; i++) { // skip bg1 weapprof.2da proficiencies
		unsigned int ProfID = unsigned(Cell::Int(ProfsTable, i + TableOffset, 0));
		if (GameCheck::IsBG1()) ProfID += IE_PROFICIENCYBASTARDSWORD;
		int SaveProf = Var(std::format("Prof {}", i));

		if (type == LUPROFS_TYPE_CHARGEN && IsBG2Window()) {
			GemRB::DispelEffect(pc, "Proficiency", int(ProfID));
		} else if (type != LUPROFS_TYPE_DUALCLASS) {
			SaveProf |= GemRB::GetPlayerStat(pc, ProfID) & 0x38;
		} else { // gotta move the old prof to the back for dual class
			SaveProf |= (GemRB::GetPlayerStat(pc, ProfID) & 0x07) << 3;
		}

		GemRB::SetPlayerStat(pc, ProfID, SaveProf);
		if (IsBG2Window() && type != LUPROFS_TYPE_DUALCLASS && SaveProf) {
			GemRB::ApplyEffect(pc, "Proficiency", SaveProf, int(ProfID));
		}
	}
}

// Resets all of the internal variables to 0.
void ProfsNullify()
{
	if (!ProfsTable) ProfsTable = Cell::Load("weapprof");
	for (int i = 0; i < int(ProfsTable->GetRowCount()) - TableOffset + 1; i++) { // skip bg1 profs
		SetVar(std::format("Prof {}", i), 0);
		SetVar(std::format("ProfBase {}", i), 0);
	}
}

}

// ---- LUSkillsSelection.py ----
namespace LUSkillsSelection {

constexpr int LUSKILLS_MAX = 250;

static WindowRef SkillsWindow;
static std::function<void()> SkillsCallback;
static int OffsetPress = 0, OffsetName = 0, OffsetPoints = 0, OffsetSum = 0;
static int NumButtons = 0;
static int LabelIncrement = 1;
static ScriptingId TextAreaID = 0;
static std::vector<int> Indices;
static int PointsLeft = 0;
static std::string KitName;
static bool Assignable = false;

static const AutoTable& SkillsTable()
{
	static AutoTable table = Cell::Load("skills", true);
	return table;
}

static std::string SkillVar(int i)
{
	return std::format("Skill {}", i);
}

static unsigned int SkillID(int i)
{
	return unsigned(Cell::Int(SkillsTable(), i, std::string("ID")));
}

static Button* StepButton(const char* which, int i)
{
	return GetControlAlias<Button>(SkillsWindow.Get(), which + std::to_string(i));
}

static void Redraw()
{
	Window* win = SkillsWindow.Get();
	// update how many skill points are left
	SetText(GetControl(win, LABEL + OffsetSum), ToText(PointsLeft));

	for (int i = 0; i < NumButtons; i++) {
		Control* name = GetControl(win, LABEL + OffsetName + i * LabelIncrement);
		Control* points = GetControl(win, LABEL + OffsetPoints + i * LabelIncrement);
		const size_t index = size_t(Var("SkillsTopIndex") + i);
		if (index >= Indices.size()) {
			SetText(name, String());
			SetText(points, String());
			ShowStepButton(StepButton("PLUSBTN", i), false);
			ShowStepButton(StepButton("MINUSBTN", i), false);
			continue;
		}

		// show the current skills name
		const int Pos = Indices[index];
		const std::string SkillRowName = SkillsTable()->GetRowName(Pos);
		SetText(name, Cell::Str(SkillsTable(), SkillRowName, "CAP_REF"));

		// enable/disable the button if we can(not) get the skills
		const bool Ok = Cell::True(SkillsTable(), SkillRowName, KitName) && Assignable;
		ShowStepButton(StepButton("PLUSBTN", i), Ok);
		ShowStepButton(StepButton("MINUSBTN", i), Ok);

		// show how many points are allocated to this skill
		SetText(points, ToText(Var(SkillVar(Pos))));
	}
}

static int Position(const Control* btn)
{
	return int(btn->GetValue()) + Var("SkillsTopIndex");
}

static void Describe(int Pos)
{
	const long Description = Cell::Int(SkillsTable(), Pos, std::string("DESC_REF"));
	if (Description != -1) {
		SetText(GetControl(SkillsWindow.Get(), TextAreaID), ieStrRef(Description));
	}
}

static void Change(int Pos, int points)
{
	SetVar(SkillVar(Pos), Var(SkillVar(Pos)) + points);
	PointsLeft -= points;
	SetVar("SkillPointsLeft", PointsLeft);
	Redraw();
	SkillsCallback();
}

static void DecreasePress(Control* btn)
{
	const int Pos = Position(btn);
	Describe(Pos);
	const int ActPoint = Var(SkillVar(Pos));
	if (ActPoint <= 0 || ActPoint <= Var(std::format("SkillBase {}", Pos))) return;
	Change(Pos, -1);
}

static void IncreasePress(Control* btn)
{
	const int Pos = Position(btn);
	Describe(Pos);
	if (PointsLeft == 0 || Var(SkillVar(Pos)) >= LUSKILLS_MAX) return;
	Change(Pos, 1);
}

static void GetAvailableSkillPoints(int pc, int classid, const std::vector<int>& level1, const std::vector<int>& level2, int type)
{
	// get our class id and name
	const auto IsDual = GUICommon::IsDualClassedDetailed(pc);
	const auto IsMulti = GUICommon::IsMultiClassed(pc, true);
	const std::string ClassName = ActiveClassName(pc, classid, IsDual);

	// get the number of classes
	const int NumClasses = IsMulti[0] > 1 ? IsMulti[0] : 1;
	if (NumClasses > int(level2.size())) return;

	// figure out the kitname if we need it
	// protect against kitted multiclasses
	const int Kit = GUICommon::GetKitIndex(pc);
	if (!Kit || type == LUSKILLS_TYPE_DUALCLASS || IsDual.status == 1 || IsDual.status == 2 || IsMulti[0] > 1) {
		KitName = ClassName;
	} else {
		KitName = GUICommon::GetKitRowName(pc, true, Kit);
	}

	// if a kit isn't listed (to reduce duplication or a mod doesn't care), look up the class value
	// unfortunately the default value is the same as the disabling one
	AutoTable SkillMapTable = Cell::Load("thiefscl", true);
	if (Kit && SkillMapTable->GetColumnIndex(KitName) == Table2DA::npos) {
		KitName = ClassName;
	}

	auto className = [&](int i) { return NumClasses > 1 ? GUICommon::GetClassRowNameByClass(IsMulti[i + 1]) : ClassName; };
	// figure out the correct skills table
	int SkillIndex = -1;
	for (int i = 0; i < NumClasses && SkillIndex < 0; i++) {
		if (Cell::Str(CommonTables::ClassSkills, className(i), "THIEFSKILL") != "*") SkillIndex = i;
	}

	Indices.clear();
	const int SkillCount = int(SkillsTable()->GetRowCount());
	if (SkillIndex >= 0) { // see if we got a thief (or monk)
		// KitName should be fine as all multis are in classes.2da
		// also allows for thief kits
		Assignable = true;
		for (int i = 0; i < SkillCount; i++) {
			if (Cell::Int(SkillMapTable, SkillsTable()->GetRowName(i), KitName) != 0) Indices.push_back(i);
		}

		int LevelDiff = level2[SkillIndex] - level1[SkillIndex];
		AutoTable SkillPtsTable = Cell::Load("thiefskl");
		if (level1[SkillIndex] == 0) {
			PointsLeft = int(Cell::Int(SkillPtsTable, KitName, "START_POINTS"));
			LevelDiff--;
		}
		PointsLeft += LevelDiff * int(Cell::Int(SkillPtsTable, KitName, "LEVEL_POINTS"));

		int TotalAssignable = 0;
		if (PointsLeft < 0) {
			// really don't have an entry
			PointsLeft = 0;
		} else {
			// get the skill values
			for (int i = 0; i < SkillCount; i++) {
				const int SkillValue = GemRB::GetPlayerStat(pc, SkillID(i));
				const int BaseSkillValue = GemRB::GetPlayerStat(pc, SkillID(i), true);
				SetVar(SkillVar(i), SkillValue);
				SetVar(std::format("SkillBase {}", i), BaseSkillValue);
				// display the modified stat to avoid confusion (account for dex, race and effect boni)
				SetVar(std::format("SkillDisplayMod {}", i), SkillValue - BaseSkillValue);
				TotalAssignable += LUSKILLS_MAX - SkillValue;
			}
		}

		// protect against having more skills than we can assign
		PointsLeft = std::min(PointsLeft, TotalAssignable);
		SetVar("SkillPointsLeft", PointsLeft);
		return;
	}

	// get ranger and bard skills
	for (int i = 0; i < NumClasses; i++) {
		for (const char* column : { "RANGERSKILL", "BARDSKILL" }) {
			const std::string tableName = Cell::Str(CommonTables::ClassSkills, className(i), column);
			if (tableName == "*") continue;
			AutoTable Special = Cell::Load(tableName);
			for (Table2DA::index_t skill = 0; skill < Special->GetColumnCount(); skill++) {
				const std::string skillname = Special->GetColumnName(skill);
				const int skillindex = int(SkillsTable()->GetRowIndex(skillname));
				SetVar(SkillVar(skillindex), int(Cell::Int(Special, std::to_string(level2[i]), skillname)));
				Indices.push_back(skillindex);
			}
			break;
		}
	}
}

// the window's control ids for this game and occasion: the first + button and the scrollbar
static std::optional<std::pair<int, int>> SetupOffsets(int type)
{
	const bool ee = GameCheck::IsAnyEE();
	LabelIncrement = 1;
	auto set = [](int press, int sum, int name, int points, int count, int text) {
		OffsetPress = press;
		OffsetSum = sum;
		OffsetName = name;
		OffsetPoints = points;
		NumButtons = count;
		TextAreaID = ScriptingId(text);
	};
	if (type == LUSKILLS_TYPE_LEVELUP && IsBG2Window()) {
		set(120, 37, 32, 43, 4, 110);
		return std::pair(17, 109);
	}
	if (type == LUSKILLS_TYPE_LEVELUP && GameCheck::IsPST()) {
		set(-1, 6, 7, 8, 4, 45);
		LabelIncrement = 2;
		// There is actually no hint text to describe the skills, so this is a dummy
		CreateTextArea(SkillsWindow.Get(), 45, Region(1, 1, 1, 1), "FONTDLG");
		return std::pair(16, -1);
	}
	if (type == LUSKILLS_TYPE_LEVELUP) {
		set(-1, 37, 32, 43, 4, 42);
		return std::pair(17, 109);
	}
	if (type == LUSKILLS_TYPE_DUALCLASS) {
		set(5, 8, 0, 9, 4, 22);
		return std::pair(14, 26);
	}
	if (type == LUSKILLS_TYPE_CHARGEN) {
		set(21, ee ? 7 : 5, ee ? 8 : 6, 1, ee ? 6 : 4, 19);
		return std::pair(11, 26);
	}
	return std::nullopt;
}

static void AliasStepButtons(Window* win, int type, int button1)
{
	std::vector<int> plus;
	for (int i = 0; i < 4; i++) plus.push_back(i * 2 + button1);
	std::vector<int> minus;
	for (int id : plus) minus.push_back(id + 1);
	if (GameCheck::IsAnyEE() && type == LUSKILLS_TYPE_DUALCLASS) {
		// yet another "what were they thinking?!"
		plus = { 9, 16, 18, 20 };
		minus = { 10, 17, 19, 21 };
	} else if (GameCheck::IsAnyEE() && type == LUSKILLS_TYPE_CHARGEN) {
		plus = { 11, 13, 15, 17, 27, 29 };
		minus = { 12, 14, 16, 18, 28, 30 };
	}
	std::map<std::string, ScriptingId> aliases;
	for (size_t i = 0; i < plus.size(); i++) {
		aliases["PLUSBTN" + std::to_string(i)] = ScriptingId(plus[i]);
		aliases["MINUSBTN" + std::to_string(i)] = ScriptingId(minus[i]);
	}
	AliasControls(win, aliases);
}

void SetupSkillsWindow(int pc, int type, Window* window, std::function<void()> callback, std::vector<int> level1, std::vector<int> level2, int classid, bool scroll)
{
	// reset some basic values
	SkillsWindow = window;
	SkillsCallback = std::move(callback);
	Assignable = false;
	PointsLeft = 0;
	SetVar("SkillPointsLeft", 0);
	SkillsNullify();

	// make sure we're within ranges
	if (!window || !SkillsCallback || level1.size() != level2.size()) return;
	const auto offsets = SetupOffsets(type);
	if (!offsets) return;

	ScrollBar* sb = (scroll || (type == LUSKILLS_TYPE_LEVELUP && IsBG2Window())) && offsets->second != -1 ? GetControl<ScrollBar>(window, offsets->second) : nullptr;
	if (type != LUSKILLS_TYPE_LEVELUP && scroll) window->SetEventProxy(sb);
	AliasStepButtons(window, type, offsets->first);

	if (sb) SetScrollVarAssoc(sb, "SkillsTopIndex", 0);

	if (GUICommon::IsNamelessOne(pc)) {
		// sigh
		level1 = { level1[2] };
		level2 = { level2[2] };
	}

	GetAvailableSkillPoints(pc, classid, level1, level2, type);
	if (type != LUSKILLS_TYPE_LEVELUP) {
		// the text counts the points; GemRB leaves its <number> blank
		GemRB::SetToken("number", ToText(PointsLeft));
		SetText(GetControl(window, TextAreaID), ieStrRef(17248));
	}

	// we didn't find anything, so don't continue (will show as a return of 0)
	// or don't display if we aren't leveling and have a bard/ranger
	if (Indices.empty() || (!PointsLeft && type != LUSKILLS_TYPE_LEVELUP)) {
		SetText(GetControl(window, LABEL + OffsetSum), String());
		return;
	}

	// skills scrollbar
	if (sb && int(Indices.size()) > NumButtons) {
		OnChange(sb, [](Control*) { Redraw(); });
		// decrease it with the number of controls on screen (list size)
		SetScrollVarAssoc(sb, "SkillsTopIndex", 0, 0, int(SkillsTable()->GetRowCount()) - NumButtons);
		CommonWindow::AddScrollbarProxy(window, sb, GetControl(window, OffsetPress));
	} else {
		SetVar("SkillsTopIndex", 0);
	}

	// The order of pst's buttons is the opposite of the other games
	const bool swapped = type == LUSKILLS_TYPE_LEVELUP && GameCheck::IsPST();
	// setup all the visible buttons
	for (int i = 0; i < std::min(int(Indices.size()), NumButtons); i++) {
		if (OffsetPress != -1) {
			Button* button = GetControl<Button>(window, i + OffsetPress);
			SetVarAssoc(button, "Skill", Control::value_t(Indices[i]));
			OnPress(button, [](Control* btn) { Describe(Position(btn)); });
		}
		for (bool plus : { true, false }) {
			Button* button = StepButton(plus ? "PLUSBTN" : "MINUSBTN", i);
			SetVarAssoc(button, "Skill", Control::value_t(Indices[i]));
			OnPress(button, plus != swapped ? IncreasePress : DecreasePress);
			button->SetActionInterval(20);
		}
	}

	Redraw();
}

void SkillsSave(int pc)
{
	for (int i = 0; i < int(SkillsTable()->GetRowCount()); i++) {
		const int SkillValue = Var(SkillVar(i)) - Var(std::format("SkillDisplayMod {}", i));
		if (SkillValue > 0) {
			GemRB::SetPlayerStat(pc, SkillID(i), SkillValue);
		}
	}
}

void SkillsNullify(int pc)
{
	for (int i = 0; i < int(SkillsTable()->GetRowCount()); i++) {
		SetVar(SkillVar(i), 0);
		SetVar(std::format("SkillBase {}", i), 0);
		if (pc) GemRB::SetPlayerStat(pc, SkillID(i), 0);
	}
}

}

// ---- LUSpellSelection.py ----
namespace LUSpellSelection {

static int pc = 0;
static bool chargen = false;
static int KitMask = 0;
static WindowRef SpellsWindow;
static ScriptingId DoneID = 0, TextAreaID = 0, PointsLabelID = 0;
static std::array<int, 9> PointsLeft {}; // spell selections left per level
static std::array<std::vector<Spellbook::LearnableSpell>, 9> Spells; // spells learnable per level
static std::vector<int> SpellBook; // the spells picked of this level
static constexpr int ButtonCount = 24; // number of spell slots in the window
static std::vector<int> MemoBook; // the indexes of the spells to memorize, plus 1
static bool Memorization = false; // marker for the memorisation part
static int SpellLevel = 0; // current level of spells
static int SpellStart = 0; // starting id of the spell list
static bool EnhanceGUI = false; // scrollbars and extra spell slot for sorcs on LU
static std::array<int, 9> BonusPoints {}; // bonus learning/memo points
static bool MemoOnlyMode = false; // skip learning step: used for priest types that get all spells
static ScriptingId PickButtonID = 0; // button to select random spells
static int SpellBookType = IE_SPELL_TYPE_WIZARD;
static ScriptingId ScrollBarID = 1000;

static Button* DoneButton()
{
	return GetControl<Button>(SpellsWindow.Get(), DoneID);
}

static Control* Description()
{
	return GetControl(SpellsWindow.Get(), TextAreaID);
}

// Determines which factor to use in scrolling of spells
//
// It depends on if it is character generation where you have
// 4 rows of 6 spells (24), or it is sorcs level up window where there
// is 4 rows of 5 spells and 5th row of 4 spell, but you may also use 25th slot there
// and it is 5 rows of 5 with 25 spells seen at once.
static int RowIndex()
{
	const int TopIndex = Var("SpellTopIndex");
	if (chargen) return TopIndex * 6;
	if (EnhanceGUI || GameCheck::IsAnyEE()) return TopIndex * 5;
	return TopIndex;
}

// Determines if extra spell slots are available.
static int ExtraSpellButtons()
{
	return (EnhanceGUI || GameCheck::IsAnyEE()) && !chargen ? 1 : 0;
}

// Determines if specialist requirements have been met: true if the mage is not a
// specialist, knows a spell from their school, or the level has none.
static bool HasSpecialistSpell()
{
	if (KitMask == 0x4000) return true;

	bool any = false;
	for (size_t i = 0; i < Spells[SpellLevel].size(); i++) {
		if (Spells[SpellLevel][i].type != 2) continue;
		any = true;
		if (SpellBook[i]) return true;
	}
	return !any;
}

// Shows enabled, disabled, or highlighted button.
static void MarkButton(int i, bool select)
{
	int state;
	if (select) {
		state = IE_GUI_BUTTON_SELECTED;
	} else if (Spells[SpellLevel][i].type == 1) {
		state = IE_GUI_BUTTON_ENABLED;
	} else if (Spells[SpellLevel][i].type == 2) { // specialist spell
		state = IE_GUI_BUTTON_FAKEDISABLED;
	} else { // can't learn
		state = IE_GUI_BUTTON_LOCKED;
	}
	// we have to use the index on the actual grid
	SetState(GetControl<Button>(SpellsWindow.Get(), i + SpellStart - RowIndex()), state);
}

// Highlights all selected spells.
static void ShowSelectedSpells()
{
	const int k = RowIndex();
	for (int j = 0; j < ButtonCount + ExtraSpellButtons(); j++) {
		const int i = j + k;
		if (i >= int(Spells[SpellLevel].size()) || (!Memorization && i >= int(SpellBook.size()))) break;
		MarkButton(i, (Memorization ? MemoBook.at(i) : SpellBook[i]) != 0);
	}

	// show how many spell picks are left
	SetText(GetControl(SpellsWindow.Get(), PointsLabelID), ToText(PointsLeft[SpellLevel]));
}

static int DescribeSpell(const Control* btn)
{
	const int i = int(btn->GetValue()) + RowIndex();
	const auto Spell = GemRB::GetSpell(Spells[SpellLevel].at(i).ref, true);
	SetText(Description(), Spell->SpellDesc);
	return i;
}

// Toggles the memorisation of the given spell.
static void MemorizePress(Control* btn)
{
	const int i = DescribeSpell(btn);
	if (MemoBook.at(i)) { // already picked -- unselecting
		PointsLeft[SpellLevel]++;
		MemoBook[i] = 0;
		SetDisabled(DoneButton(), true);
	} else { // selecting
		// we don't have any picks left
		if (PointsLeft[SpellLevel] == 0) {
			MarkButton(i, false);
			return;
		}

		// select the spell and change the done state if need be
		PointsLeft[SpellLevel]--;
		MemoBook[i] = Spellbook::HasSpell(pc, SpellBookType, SpellLevel, Spells[SpellLevel][i].ref) + 1; // so all values are above 0
		if (PointsLeft[SpellLevel] == 0) SetDisabled(DoneButton(), false);
	}
	ShowSelectedSpells();
}

// Toggles the selection of the given spell.
static void SpellsSelectPress(Control* btn)
{
	const int i = DescribeSpell(btn);

	// make sure we can learn the spell
	if (Spells[SpellLevel][i].type) {
		if (SpellBook[i]) { // already picked -- unselecting
			PointsLeft[SpellLevel]++;
			SpellBook[i] = 0;
			SetDisabled(DoneButton(), true);
		} else { // selecting
			// we don't have any picks left
			if (PointsLeft[SpellLevel] == 0) {
				MarkButton(i, false);
				return;
			}

			// if we have a specialist, we must make sure they pick at least
			// one spell of their school per level
			if (PointsLeft[SpellLevel] == 1 && !HasSpecialistSpell() && Spells[SpellLevel][i].type != 2) {
				SetText(Description(), ieStrRef(33381));
				MarkButton(i, false);
				return;
			}

			// select the spell and change the done state if need be
			PointsLeft[SpellLevel]--;
			SpellBook[i] = 1;
			if (PointsLeft[SpellLevel] == 0) SetDisabled(DoneButton(), false);
		}
	}
	ShowSelectedSpells();
}

// a grid button without a spell, or one with its icon
static bool FillButton(Button* button, int i)
{
	if (i >= int(Spells[SpellLevel].size())) {
		SetState(button, IE_GUI_BUTTON_DISABLED);
		SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::SET);
		return false;
	}
	SetState(button, IE_GUI_BUTTON_ENABLED);
	SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::NAND);

	const ResRef& ref = Spells[SpellLevel][i].ref;
	SetTooltip(button, GemRB::GetSpell(ref, true)->SpellName);
	if (GameCheck::IsBG2OrEE()) {
		SetSprites(button, "GUIBTBUT", 0, 0, 1, 2, 3);
	} else {
		SetSprites(button, "GUIBTBUT", 0, 0, 1, 24, 25);
	}
	SetSpellIcon(button, ref, 1);
	SetFlags(button, IE_GUI_BUTTON_PICTURE, BitOp::OR);
	return true;
}

// Shows the viewable 24 spells to memorize.
static void ShowKnownSpells()
{
	Window* win = SpellsWindow.Get();
	// reset the title
	SetText(GetControl(win, LABEL), ieStrRef(MemoOnlyMode ? 17224 : 17189));

	for (int i = 0; i < ButtonCount; i++) {
		// the spells just learned, or a priest's
		const int index = i + RowIndex();
		Button* button = GetControl<Button>(win, i + SpellStart);
		if ((!MemoOnlyMode && (index >= int(SpellBook.size()) || !SpellBook[index])) || index >= int(Spells[SpellLevel].size())) {
			SetState(button, IE_GUI_BUTTON_DISABLED);
			SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::SET);
			OnPress(button, nullptr);
			continue;
		}
		FillButton(button, index);
		button->SetValue(Control::value_t(i));
		OnPress(button, MemorizePress);
		SetBorder(button, 0, Color());
	}

	// show which spells are selected
	ShowSelectedSpells();

	GemRB::SetToken("number", ToText(PointsLeft[SpellLevel]));
	SetText(Description(), ieStrRef(17253));

	if (PickButtonID) {
		SetState(GetControl<Button>(win, PickButtonID), Memorization ? IE_GUI_BUTTON_DISABLED : IE_GUI_BUTTON_ENABLED);
	}
}

// Shows the viewable 24 spells.
static void ShowSpells(Control* = nullptr)
{
	Window* win = SpellsWindow.Get();
	const int j = RowIndex();

	for (int i = 0; i < ButtonCount + ExtraSpellButtons(); i++) {
		Button* button = GetControl<Button>(win, i + SpellStart);
		if (!FillButton(button, i + j)) continue;
		SetVarAssoc(button, "ButtonPressed", Control::value_t(i));
		OnPress(button, SpellsSelectPress);

		const int type = Spells[SpellLevel][i + j].type;
		if (type == 0) { // don't allow the selection of an un-learnable spell
			SetState(button, IE_GUI_BUTTON_LOCKED);
			// shade red
			SetBorder(button, 0, Color(200, 0, 0, 100), true, true);
		} else if (type == 1) { // learnable
			SetState(button, IE_GUI_BUTTON_ENABLED);
			// unset any borders on this button or an un-learnable from last level
			// will still shade red even though it is clickable
			SetBorder(button, 0, Color());
		} else { // specialist (for iwd2 which has no green frames)
			// use the green border state for matching specialist spells
			SetBorder(button, 0, Color(0, 200, 0, 100), true, false);
			SetState(button, IE_GUI_BUTTON_FAKEDISABLED);
		}
	}

	// show which spells are selected
	ShowSelectedSpells();

	GemRB::SetToken("number", ToText(PointsLeft[SpellLevel]));
	SetText(Description(), ieStrRef(17250));
	if (Control* LevelLabel = GetControl(win, LABEL)) {
		GemRB::SetToken("SPELLLEVEL", ToText(SpellLevel + 1));
		SetText(LevelLabel, ieStrRef(10345));
	}
}

static void UpdateScrollBar()
{
	ScrollBar* sb = GetControl<ScrollBar>(SpellsWindow.Get(), ScrollBarID);
	if (!sb) return;

	// only scroll if we have more spells than buttons
	// that's 25 if the extra 25th spell slot is available in sorcerer level up
	const int SpellCount = int(Spells[SpellLevel].size());
	if (SpellCount > ButtonCount + ExtraSpellButtons()) {
		SetVisible(sb, true);
		OnChange(sb, ShowSpells);

		const int extraCount = SpellCount - ButtonCount;
		// there are five rows of 5 spells in level up of sorcerers
		const int count = chargen ? (extraCount + 5) / 6 + 1 : (extraCount + 3) / 5 + 1;
		SetScrollVarAssoc(sb, "SpellTopIndex", count, 0, count);
	} else {
		SetScrollVarAssoc(sb, "SpellTopIndex", 0);
		SetVisible(sb, false);
		OnChange(sb, nullptr);
	}
}

static void CloseAndContinue()
{
	// close our window and update our records
	SpellsWindow.Close();
	SpellsWindow = nullptr;

	// move to the next script if this is chargen
	if (!chargen) return;
	if (IsBG2Window()) {
		core->SetNextScript("GUICG6");
	} else {
		RunPending("CharGenCommon", "next");
	}
}

// Move to the next assignable level.
//
// If there is not another assignable level, then save all the new spells and
// close the window.
static void SpellsDonePress(Control*)
{
	// oops, we were here before, just memorise the spells and exit
	if (Sum(MemoBook) > 0) {
		for (int i : MemoBook) {
			if (i) GemRB::MemorizeSpell(pc, SpellBookType, SpellLevel, i - 1, true);
		}
		SpellBook.clear();
		MemoBook.assign(ButtonCount, 0);
	}

	// save all the spells
	if (!Memorization) {
		for (size_t i = 0; i < Spells[SpellLevel].size(); i++) {
			if (SpellBook[i]) { // we need to learn this spell
				GemRB::LearnSpell(pc, Spells[SpellLevel][i].ref);
			}
		}

		// check to see if we need to update again
		for (int i = SpellLevel + 1; i < 9; i++) {
			if (PointsLeft[i] <= 0) continue;
			// reset the variables
			SetVar("SpellTopIndex", 0);
			SpellLevel = i;
			SpellBook.assign(Spells[i].size(), 0);
			UpdateScrollBar();

			// show the spells and set the done button to off
			ShowSpells();
			SetDisabled(DoneButton(), true);
			return;
		}

		// bg1 and iwd1 lets you memorize spells too
		if (chargen && Sum(MemoBook) == 0 && (GameCheck::IsBG1() || GameCheck::IsIWD1())) {
			SpellLevel = 0;
			// bump it for specialists
			PointsLeft[SpellLevel] = 1 + BonusPoints[SpellLevel];
			SetDisabled(DoneButton(), true);
			Memorization = true;
			ShowKnownSpells();
			return;
		}
	}

	CloseAndContinue();
}

// Removes all known spells and close the window.
//
// This is only callable within character generation.
static void SpellsCancelPress(Control*)
{
	// remove all learned spells
	Spellbook::RemoveKnownSpells(pc, SpellBookType, 1, 9, true);

	// unload the window and go back
	SpellsWindow.Close();
	if (GameCheck::IsBG2OrEE()) {
		core->SetNextScript("CharGen6"); // haterace
	} else {
		RunPending("CharGenCommon", "back");
	}
}

// Auto-picks spells for the current level based on splautop.2da.
//
// Only used in character generation.
static void SpellsPickPress(Control*)
{
	// priestly sorcerer like shaman
	AutoTable table = Cell::Load((Spellbook::HasSorcererBook(pc) & 3) == 3 ? "splautos" : "splautop");

	auto& spells = Spells[SpellLevel];
	for (int i = 0; i < int(table->GetRowCount()) && PointsLeft[SpellLevel] != 0; i++) {
		const ResRef CurrentSpell(Cell::Str(table, i, SpellLevel));
		for (size_t j = 0; j < spells.size(); j++) {
			// we can learn the spell, and it's not in our book
			if (spells[j].ref != CurrentSpell || !spells[j].type || SpellBook[j]) continue;
			// make sure we learn at least 1 specialist spell
			if (PointsLeft[SpellLevel] == 1 && !HasSpecialistSpell() && spells[j].type != 2) {
				SetText(Description(), ieStrRef(33381));
				break;
			}

			// save our spell and decrement the points left
			SpellBook[j] = 1;
			PointsLeft[SpellLevel]--;
			break;
		}
	}

	// show the spells and update the counts
	ShowSelectedSpells();

	// if we don't have any points left, we can enable the done button
	if (!PointsLeft[SpellLevel]) SetDisabled(DoneButton(), false);
}

static int GetBonusSlots(int level, const std::string& className)
{
	if (!chargen) return 0;

	// specialists get an extra spell per level
	int bonus = KitMask != 0x4000 ? 1 : 0;

	if (MemoOnlyMode && (className.find("CLERIC") != std::string::npos || className.find("DRUID") != std::string::npos)) {
		// true priests get a wisdom bonus
		const int stat = GemRB::GetPlayerStat(pc, IE_WIS);
		bonus += int(Cell::Int(Cell::Load("mxsplwis"), std::to_string(stat), std::to_string(level + 1)));
	}

	BonusPoints[level] = bonus;
	return bonus;
}

static bool NeedsOnlyMemoStep()
{
	if (!chargen) return false;

	const std::string ClassName = GUICommon::GetClassRowName(pc);
	const std::string ClericTable = Cell::Str(CommonTables::ClassSkills, ClassName, "CLERICSPELL");
	const std::string DruidTable = Cell::Str(CommonTables::ClassSkills, ClassName, "DRUIDSPELL");
	// cleric/mages complicate matters, since we need to return true only once
	if (!Spellbook::GetMemorizedSpells(pc, IE_SPELL_TYPE_PRIEST, SpellLevel).empty()) return false;
	if (GameCheck::IsBG1()) return ClericTable == "MXSPLPRS" || DruidTable == "MXSPLPRS";
	if (GameCheck::IsBGEE() || GameCheck::IsIWD1()) return ClericTable == "MXSPLPRS" || DruidTable == "MXSPLDRU";
	// soa and pst don't need it
	// tob could get it
	return false;
}

static void SetupWindow(bool recommend)
{
	Window* win;
	PickButtonID = 0;
	const bool bg2ee = GameCheck::IsBG2EE();
	if (chargen) {
		win = GemRB::LoadWindow(7, "GUICG");
		SpellsWindow = win;
		if (IsBG2Window()) CharGenCommon::PositionCharGenWin(win);

		DoneID = 0;
		TextAreaID = bg2ee ? 41 : 27;
		PointsLabelID = LABEL + 0x1b;
		if (EnhanceGUI) SetVisible(CreateScrollBar(win, ScrollBarID, Region(325, 42, 16, 252)), false);
		SpellStart = 2;

		// cancel button only applicable for chargen
		if (Button* cancel = GetControl<Button>(win, 29)) {
			SetState(cancel, IE_GUI_BUTTON_ENABLED);
			OnPress(cancel, SpellsCancelPress);
			SetText(cancel, ieStrRef(13727));
			MakeEscape(cancel);
		}

		if (recommend) {
			// recommended spell picks
			PickButtonID = bg2ee ? 43 : 30;
			Button* pick = GetControl<Button>(win, PickButtonID);
			SetState(pick, IE_GUI_BUTTON_ENABLED);
			OnPress(pick, SpellsPickPress);
			SetText(pick, ieStrRef(34210));
		}
	} else {
		win = GemRB::LoadWindow(8, "GUIREC");
		SpellsWindow = win;
		if (bg2ee) ScrollBarID = 40;
		DoneID = bg2ee ? 42 : 28;
		TextAreaID = bg2ee ? 41 : 26;
		PointsLabelID = LABEL + 0x18;
		if (EnhanceGUI) {
			SetVisible(CreateScrollBar(win, ScrollBarID, Region(290, 142, 16, 252)), false);
			// 25th spell button for sorcerers
			CreateButton(win, 24, Region(231, 345, 42, 42));
		}
		SpellStart = 0;
	}

	// the done button also doubles as a next button
	SetDisabled(DoneButton(), true);
	OnPress(DoneButton(), SpellsDonePress);
	SetText(DoneButton(), ieStrRef(11973));
	MakeDefault(DoneButton());
}

// Opens the spells selection window. It handles spell learning,
// memorization or both, depending on class and game specifics.
//
// table should refer to the name of the classes MXSPLxxx.2da.
// level contains the current level of the actor.
// diff contains the difference from the old level.
// kit should always be GetKitIndex except when dualclassing.
// gen is true if this is for character generation.
// recommend is used in bg2 for spell recommendation / autopick.
void OpenSpellsWindow(int actor, std::string table, int level, int diff, int kit, bool gen, bool recommend)
{
	if (GameCheck::IsIWD2()) {
		RunPending("LUSpellSelection", "OpenSpellsWindow (iwd2)");
		return;
	}
	// enhance GUI?
	EnhanceGUI = !GameCheck::IsAnyEE() && !GameCheck::IsIWD1();

	// save our pc
	pc = actor;
	chargen = gen;
	// this ensures compatibility with chargen, sorc, and dual-classing
	KitMask = kit == 0 ? 0x4000 : kit;
	SpellBookType = IE_SPELL_TYPE_WIZARD;
	SpellLevel = 0;

	const std::string className = GUICommon::GetClassRowName(pc);
	MemoOnlyMode = NeedsOnlyMemoStep();
	if (MemoOnlyMode) {
		// force priests
		table = Cell::Str(CommonTables::ClassSkills, className, "CLERICSPELL");
		if (table == "*") table = Cell::Str(CommonTables::ClassSkills, className, "DRUIDSPELL");
		table = Spellbook::GetPriestSpellTable(table);
		SpellBookType = IE_SPELL_TYPE_PRIEST;
	}

	// make sure there is an entry at the given level (bard)
	SpellsWindow = nullptr;
	AutoTable SpellsToMemoTable = Cell::Load(table, true);
	if (!SpellsToMemoTable || !Cell::Int(SpellsToMemoTable, std::to_string(level), "1")) {
		CloseAndContinue();
		return;
	}

	SetupWindow(recommend);

	// setup our variables - make sure to reset globals for when another pc hits this code
	SetVar("SpellTopIndex", 0);
	Memorization = false;
	BonusPoints.fill(0);
	MemoBook.assign(ButtonCount, 0);

	// adjust the table for the amount of spells available for learning for free
	AutoTable SpellLearnTable = Cell::Load(Spellbook::GetSpellLearningTable(table));

	bool AlreadyShown = false;
	for (int i = 0; i < 9; i++) {
		// also make sure we don't learn too many, which is important for sorcerers
		const std::string column = std::to_string(i + 1);
		PointsLeft[i] = int(Cell::Int(SpellLearnTable, std::to_string(level), column) - Cell::Int(SpellLearnTable, std::to_string(level - diff), column));
		if (PointsLeft[i] <= 0) continue;
		PointsLeft[i] += GetBonusSlots(i, className);

		// get all the spells of the given level
		if (MemoOnlyMode) {
			Spells[i] = Spellbook::GetKnownPriestSpells(pc, i, SpellBookType);
			SpellLevel = 0;
			PointsLeft[SpellLevel] = 1 + BonusPoints[SpellLevel];
			SetDisabled(DoneButton(), true);
			Memorization = true;
			ShowKnownSpells();
			AlreadyShown = true;
			continue;
		}
		Spells[i] = Spellbook::GetMageSpells(KitMask, GemRB::GetPlayerStat(pc, IE_ALIGNMENT), i + 1);
		// dump all the spells we already know
		std::erase_if(Spells[i], [i](const Spellbook::LearnableSpell& s) { return Spellbook::HasSpell(pc, SpellBookType, i, s.ref) >= 0; });

		// display these spells if it's the first non-zero level
		if (!AlreadyShown) {
			// save the level and spellbook data
			SpellLevel = i;
			SpellBook.assign(Spells[i].size(), 0);
			UpdateScrollBar();
			ShowSpells();
			AlreadyShown = true;
		}
	}

	// show the selection window
	if (chargen && recommend) {
		Focus(SpellsWindow.Get());
	} else {
		SpellsWindow.Get()->DisplayModal(Window::ModalShadow::Gray);
	}

	// no new spells?
	if (!AlreadyShown) CloseAndContinue();
}

}

// ---- LUCommon.py ----
namespace LUCommon {

// the levels asked for, or the actor's own
static Levels SetupLevels(int pc, const Levels& Level, int offset = 0)
{
	Levels levels = Level;
	if (levels.empty()) {
		levels = { GemRB::GetPlayerStat(pc, IE_LEVEL), GemRB::GetPlayerStat(pc, IE_LEVEL2), GemRB::GetPlayerStat(pc, IE_LEVEL3) };
	}
	for (int& level : levels) level += offset;
	return levels;
}

// the class ids that count: each of a multi's, a dual's newer one, or the class
static std::vector<int> ActiveClasses(int pc)
{
	const auto Multi = GUICommon::IsMultiClassed(pc, true);
	const auto Dual = GUICommon::IsDualClassedDetailed(pc);
	if (Multi[0] > 1) return std::vector<int>(Multi.begin() + 1, Multi.begin() + 1 + Multi[0]);
	if (Dual.status == 3) return { int(Cell::Int(CommonTables::KitList, Dual.kitIndex, std::string("CLASS"))) };
	if (Dual.status) return { int(Cell::Int(CommonTables::ClassText, Dual.second, "CLASSID")) };
	return { GemRB::GetPlayerStat(pc, IE_CLASS) };
}

static Levels SetupClassLevels(int pc, const Levels& Level, int offset)
{
	Levels levels = SetupLevels(pc, Level, offset);
	// assume Level is correct if passed
	if (Level.empty() && GUICommon::IsDualClassedDetailed(pc).status && GUICommon::IsDualSwap(pc)) {
		std::swap(levels[0], levels[1]);
	}
	return levels;
}

// Updates an actors saving throws based upon level.
void SetupSavingThrows(int pc, const Levels& Level)
{
	Levels levels = SetupClassLevels(pc, Level, -1);
	const std::vector<int> Class = ActiveClasses(pc);
	if (Class.size() > levels.size()) return;

	// see if we can add racial bonuses to saves
	const std::string RaceSaveTableName = Cell::Str(CommonTables::RaceData, GUICommon::GetRaceRowName(pc), "SAVE");
	AutoTable RaceSaveTable;
	int Con = 0;
	if (RaceSaveTableName != "-1" && RaceSaveTableName != "*") {
		RaceSaveTable = Cell::Load(RaceSaveTableName);
		Con = std::min(GemRB::GetPlayerStat(pc, IE_CON, true) - 1, int(RaceSaveTable->GetColumnCount()) - 1);
	}

	// preload our tables to limit multi-classed lookups
	std::vector<AutoTable> SaveTables;
	long ClassBonus = 0;
	for (int cls : Class) {
		const std::string RowName = GUICommon::GetClassRowNameByClass(cls);
		SaveTables.push_back(Cell::Load(Cell::Str(CommonTables::Classes, RowName, "SAVE")));
		// use numeric value
		ClassBonus += Cell::Int(CommonTables::ClassSkills, RowName, "SAVEBONUS");
	}

	// make sure to limit the levels to the table allowable
	const int MaxLevel = int(SaveTables[0]->GetColumnCount()) - 1;
	for (int& level : levels) level = std::min(level, MaxLevel);

	// save the saves
	for (int row = 0; row < 5; row++) {
		long CurrentSave = GemRB::GetPlayerStat(pc, unsigned(IE_SAVEVSDEATH + row), true);
		for (size_t i = 0; i < Class.size(); i++) {
			// loop through each class and update the save value if we have
			// a better save
			const long TmpSave = Cell::Int(SaveTables[i], row, levels[i]);
			if (TmpSave && (TmpSave < CurrentSave || i == 0)) CurrentSave = TmpSave;
		}

		// add racial bonuses if applicable (small pc's)
		if (RaceSaveTable) CurrentSave -= Cell::Int(RaceSaveTable, row, Con);

		// add class bonuses if applicable (paladin)
		CurrentSave -= ClassBonus;
		GemRB::SetPlayerStat(pc, unsigned(IE_SAVEVSDEATH + row), CurrentSave);
	}
}

// Gets the next level based on current experience.
int GetNextLevelFromExp(double XP, int Class)
{
	const auto Row = CommonTables::NextLevel->GetRowIndex(GUICommon::GetClassRowNameByClass(Class));
	const int NLNumCols = int(CommonTables::NextLevel->GetColumnCount());
	for (int i = 1; i < NLNumCols; i++) {
		if (XP < double(Cell::Int(CommonTables::NextLevel, Row, i))) return i;
	}
	// fix hacked characters that have more xp than the xp cap
	return NLNumCols;
}

// Updates an actors THAC0 based upon level.
void SetupThaco(int pc, const Levels& Level)
{
	Levels levels = SetupClassLevels(pc, Level, -1);
	const std::vector<int> Class = ActiveClasses(pc);
	if (Class.size() > levels.size()) return;

	AutoTable ThacoTable = Cell::Load("THAC0");

	// make sure to limit the levels to the table allowable
	const int MaxLevel = int(ThacoTable->GetColumnCount()) - 1;
	const long OldThaco = GemRB::GetPlayerStat(pc, IE_TOHIT, true);
	long CurrentThaco = OldThaco;
	for (size_t i = 0; i < Class.size(); i++) {
		const std::string ClassName = GUICommon::GetClassRowNameByClass(Class[i]);
		CurrentThaco = std::min(CurrentThaco, Cell::Int(ThacoTable, ClassName, std::to_string(std::min(levels[i], MaxLevel) + 1)));
	}

	// only update if we have a better thac0
	if (CurrentThaco < OldThaco) GemRB::SetPlayerStat(pc, IE_TOHIT, CurrentThaco);
}

// Updates an actors lore based upon the change in levels.
void SetupLore(int pc, const Levels& LevelDiff)
{
	const Levels LevelDiffs = SetupClassLevels(pc, LevelDiff, 0);
	const std::vector<int> Class = ActiveClasses(pc);
	if (Class.size() > LevelDiffs.size()) return;

	AutoTable LoreTable = Cell::Load("lore");
	long CurrentLore = GemRB::GetPlayerStat(pc, IE_LORE, true);
	for (size_t i = 0; i < Class.size(); i++) {
		// correct unlisted progressions
		std::string ClassName = GUICommon::GetClassRowNameByClass(Class[i]);
		if (ClassName == "SORCERER") {
			ClassName = "MAGE";
		} else if (ClassName == "MONK") { // monks have a rate of 1, so this is arbitrary
			ClassName = "CLERIC";
		}
		// add the lore from this class to the total lore
		CurrentLore += LevelDiffs[i] * Cell::Int(LoreTable, ClassName, "RATE");
	}
	GemRB::SetPlayerStat(pc, IE_LORE, CurrentLore);
}

// Updates an actors hp based upon level and the change in levels.
void SetupHP(int pc, const Levels& Level, const Levels& LevelDiff)
{
	const Levels levels = SetupLevels(pc, Level);
	Levels LevelDiffs = SetupLevels(pc, LevelDiff);
	if (levels.size() != LevelDiffs.size()) return;

	// adjust the class for multi/dual chars
	const auto Multi = GUICommon::IsMultiClassed(pc, true);
	const auto Dual = GUICommon::IsDualClassedDetailed(pc);
	if (Multi[0] <= 1 && Dual.status) { // only worry about the newer class
		// we only get the hp bonus if the old class is reactivated
		if (levels[0] <= levels[1]) return;
		// if Level and LevelDiff are passed, we assume it is correct
		if (GUICommon::IsDualSwap(pc) && Level.empty() && LevelDiff.empty()) {
			std::swap(LevelDiffs[0], LevelDiffs[1]);
		}
	}
	const std::vector<int> Class = ActiveClasses(pc);
	if (Class.size() > levels.size()) return;

	// get the correct hp for barbarians
	const int Kit = GUICommon::GetKitIndex(pc);
	const std::string KitName = GUICommon::GetKitRowName(pc, true, Kit);
	std::string ClassName;
	if (Kit && !Dual.status && Multi[0] < 2 && CommonTables::Classes->GetRowIndex(KitName) != Table2DA::npos) {
		ClassName = KitName;
	}

	// determine the minimum hp roll
	const long MinRoll = Cell::Int(Cell::Load("hpconbon"), GemRB::GetPlayerStat(pc, IE_CON) - 1, 2); // MIN_ROLL column

	// loop through each class and update the hp
	const int OldHP = GemRB::GetPlayerStat(pc, IE_MAXHITPOINTS, true);
	int CurrentHP = 0;
	const double Divisor = double(Class.size());
	AutoTable HPClassTable = Cell::Load("hpclass");
	for (size_t i = 0; i < Class.size(); i++) {
		// check this classes hp table for any gain
		// ees actually provide separate mc and kit tables
		// the mc ones are unused and the same per-class method is used as before
		// so we only need check additionally for kits
		// ... and make sure the kit is for the currently inspected class
		if (GameCheck::IsAnyEE() && Kit) {
			const auto KitRow = CommonTables::KitList->FindTableValue("ROWNAME", KitName);
			if (Cell::Int(CommonTables::KitList, KitRow, std::string("CLASS")) == Class[i]) ClassName = KitName;
		}
		if (ClassName.empty() || Class.size() > 1) {
			ClassName = GUICommon::GetClassRowNameByClass(Class[i]);
		}
		AutoTable HPTable = Cell::Load(Cell::Str(HPClassTable, ClassName, "TABLE"));

		// make sure we are within table ranges
		const int MaxLevel = int(HPTable->GetRowCount()) - 1;
		if (LevelDiffs[i] <= 0) continue;
		const int LowLevel = std::clamp(levels[i] - LevelDiffs[i], 0, MaxLevel);
		const int HiLevel = std::clamp(levels[i], 0, MaxLevel);

		// add all the hp for the given level
		// we use ceil to ensure each class gets hp
		for (int level = LowLevel; level < HiLevel; level++) {
			const int sides = int(Cell::Int(HPTable, level, 0));
			const int rolls = int(Cell::Int(HPTable, level, 1));
			const int bonus = int(Cell::Int(HPTable, level, 2));

			// we only do a roll on core difficulty or higher
			// and if maximum HP rolls (bg2 and later) are disabled
			// and/or if it is bg1 chargen (I guess too many testers got annoyed)
			// BUT when we do roll, constitution gives a kind of a luck bonus to the roll
			int hp = bonus;
			if (rolls) {
				const bool roll = GemRB::GetVar("Difficulty Level") >= 3 && !GemRB::GetVar("Maximum HP") && !(GameCheck::IsBG1() && LowLevel == 0) && MinRoll < sides;
				hp = roll ? GemRB::Roll(rolls, sides, bonus) : rolls * sides + bonus;
				if (roll && MinRoll > 1 && hp - bonus < MinRoll) hp = int(MinRoll) + bonus;
			}
			// ensure atleast 1hp is given
			// this is safe for inactive dualclass levels too (handled above)
			const int AddedHP = int(hp / Divisor + 0.5);
			CurrentHP += AddedHP == 0 ? 1 : AddedHP;
		}
	}

	// update our hp values
	GemRB::SetPlayerStat(pc, IE_MAXHITPOINTS, CurrentHP + OldHP);
	GemRB::SetPlayerStat(pc, IE_HITPOINTS, CurrentHP + GemRB::GetPlayerStat(pc, IE_HITPOINTS));
}

}

}
