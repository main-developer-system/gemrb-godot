// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/GUICommon.py (the class, kit and time helpers), CommonTables.py,
// LUCommon.py (the level-up check) and Clock.py.
#include "GUIScripts.h"

#include "GameData.h"
#include "Interface.h"
#include "Log.h"
#include "SClassID.h"
#include "ie_stats.h"

#include <cstdlib>
#include <stdexcept>

namespace ie::gs {

// ---- CommonTables.py ----
namespace CommonTables {

// these two are only used in SetEncumbranceLabels, but that is called very often
AutoTable StrMod, StrModEx;
AutoTable Classes, KitList, ClassSkills, Races, NextLevel;
AutoTable Pdolls, SpellDisplay, Aligns, ItemType;
AutoTable WeapProfs, CharProfs, RaceData, ClassText;
AutoTable Ability;
static bool Loaded = false;

static AutoTable LoadTable(const char* name)
{
	return core->gamedata->LoadTable(ResRef(name), true);
}

void Load()
{
	if (Loaded) return;

	Classes = LoadTable("classes");
	ClassSkills = LoadTable("clskills");
	Races = LoadTable("racetext");
	if (GameCheck::IsIWD2()) {
		RaceData = LoadTable("racetext");
	} else {
		RaceData = LoadTable("racedata");
	}
	NextLevel = LoadTable("xplevel");
	StrMod = LoadTable("strmod");
	StrModEx = LoadTable("strmodex");
	SpellDisplay = LoadTable("spldisp");
	ItemType = LoadTable("itemtype");
	Ability = LoadTable("ability");

	// tables that are only in some games, but not optional there
	if (GemRB::HasResource("kitlist", IE_2DA_CLASS_ID)) {
		KitList = LoadTable("kitlist");
	}
	if (GemRB::HasResource("pdolls", IE_2DA_CLASS_ID)) {
		Pdolls = LoadTable("pdolls");
	}
	if (GemRB::HasResource("aligns", IE_2DA_CLASS_ID)) {
		Aligns = LoadTable("aligns");
	}
	if (GemRB::HasResource("weapprof", IE_2DA_CLASS_ID)) {
		WeapProfs = LoadTable("weapprof");
	}
	if (GemRB::HasResource("charprof", IE_2DA_CLASS_ID)) {
		CharProfs = LoadTable("charprof");
	}
	if (GameCheck::IsIWD2()) {
		ClassText = Classes;
	} else if (GemRB::HasResource("clastext", IE_2DA_CLASS_ID)) {
		ClassText = LoadTable("clastext");
	}

	Loaded = true;
}

}

// Table.GetValue(row, col, GTV_INT) and FindValue answer None for npos
static int TableInt(const AutoTable& table, Table2DA::index_t row, Table2DA::index_t col)
{
	return int(std::strtol(table->QueryField(row, col).c_str(), nullptr, 0));
}

namespace GUICommon {

// GUICommon.SelectAllOnPress
void SelectAllOnPress()
{
	GemRB::GameSelectPC(0, true);
}

// GUICommon.SetFullDateTokens
String SetFullDateTokens(int days, int hours, bool anded)
{
	String time;
	if (days == 1) {
		time = GemRB::GetString(ieStrRef(10698));
	} else {
		time = GemRB::GetString(ieStrRef(10697));
	}
	time += u" ";

	if (anded) time += GemRB::GetString(ieStrRef(10699)) + u" ";

	if (days == 0) {
		// only display hours
		time.clear();
	}

	if (hours == 1) {
		time += GemRB::GetString(ieStrRef(10701));
	} else {
		time += GemRB::GetString(ieStrRef(10700));
	}
	return time;
}

static String Num(long n)
{
	return StringFromUtf8(std::to_string(n).c_str());
}

// GUICommon.SetGamedaysAndHourToken
void SetGamedaysAndHourToken()
{
	const long currentTime = long(GemRB::GetGameTime());
	const long days = currentTime / 7200;
	const long hours = (currentTime % 7200) / 300;
	GemRB::SetToken("GAMEDAY", Num(days));
	GemRB::SetToken("GAMEDAYS", Num(days));
	GemRB::SetToken("HOUR", Num(hours));
	// ee extras
	GemRB::SetToken("DAY", Num(days));
	const long mins = (currentTime / 60) % 60;
	GemRB::SetToken("MINUTE", Num(mins));
	GemRB::SetToken("DURATION", SetFullDateTokens(int(days), int(hours), true));
	GemRB::SetToken("DURATIONNOAND", SetFullDateTokens(int(days), int(hours), false));
}

// GUICommon.SetButtonAnchor
void SetButtonAnchor(Button* btn, int x, int y)
{
	GUIClasses::SetFlags(btn, IE_GUI_BUTTON_ALIGN_ANCHOR, BitOp::OR);
	if (GameCheck::IsPST()) {
		y = 1; // inventory
	}
	GUIClasses::SetAnchor(btn, x, y);
}

// GUICommon.GetClassRowName(value, "class")
std::string GetClassRowNameByClass(int classID)
{
	CommonTables::Load();
	if (!CommonTables::ClassText) return "";
	const auto classIndex = CommonTables::ClassText->FindTableValue("CLASSID", long(classID));
	if (classIndex == Table2DA::npos) return "";
	return CommonTables::ClassText->GetRowName(classIndex);
}

// GUICommon.GetRaceRowName; an empty name stands for None
std::string GetRaceRowName(int actor, int race)
{
	CommonTables::Load();
	Table2DA::index_t raceIndex;
	if (race != -1) {
		raceIndex = CommonTables::Races->FindTableValue("ID", long(race));
	} else if (GameCheck::IsIWD2()) {
		// IDLUCommon.GetRace comes with the iwd2 level-up scripts
		RunPending("IDLUCommon", "GetRace");
		return "";
	} else {
		race = GemRB::GetPlayerStat(actor, IE_RACE, true);
		raceIndex = CommonTables::Races->FindTableValue("ID", long(race));
	}
	if (raceIndex == Table2DA::npos) {
		return "";
	}
	return CommonTables::Races->GetRowName(raceIndex);
}

// GUICommon.GetClassRowName(actor)
std::string GetClassRowName(int actor)
{
	return GetClassRowNameByClass(GemRB::GetPlayerStat(actor, IE_CLASS));
}

// GUICommon.HasMultiClassBits: classes.2da MULTI
int HasMultiClassBits(int actor)
{
	CommonTables::Load();
	const std::string& multiBits = CommonTables::Classes->QueryField(GetClassRowName(actor), "MULTI");
	// we have no entries for npc creature classes, so treat them as single-classed
	if (multiBits == "*") return 0;
	return int(std::strtol(multiBits.c_str(), nullptr, 0));
}

// GUICommon.GetKitIndex
int GetKitIndex(int actor)
{
	CommonTables::Load();
	const int kit = GemRB::GetPlayerStat(actor, IE_KIT);
	int kitIndex = 0;

	// make sure original saves get translated properly
	if ((kit & 0xc000) == 0x4000) {
		kitIndex = kit & 0xfff;
	}

	// carefully looking for kit by the usability flag
	// since the barbarian kit id clashes with the no-kit value
	if (kitIndex == 0 && kit != 0x4000 && CommonTables::KitList) {
		const auto idx = CommonTables::KitList->FindTableValue("UNUSABLE", long(kit));
		kitIndex = idx == Table2DA::npos ? 0 : int(idx);
	}
	return kitIndex;
}

// GUICommon.GetKitRowName
std::string GetKitRowName(int pc, bool extraCheck, int idx)
{
	const int kitIndex = idx == -1 ? GetKitIndex(pc) : idx;
	if (kitIndex && extraCheck && CommonTables::KitList) {
		const std::string& kitRow = CommonTables::KitList->GetRowName(Table2DA::index_t(kitIndex));
		return CommonTables::KitList->QueryField(kitRow, "ROWNAME");
	}
	return GetClassRowName(pc);
}

// GUICommon.IsDualClassedDetailed
DualInfo IsDualClassedDetailed(int actor, bool verbose)
{
	CommonTables::Load();
	const int multi = HasMultiClassBits(actor);
	if (multi == 0) return DualInfo(); // also catches iwd2

	const int dualedFrom = GemRB::GetPlayerStat(actor, IE_MC_FLAGS) & MC_WAS_ANY;
	if (dualedFrom == 0) return DualInfo();

	if (!verbose) {
		DualInfo info;
		info.status = 1;
		return info;
	}

	const int kitIndex = GetKitIndex(actor);
	std::string kittedClassName;
	std::string kitName;
	if (kitIndex && CommonTables::KitList) {
		kitName = GetKitRowName(actor, true, kitIndex);
		const std::string& kittedClass = CommonTables::KitList->QueryField(std::to_string(kitIndex), "CLASS");
		const auto kittedClassIndex = CommonTables::ClassText->FindTableValue("CLASSID", std::strtol(kittedClass.c_str(), nullptr, 0));
		kittedClassName = CommonTables::ClassText->GetRowName(kittedClassIndex);
	}

	// first (previous) class of the dual class
	const auto firstClassIndex = CommonTables::Classes->FindTableValue("MC_WAS_ID", long(dualedFrom));
	const std::string firstClassName = CommonTables::Classes->GetRowName(firstClassIndex);

	// use the first class of the multiclass bunch that isn't the same as the first class
	std::string secondClassName;
	bool found = false;
	for (int i = 1; i <= 32 && (multi >> (i - 1)); i++) {
		const int mask = 1 << (i - 1);
		if ((multi & mask) == 0) continue;
		const auto classIndex = CommonTables::ClassText->FindTableValue("CLASSID", long(i));
		const std::string className = CommonTables::ClassText->GetRowName(classIndex);
		if (className == firstClassName) continue;
		secondClassName = className;
		found = true;
		break;
	}
	if (!found) {
		Log(LogLevel::Warning, "IsDualClassed", "Invalid dualclass combination, treating as a single class!");
		return DualInfo();
	}

	DualInfo info;
	if (kittedClassName == firstClassName && kitIndex) {
		info.status = 1;
	} else if (kittedClassName == secondClassName) {
		info.status = 3;
	} else {
		info.status = 2;
	}
	info.first = firstClassName;
	info.second = secondClassName;
	info.kitName = kitName;
	info.kitIndex = kitIndex;
	return info;
}

bool IsDualClassed(int actor)
{
	return IsDualClassedDetailed(actor, false).status > 0;
}

static std::vector<std::string> Split(const std::string& s, char sep)
{
	std::vector<std::string> parts;
	size_t start = 0;
	while (true) {
		const size_t at = s.find(sep, start);
		parts.push_back(s.substr(start, at - start));
		if (at == std::string::npos) break;
		start = at + 1;
	}
	return parts;
}

// GUICommon.IsDualSwap (without the override)
bool IsDualSwap(int actor)
{
	const DualInfo dual = IsDualClassedDetailed(actor);
	// not dual classed
	if (dual.status == 0) return false;

	// split the full class name into its individual parts
	// i.e FIGHTER_MAGE becomes [FIGHTER, MAGE]
	const std::vector<std::string> classes = Split(GetClassRowName(actor), '_');

	// get our old class name
	const std::string& baseClass = dual.first;
	if (baseClass == "*") {
		// mod boilerplate
		return false;
	}
	// if our old class is the first class, we need to swap
	return classes[0] == baseClass;
}

// GUICommon.IsMultiClassed
std::array<int, 4> IsMultiClassed(int actor, bool verbose)
{
	// change this if it will ever be needed
	if (GameCheck::IsIWD2()) return { 0, -1, -1, -1 };

	// get our base class
	const int isMulti = HasMultiClassBits(actor);
	const bool isDual = IsDualClassed(actor);

	// dual-class char's look like multi-class chars
	if (isMulti == 0 || isDual) return { 0, -1, -1, -1 };
	if (!verbose) return { isMulti, -1, -1, -1 };

	// get all our classes (leave space for our number of classes in the return array)
	std::array<int, 3> classes {};
	int numClasses = 0;
	int mask = 1; // we're looking at multiples of 2
	const std::vector<std::string> classNames = Split(GetClassRowName(actor), '_');

	// loop through each class and test it as a mask
	const int classCount = int(CommonTables::Classes->GetRowCount());
	for (int i = 1; i < classCount; i++) {
		if ((isMulti & mask) == 0) {
			mask = 1 << i;
			continue;
		}
		// we need to place the classes in the array based on their order in the name,
		// NOT the order they are detected in
		const std::string currentName = GetClassRowNameByClass(i);
		if (currentName == "*") {
			// we read too far, as the upper range limit is greater than the number of "single" classes
			break;
		}
		for (size_t j = 0; j < classNames.size() && j < classes.size(); j++) {
			if (classNames[j] == currentName) {
				classes[j] = i; // mask is (i-1)^2 where i is class id
			}
		}
		numClasses++;
		mask = 1 << i;
	}

	// in case we couldn't figure out to which classes the multi belonged
	if (numClasses < 2) {
		Log(LogLevel::Error, "IsMultiClassed", "Couldn't figure out the individual classes of multiclass!");
		return { 0, -1, -1, -1 };
	}
	return { numClasses, classes[0], classes[1], classes[2] };
}

// GUICommon.IsNamelessOne
bool IsNamelessOne(int actor)
{
	// A very simple test to identify the actor as TNO
	if (!GameCheck::IsPST()) return false;
	return GemRB::GetPlayerStat(actor, IE_SPECIFIC) == 2;
}

// GUICommon.NamelessOneClass ("" for None)
std::string NamelessOneClass(int actor)
{
	return IsNamelessOne(actor) ? GetClassRowName(actor) : std::string();
}

}

// ---- LUCommon.py ----
namespace LUCommon {

// LUCommon.GetNextLevelExp
int GetNextLevelExp(int level, const std::string& className)
{
	CommonTables::Load();
	const auto row = CommonTables::NextLevel->GetRowIndex(className);
	if (row == Table2DA::npos) return 0;
	if (level < int(CommonTables::NextLevel->GetColumnCount(row))) {
		return TableInt(CommonTables::NextLevel, row, Table2DA::index_t(level));
	}
	// we could display the current level's max, but likely nobody cares
	// if you change it, check that all callers can handle it
	return 0;
}

// LUCommon.CanLevelUp
bool CanLevelUp(int actor)
{
	if (GameCheck::IsGemRBDemo()) return false;

	// get our class and placements for Multi'd and Dual'd characters
	std::string className = GUICommon::GetClassRowName(actor);
	const std::array<int, 4> multi = GUICommon::IsMultiClassed(actor, true);
	const GUICommon::DualInfo dual = GUICommon::IsDualClassedDetailed(actor);

	if (className.empty()) return false;

	// get all the levels and overall xp here
	int xp = GemRB::GetPlayerStat(actor, IE_XP);
	std::array<int, 3> levels = { GemRB::GetPlayerStat(actor, IE_LEVEL), GemRB::GetPlayerStat(actor, IE_LEVEL2), GemRB::GetPlayerStat(actor, IE_LEVEL3) };

	if (GemRB::GetPlayerStat(actor, IE_LEVELDRAIN) > 0) return false;

	if (GameCheck::IsIWD2()) {
		RunPending("GUIREC", "GetNextLevelExp"); // iwd2's levels come from GUIREC
		return false;
	}

	// hardcoded special case to handle TNO, who is usually a single class
	// but with three separate Levels/XP values and the ability to switch between them
	// it returns the active class if true
	const std::string switcherClass = GUICommon::NamelessOneClass(actor);
	if (!switcherClass.empty()) {
		int classXP = xp;
		int classLevel = levels[0];
		if (switcherClass == "MAGE") {
			classXP = GemRB::GetPlayerStat(actor, IE_XP_MAGE);
			classLevel = levels[1];
		} else if (switcherClass == "THIEF") {
			classXP = GemRB::GetPlayerStat(actor, IE_XP_THIEF);
			classLevel = levels[2];
		}
		const int tmpNext = GetNextLevelExp(classLevel, switcherClass);
		//ignore the rest of this function, to avoid false positives
		//other classes can only be achieved by hacking the game somehow
		return (tmpNext != 0 || classLevel == 0) && tmpNext <= classXP;
	}

	if (multi[0] > 1) { // multiclassed
		xp = xp / multi[0]; // divide the xp evenly between the classes
		for (int i = 0; i < multi[0]; i++) {
			// if any class can level, return 1
			const std::string tmpClassName = GUICommon::GetClassRowNameByClass(multi[i + 1]);
			const int tmpNext = GetNextLevelExp(levels[i], tmpClassName);
			if ((tmpNext != 0 || levels[i] == 0) && tmpNext <= xp) return true;
		}
		// didn't find a class that could level
		return false;
	} else if (dual.status > 0) { // dual classed
		// get the class we can level
		className = dual.second;
		if (GUICommon::IsDualSwap(actor)) {
			levels = { levels[1], levels[0], levels[2] };
		}
	}

	// check the class that can be level (single or dual)
	const int tmpNext = GetNextLevelExp(levels[0], className);
	return (tmpNext != 0 || levels[0] == 0) && tmpNext <= xp;
}

}

// ---- Clock.py ----
namespace Clock {

void CreateClockButton(Button* btn)
{
	if (!btn) return;

	const unsigned int flags = IE_GUI_BUTTON_PICTURE | IE_GUI_BUTTON_NORMAL;

	// FIXME: display all animations: CPEN, CGEAR, CDIAL
	GUIClasses::SetAnimation(btn, "CGEAR", 0, A_ANI_GAMEANIM);
	GUIClasses::SetState(btn, IE_GUI_BUTTON_ENABLED);
	GUIClasses::SetFlags(btn, flags, BitOp::SET);
	GUIClasses::OnPress(btn, [](Control*) { GemRB::GamePause(2, 0); });
	if (GameCheck::IsIWD2()) {
		GUIClasses::SetState(btn, IE_GUI_BUTTON_LOCKED); //no button depression, timer is an inset stone planet
	} else if (GameCheck::IsBG2OrEE()) {
		// GButton.CreateButton: a button covering this one
		Region frame = GUIClasses::GetFrame(btn);
		frame.x = frame.y = 0;
		Button* pen = GUIClasses::CreateButton(btn, 0x10000009, frame);
		GUIClasses::SetFlags(pen, flags | IE_GUI_VIEW_IGNORE_EVENTS, BitOp::SET);
		GUIClasses::SetAnimation(pen, "CPEN", 0, A_ANI_GAMEANIM);
	}
	UpdateClock();
}

void UpdateClock()
{
	Window* optionsWindow = GemRB::GetView<Window>("OPTWIN");
	Window* actionsWindow = GemRB::GetView<Window>("ACTWIN");

	Button* clock = nullptr;
	if (optionsWindow) {
		if (GameCheck::IsIWD2()) {
			clock = GUIClasses::GetControl<Button>(optionsWindow, 10);
		} else if (GUIClasses::GetControl(optionsWindow, 9)) {
			clock = GUIClasses::GetControl<Button>(optionsWindow, 9);
		}
		if (clock && !GUIClasses::IsVisible(clock)) {
			clock = nullptr;
		}
	}

	if (!clock && actionsWindow) {
		clock = GUIClasses::GetControl<Button>(actionsWindow, 62);
	}

	if (clock) {
		const int hours = int((GemRB::GetGameTime() % 7200) / 300);
		GUICommon::SetGamedaysAndHourToken();
		GUIClasses::SetBAM(clock, "CDIAL", 0, (hours + 12) % 24);
		GUIClasses::SetTooltip(clock, GemRB::GetString(ieStrRef(16041))); // refetch the string, since the tokens changed
	}
}

}

}
