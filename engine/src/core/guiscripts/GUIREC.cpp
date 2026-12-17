// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/GUIREC.py: the character record (stats, the full stat overview, the
// information and kit windows) and the parts of GUIRECCommon.py it uses (TypeSetStats,
// skills, ability and bonus spell lines, the biography window), with GUICommon's
// CanDualClass, IsWarrior and SetCurrentDateTokens. The customize windows are in
// GUIRECCommon.cpp; level up, dual class and party reform report themselves until their
// modules are ported.
#include "GUIScripts.h"
#include "GUIDefines.h"

#include "Button.h"
#include "Game.h"
#include "GameData.h"
#include "Interface.h"
#include "Label.h"
#include "Log.h"
#include "Spellbook.h"
#include "TableMgr.h"
#include "Tables.h"
#include "TextArea.h"
#include "Window.h"
#include "ie_stats.h"

#include <format>
#include <map>
#include <variant>

namespace ie::gs {

using namespace GUIClasses;

static constexpr Color ColorWhitish { 215, 215, 215, 255 };

static String ToString(long value)
{
	const std::string s = std::to_string(value);
	return String(s.begin(), s.end());
}

static String FromASCII(const std::string& s)
{
	return String(s.begin(), s.end());
}

// Table.GetValue(row, col) for a number
template<typename ROW, typename COL>
static long TableInt(const AutoTable& table, const ROW& row, const COL& col)
{
	return std::strtol(table->QueryField(row, col).c_str(), nullptr, 0);
}

// Table.GetValue(row, col, GTV_REF)
template<typename ROW, typename COL>
static String TableRef(const AutoTable& table, const ROW& row, const COL& col)
{
	return GemRB::GetString(ieStrRef(TableInt(table, row, col)));
}

// Python's // on integers
static long FloorDiv(long a, long b)
{
	long q = a / b;
	if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
	return q;
}

static AutoTable LoadTable(const char* name, bool silent = false)
{
	return core->gamedata->LoadTable(ResRef(name), silent);
}

// GUICommon.SafeStatEval("IE_" + name) for the six ability columns the dual-class tables use
static unsigned int AbilityStat(const std::string& name)
{
	static const std::map<std::string, unsigned int> stats = {
		{ "STR", IE_STR }, { "DEX", IE_DEX }, { "CON", IE_CON },
		{ "INT", IE_INT }, { "WIS", IE_WIS }, { "CHR", IE_CHR },
	};
	const auto it = stats.find(name);
	if (it == stats.end()) throw std::runtime_error("Invalid input! Bad data encountered, check the GemRB install's integrity!");
	return it->second;
}

// ---- GUICommon.py ----
namespace GUICommon {

bool CanDualClass(int actor)
{
	// race restriction (human)
	const std::string RaceName = GetRaceRowName(actor);
	if (RaceName.empty()) {
		return false;
	}
	const std::string RaceDual = CommonTables::RaceData->QueryField(RaceName, "CANDUAL");
	if (RaceDual != "1") {
		return false;
	}

	// already dualclassed
	if (IsDualClassed(actor)) {
		return false;
	}

	AutoTable DualClassTable = LoadTable("dualclas");
	const std::string ClassName = GetClassRowName(actor);
	const int KitIndex = GetKitIndex(actor);
	const std::string ClassTitle = GetKitRowName(actor, true, KitIndex);
	TableMgr::index_t Row = DualClassTable->GetRowIndex(ClassTitle);
	if (Row == TableMgr::npos && KitIndex > 0) {
		// retry with the baseclass in case the kit/school is missing (eg. wildmages)
		Row = DualClassTable->GetRowIndex(ClassName);
	}

	if (Row == TableMgr::npos) {
		Log(LogLevel::Message, "GUIScript", "CannotDualClass: inappropriate starting class");
		return false;
	}

	// create a lookup table for the DualClassTable columns
	std::vector<std::string> classes;
	for (TableMgr::index_t col = 0; col < DualClassTable->GetColumnCount(); col++) {
		classes.push_back(DualClassTable->GetColumnName(col));
	}

	std::vector<std::string> matches;
	long Sum = 0;
	for (TableMgr::index_t col = 0; col < DualClassTable->GetColumnCount(); col++) {
		const long value = TableInt(DualClassTable, Row, col);
		Sum += value;
		if (value == 1) {
			matches.push_back(classes[col]);
		}
	}

	// cannot dc if all the columns of the DualClassTable are 0
	if (Sum == 0) {
		Log(LogLevel::Message, "GUIScript", "CannotDualClass: all the columns of the DualClassTable are 0");
		return false;
	}

	// if the only choice for dc is already the same as the actors base class
	if (Sum == 1 && std::find(matches.begin(), matches.end(), ClassName) != matches.end() && KitIndex == 0) {
		Log(LogLevel::Message, "GUIScript", "CannotDualClass: the only choice for dc is already the same as the actors base class");
		return false;
	}

	AutoTable AlignmentTable = LoadTable("alignmnt");
	const int Alignment = GemRB::GetPlayerStat(actor, IE_ALIGNMENT);
	const TableMgr::index_t AlignmentRow = CommonTables::Aligns->FindTableValue(3, long(Alignment));
	const std::string AlignmentColName = CommonTables::Aligns->QueryField(AlignmentRow, 4);
	if (AlignmentColName == "-1") {
		Log(LogLevel::Message, "GUIScript", "CannotDualClass: extraordinary character alignment");
		return false;
	}
	Sum = 0;
	for (const auto& classy : matches) {
		Sum += TableInt(AlignmentTable, classy, AlignmentColName);
	}

	// cannot dc if all the available classes forbid the chars alignment
	if (Sum == 0) {
		Log(LogLevel::Message, "GUIScript", "CannotDualClass: all the available classes forbid the chars alignment");
		return false;
	}

	// check current class' stat limitations
	AutoTable CurrentStatTable = LoadTable("abdcscrq");
	TableMgr::index_t ClassStatIndex = CurrentStatTable->GetRowIndex(ClassTitle);
	if (ClassStatIndex == TableMgr::npos && KitIndex > 0) {
		// retry with the baseclass in case the kit/school is missing (eg. wildmages)
		ClassStatIndex = CurrentStatTable->GetRowIndex(ClassName);
	}
	for (TableMgr::index_t stat = 0; stat < 6; stat++) {
		const long minimum = TableInt(CurrentStatTable, ClassStatIndex, stat);
		const std::string& name = CurrentStatTable->GetColumnName(stat);
		if (GemRB::GetPlayerStat(actor, AbilityStat(name.substr(4)), true) < minimum) {
			Log(LogLevel::Message, "GUIScript", "CannotDualClass: current class' stat limitations are too big");
			return false;
		}
	}

	// check new class' stat limitations - make sure there are any good class choices
	AutoTable TargetStatTable = LoadTable("abdcdsrq");
	size_t bad = 0;
	for (const auto& match : matches) {
		const TableMgr::index_t idx = TargetStatTable->GetRowIndex(match);
		for (TableMgr::index_t stat = 0; stat < 6; stat++) {
			const long minimum = TableInt(TargetStatTable, idx, stat);
			const std::string& name = TargetStatTable->GetColumnName(stat);
			if (GemRB::GetPlayerStat(actor, AbilityStat(name.substr(4)), true) < minimum) {
				bad += 1;
				break;
			}
		}
	}
	if (matches.size() == bad) {
		Log(LogLevel::Message, "GUIScript", "CannotDualClass: no good new class choices");
		return false;
	}

	// must be at least level 2
	if (GemRB::GetPlayerStat(actor, IE_LEVEL) == 1) {
		Log(LogLevel::Message, "GUIScript", "CannotDualClass: level 1");
		return false;
	}
	return true;
}

// better than checking clswpbon GETS_PROF_APR / ZERO_SKILL_THAC0
// since those values could get changed, but new class additions are rare
// brand new types of warriors would probably require engine changes
static bool HasWarriorName(const std::string& className)
{
	for (const char* name : { "FIGHTER", "PALADIN", "RANGER", "MONK", "BARBARIAN" }) {
		if (className.find(name) != std::string::npos) {
			return true;
		}
	}
	return false;
}

bool IsWarrior(int actor)
{
	const std::string className = GetClassRowName(actor);
	if (GameCheck::IsPST()) {
		// no column there
		return className.find("FIGHTER") != std::string::npos;
	}

	const bool isWarrior = HasWarriorName(className);

	if (IsDualClassed(actor)) {
		const int DualedFrom = GemRB::GetPlayerStat(actor, IE_MC_FLAGS) & MC_WAS_ANY;
		const TableMgr::index_t FirstClassIndex = CommonTables::Classes->FindTableValue("MC_WAS_ID", long(DualedFrom));
		const std::string FirstClassName = CommonTables::Classes->GetRowName(FirstClassIndex);
		// there are no warrior to warrior dualclasses, so if the previous class was one, the current one certainly isn't
		if (HasWarriorName(FirstClassName)) {
			return false;
		}
		// but there are also non-warrior to non-warrior dualclasses, so just use the new class check
	}

	return isWarrior;
}

String SetCurrentDateTokens(const GemRB::PCStatsInfo& stat, bool plural)
{
	// NOTE: currentTime is in seconds, joinTime is in seconds * 15
	//   (script updates). In each case, there are 60 seconds
	//   in a minute, 24 hours in a day, but ONLY 5 minutes in an hour!!
	// Hence currentTime (and joinTime after div by 15) has
	//   7200 secs a day (60 * 5 * 24)
	const long currentTime = long(GemRB::GetGameTime());
	const long joinTime = long(stat.JoinDate) - long(stat.AwayTime);

	const long party_time = currentTime - FloorDiv(joinTime, 15L);
	const long days = FloorDiv(party_time, 7200L);
	long rem = party_time % 7200;
	if (rem < 0) rem += 7200; // Python's modulo
	const long hours = rem / 300;

	GemRB::SetToken("GAMEDAYS", ToString(days));
	GemRB::SetToken("HOUR", ToString(hours));
	if (plural) {
		return u"";
	}

	return SetFullDateTokens(int(days), int(hours), true);
}

}

// ---- GUIRECCommon.py ----
namespace GUIRECCommon {

// one entry of a stats list: a (strref or text, value, type) tuple, a bare strref
// (a title), a bare string (newlines and such) or None
struct Stat {
	enum class Kind { Tuple, Ref, Text, None } kind = Kind::Tuple;
	std::variant<ieStrRef, String> label = ieStrRef(0);
	// nullopt is Python's None
	std::optional<std::variant<long, String>> val = 0L;
	char type = 0; // 0 is the empty stattype ''

	static Stat T(ieStrRef ref, long val, char type) { return { Kind::Tuple, ref, val, type }; }
	static Stat T(int ref, long val, char type) { return { Kind::Tuple, ieStrRef(ref), val, type }; }
	static Stat T(int ref, const String& val, char type) { return { Kind::Tuple, ieStrRef(ref), val, type }; }
	static Stat T(int ref, std::optional<String> val, char type)
	{
		if (!val) return { Kind::Tuple, ieStrRef(ref), std::nullopt, type };
		return { Kind::Tuple, ieStrRef(ref), *val, type };
	}
	static Stat T(const String& text, long val, char type) { return { Kind::Tuple, text, val, type }; }
	static Stat T(const String& text, const String& val, char type) { return { Kind::Tuple, text, val, type }; }
	static Stat Ref(int ref) { return { Kind::Ref, ieStrRef(ref), 0L, 0 }; }
	static Stat Text(const String& s) { return { Kind::Text, s, 0L, 0 }; }
};
using Stats = std::vector<Stat>;

static String LabelString(const Stat& s)
{
	if (std::holds_alternative<String>(s.label)) return std::get<String>(s.label);
	return GemRB::GetString(std::get<ieStrRef>(s.label));
}

static String ValueString(const std::variant<long, String>& v)
{
	if (std::holds_alternative<long>(v)) return ToString(std::get<long>(v));
	return std::get<String>(v);
}

String TypeSetStats(const Stats& stats, int pc, bool recolor = false)
{
	std::vector<String> res;
	bool lines = false;
	bool noP = false;
	const String won = u"[color=FFFFFF]";
	const String woff = u"[/color]";

	// everyone but bg1 has it somewhere
	std::optional<std::variant<long, String>> str_None;
	if (GameCheck::IsBG2OrEE()) {
		str_None = GemRB::GetString(ieStrRef(61560));
	} else if (GameCheck::IsBG1()) {
		str_None = -1L;
	} else if (GameCheck::IsPST()) {
		str_None = GemRB::GetString(ieStrRef(41275));
	} else {
		str_None = GemRB::GetString(ieStrRef(17093));
	}

	auto GB = [pc](long s) { return long(GemRB::GetPlayerStat(pc, unsigned(s), true)); };
	auto GS = [pc](long s) { return long(GemRB::GetPlayerStat(pc, unsigned(s))); };

	for (const Stat& s : stats) {
		if (s.kind == Stat::Kind::Tuple) {
			const char stattype = s.type;
			std::variant<long, String> val;
			if (!s.val) {
				if (!(stattype != '0')) {
					// None == 0 is false in Python, so only the None branch applies
				}
				val = *str_None;
			} else {
				val = *s.val;
				const bool isZero = std::holds_alternative<long>(val) && std::get<long>(val) == 0;
				if (isZero && stattype != '0') {
					continue;
				}
			}
			const auto intVal = [&val]() { return std::holds_alternative<long>(val) ? std::get<long>(val) : 0L; };
			switch (stattype) {
				case '+': // pluses
					res.push_back(LabelString(s) + u" " + String(size_t(std::max(0L, intVal())), u'+'));
					break;
				case 'd': // strref is an already resolved string
					res.push_back(LabelString(s));
					break;
				case 'p': // a plus prefix if positive
					// special handling to cover bonus priest spells where string is resolved earlier
					if (intVal() > 0) {
						res.push_back(LabelString(s) + u": +" + ValueString(val));
					} else {
						res.push_back(LabelString(s) + u": " + ValueString(val));
					}
					break;
				case 's': { // both base and (modified) stat, but only if they differ
					const long base = GB(intVal());
					const long stat = GS(intVal());
					const String baseStr = LabelString(s) + u": " + ToString(stat);
					if (base == stat) {
						res.push_back(baseStr);
					} else {
						res.push_back(baseStr + u" (" + ToString(stat - base) + u")");
					}
					break;
				}
				case 'x': // x character before value
					res.push_back(LabelString(s) + u": x" + ValueString(val));
					break;
				case 'a': // value (portrait icon) + string
					// '%' is the separator glyph in the states font
					res.push_back(u"[cap][int=" + ValueString(val) + u"]%[/cap][p]" + LabelString(s) + u"[/p]");
					noP = true;
					break;
				case 'b': // strref is an already resolved string
					res.push_back(LabelString(s) + u": " + ValueString(val));
					break;
				case 'c': // normal string
					res.push_back(LabelString(s));
					break;
				case '0': // normal value
					res.push_back(LabelString(s) + u": " + ValueString(val));
					break;
				default: { // normal value + type character, for example percent sign
					String suffix;
					if (stattype) suffix.push_back(char16_t(stattype));
					res.push_back(LabelString(s) + u": " + ValueString(val) + suffix);
					break;
				}
			}
			lines = true;
		} else {
			if (s.kind == Stat::Kind::None) {
				if (!lines) {
					res.push_back(ValueString(*str_None));
				}
				res.push_back(u""); // eh?
			} else if (s.kind == Stat::Kind::Text) {
				const String& text = std::get<String>(s.label);
				if (text.find_first_not_of(u'\n') == String::npos) { // check if the string is all newlines
					// avoid "double" newlines (we use join later so we would get one more newline than is in s!)
					if (!res.empty()) {
						res.back() += text;
					}
				} else {
					res.push_back(text);
				}
			} else if (recolor) {
				res.push_back(won + LabelString(s) + woff);
			} else {
				res.push_back(LabelString(s));
			}
			lines = false;
		}
	}

	// effects only need a bump at the end, but pst doesn't show the icons
	if (GameCheck::IsPST()) {
		noP = true;
	}
	String joined;
	for (size_t i = 0; i < res.size(); ++i) {
		if (i) joined += u"\n";
		joined += res[i];
	}
	if (noP) {
		return joined + u"[p] [/p]";
	} else {
		return u"[p]" + joined + u"[/p]";
	}
}

// GemRB.GetPlayerStat wrapper that crosschecks skill availability
static long GetValidSkill(int pc, unsigned int stat)
{
	static AutoTable SkillsTable = LoadTable("thiefscl", true);
	std::map<unsigned int, std::string> SkillStatNames = {
		{ IE_PICKPOCKET, "PICK_POCKETS" }, { IE_LOCKPICKING, "OPEN_LOCKS" }, { IE_TRAPS, "FIND_TRAPS" },
		{ IE_STEALTH, "STEALTH" }, { IE_HIDEINSHADOWS, "HIDE_IN_SHADOWS" }, { IE_DETECTILLUSIONS, "DETECT_ILLUSION" },
		{ IE_SETTRAPS, "SET_TRAPS" }
	};
	if (GameCheck::IsBG2OrEE()) {
		SkillStatNames[IE_STEALTH] = "MOVE_SILENTLY";
	}

	const long val = GemRB::GetPlayerStat(pc, stat);
	if (val < 0) {
		return 0;
	}

	// some kits like dark moon monks enable more skills than the base class
	// but kits may also be missing from the table, so check the class too
	if (!SkillsTable) throw std::runtime_error("GetValidSkill: no thiefscl table");
	const std::string className = GUICommon::GetClassRowName(pc);
	const std::string kitName = GUICommon::GetKitRowName(pc);
	const long classSkill = TableInt(SkillsTable, SkillStatNames.at(stat), className);
	const long kitSkill = TableInt(SkillsTable, SkillStatNames.at(stat), kitName);
	if (kitSkill + classSkill == 0) {
		return 0;
	}

	return val;
}

static long GA(int pc, unsigned int stat, int col)
{
	return GemRB::GetAbilityBonus(int(stat), col, GemRB::GetPlayerStat(pc, stat));
}

String GetAbilityBonuses(int pc)
{
	Stats stats;
	std::array<int, 11> names = { 10315, 10332, 10336, 10337, 10338, 10339, 10340, 10341, 10342, 10343, 10347 };
	if (GameCheck::IsPST()) {
		names = { 4228, 4229, 4230, 4231, 4232, 4233, 4234, 4235, 4236, 4237, 4240 };
	}

	// 10315 Ability bonuses
	stats.push_back(Stat::Ref(names[0]));

	const int value = GemRB::GetPlayerStat(pc, IE_STR);
	const int ex = GemRB::GetPlayerStat(pc, IE_STREXTRA);
	// odd pst values for tohit and damage: the tables are fine and is what we currently display
	// the original displayed the base THAC0 above and all the damage and tohit bonuses here
	// we maintain consistency here and rather display saner values above
	// 10332 to hit
	stats.push_back(Stat::T(names[1], long(GemRB::GetAbilityBonus(IE_STR, 0, value, ex)), 'p'));
	// 10336 damage
	stats.push_back(Stat::T(names[2], long(GemRB::GetAbilityBonus(IE_STR, 1, value, ex)), 'p'));
	// 10337 open doors (bend bars lift gates)
	stats.push_back(Stat::T(names[3], long(GemRB::GetAbilityBonus(IE_STR, 2, value, ex)), '0'));
	// 10338 weight allowance
	stats.push_back(Stat::T(names[4], long(GemRB::GetAbilityBonus(IE_STR, 3, value, ex)), '0'));
	// 10339 AC
	stats.push_back(Stat::T(names[5], GA(pc, IE_DEX, 2), '0'));
	// 10340 Missile adjustment
	stats.push_back(Stat::T(names[6], GA(pc, IE_DEX, 1), 'p'));
	if (!GameCheck::IsPST()) {
		// 10341 Reaction adjustment
		stats.push_back(Stat::T(names[7], GA(pc, IE_DEX, 0), 'p'));
	}

	// 10342 CON HP Bonus/Level
	// dual-classed chars get no bonus while the primary class is inactive
	// and the new class' bonus afterwards
	// single- and multi-classed chars are straightforward - the highest class bonus counts
	if (GUICommon::IsWarrior(pc)) {
		stats.push_back(Stat::T(names[8], GA(pc, IE_CON, 1), 'p'));
	} else {
		stats.push_back(Stat::T(names[8], GA(pc, IE_CON, 0), 'p'));
	}

	if (!GameCheck::IsPST()) {
		// 10343 Chance To Learn spell
		if (GemRB::GetMemorizableSpellsCount(pc, IE_SPELL_TYPE_WIZARD, 0, false) > 0) {
			stats.push_back(Stat::T(names[9], GA(pc, IE_INT, 0), '%'));
		}
	}

	// 10347 Reaction
	// FIXME: What value did it display in pst - doesn't match
	if (GameCheck::IsPST()) {
		stats.push_back(Stat::T(names[10], GA(pc, IE_REPUTATION, 0), 'p'));
	} else {
		stats.push_back(Stat::T(names[10], GA(pc, IE_REPUTATION, 0), '0'));
	}

	stats.push_back(Stat::Text(u"\n"));
	return TypeSetStats(stats, pc);
}

String GetBonusSpells(int pc)
{
	Stats stats;
	// 10344 Bonus Priest spells
	if (GemRB::GetMemorizableSpellsCount(pc, IE_SPELL_TYPE_PRIEST, 0, false) == 0) {
		return TypeSetStats(stats, pc);
	}

	if (!GameCheck::IsPST()) { // the title is always displayed in pst
		stats.push_back(Stat::Ref(10344));
	}

	for (int level = 0; level < 7; level++) {
		GemRB::SetToken("SPELLLEVEL", ToString(level + 1));
		// get the bonus spell count
		const long base = GemRB::GetMemorizableSpellsCount(pc, IE_SPELL_TYPE_PRIEST, level, false);
		const long count = GemRB::GetMemorizableSpellsCount(pc, IE_SPELL_TYPE_PRIEST, level);
		const long bonus = count - base;
		if (bonus) {
			if (GameCheck::IsPST()) {
				stats.push_back(Stat::T(4239, bonus, 'p'));
			} else {
				stats.push_back(Stat::T(GemRB::GetString(ieStrRef(10345)), bonus, 'p'));
			}
		}
	}

	stats.push_back(Stat::Text(u"\n"));
	return TypeSetStats(stats, pc);
}

static unsigned int BioStrRefSlot()
{
	if (GameCheck::IsBG2OrEE() || GameCheck::IsBG1()) {
		return 74;
	}
	return 63;
}

static String GetProtagonistBiography(int pc)
{
	AutoTable BioTable = LoadTable("bios");
	static const int racestrings[] = { 15895, 15891, 15892, 15890, 15893, 15894 };

	const std::string ClassName = GUICommon::GetClassRowName(pc);
	String bio = TableRef(BioTable, ClassName, "BIO");
	const int race = GemRB::GetPlayerStat(pc, IE_RACE);
	if (race <= 6) {
		bio += u"\n\n" + GemRB::GetString(ieStrRef(racestrings[race - 1]));
	}
	return bio;
}

void OpenBiographyWindow()
{
	Window* BiographyWindow = GemRB::LoadWindow(12, "GUIREC");

	Control* TextArea = GetControl(BiographyWindow, 0);
	const int pc = GemRB::GameGetSelectedPCSingle();
	if (GameCheck::IsBG1() && GemRB::GetPlayerName(pc, 2) == u"none") {
		SetText(TextArea, GetProtagonistBiography(pc));
	} else {
		SetText(TextArea, GemRB::GetPlayerString(pc, BioStrRefSlot()));
	}

	// Done
	Button* button = GetControl<Button>(BiographyWindow, 2);
	SetText(button, ieStrRef(11973));
	OnPress(button, [BiographyWindow](Control*) { BiographyWindow->Close(); });

	BiographyWindow->DisplayModal(Window::ModalShadow::Gray);
}

}

// ---- GUIREC.py ----
namespace GUIREC {

using GUIRECCommon::Stat;
using GUIRECCommon::Stats;
using GUIRECCommon::TypeSetStats;

static Window* InformationWindow = nullptr;
static Window* KitInfoWindow = nullptr;
static std::optional<int> LastPC;

static String GetStatOverview(int pc, std::array<int, 3> LevelDiff = { 0, 0, 0 });
static void OpenInformationWindow();
static void OpenKitInfoWindow();
static void OpenRecReformPartyWindow();

static void UpdateActorDescription(Window* Window)
{
	const int pc = GemRB::GameGetSelectedPCSingle();
	GUICommon::UpdateMageSchool(pc);
	Control* Text = GetControl(Window, 45);
	SetText(Text, GetStatOverview(pc));
}

static void InitRecordsWindow(Window* Window)
{
	// dual class
	Button* button = GetControl<Button>(Window, 0);
	SetText(button, ieStrRef(7174));
	OnPress(button, [](Control*) { RunPending("DualClass", "DualClassWindow"); });

	// levelup
	button = GetControl<Button>(Window, 37);
	SetText(button, ieStrRef(7175));
	OnPress(button, [](Control*) { RunPending("LevelUp", "OpenLevelUpWindow"); });

	// information
	button = GetControl<Button>(Window, 1);
	SetText(button, ieStrRef(11946));
	OnPress(button, [](Control*) { OpenInformationWindow(); });

	// reform party
	button = GetControl<Button>(Window, 51);
	SetText(button, ieStrRef(16559));
	OnPress(button, [](Control*) { OpenRecReformPartyWindow(); });

	// customize
	button = GetControl<Button>(Window, 50);
	SetText(button, ieStrRef(10645));
	OnPress(button, [](Control*) { GUIRECCommon::OpenCustomizeWindow(); });

	// export
	button = GetControl<Button>(Window, 36);
	SetText(button, ieStrRef(13956));
	OnPress(button, [](Control*) { GUIRECCommon::OpenExportWindow(); });

	// help, info textarea
	Control* Text = GetControl(Window, 45);
	SetColor(Text, ColorWhitish, TA_COLOR_INITIALS);
	UpdateActorDescription(Window);
	LastPC = GemRB::GameGetSelectedPCSingle();

	// kit info
	if (GameCheck::IsBG2OrEE()) {
		button = GetControl<Button>(Window, 52);
		SetText(button, ieStrRef(61265));
		OnPress(button, [](Control*) { OpenKitInfoWindow(); });
	}
}

//don't allow exporting polymorphed or dead characters
static bool Exportable(int pc)
{
	if (!(GemRB::GetPlayerStat(pc, IE_MC_FLAGS) & MC_EXPORTABLE)) return false;
	if (GemRB::GetPlayerStat(pc, IE_POLYMORPHED)) return false;
	if (GemRB::GetPlayerStat(pc, IE_STATE_ID) & STATE_DEAD) return false;
	return true;
}

static Color GetStatColor(int pc, unsigned int stat)
{
	const int a = GemRB::GetPlayerStat(pc, stat);
	const int b = GemRB::GetPlayerStat(pc, stat, true);
	if (a == b) {
		return Color(255, 255, 255, 0xff);
	}
	if (a < b) {
		return Color(255, 255, 0, 0xff);
	}
	return Color(0, 255, 0, 0xff);
}

static void UpdateRecordsWindow(Window* Window)
{
	// exportable
	const int pc = GemRB::GameGetSelectedPCSingle();
	Button* button = GetControl<Button>(Window, 36);
	if (Exportable(pc)) {
		SetState(button, IE_GUI_BUTTON_ENABLED);
	} else {
		SetState(button, IE_GUI_BUTTON_DISABLED);
	}

	// dual-classable
	button = GetControl<Button>(Window, 0);
	if (GUICommon::CanDualClass(pc)) {
		SetState(button, IE_GUI_BUTTON_ENABLED);
	} else {
		SetState(button, IE_GUI_BUTTON_DISABLED);
	}

	// levelup
	button = GetControl<Button>(Window, 37);
	if (LUCommon::CanLevelUp(pc)) {
		SetState(button, IE_GUI_BUTTON_ENABLED);
	} else {
		SetState(button, IE_GUI_BUTTON_DISABLED);
	}

	// name
	SetText(GetControl(Window, 0x1000000e), GemRB::GetPlayerName(pc, 0));

	// portrait
	button = GetControl<Button>(Window, 2);
	SetFlags(button, IE_GUI_BUTTON_NO_IMAGE | IE_GUI_BUTTON_PICTURE, BitOp::SET);
	SetState(button, IE_GUI_BUTTON_LOCKED);
	Holder<Sprite2D> pic = GemRB::GetPlayerPortrait(pc, 0);

	if (GameCheck::IsBG2OrEE() && !GameCheck::IsBG2Demo()) {
		SetPicture(button, pic, "NOPORTMD");
	} else {
		SetPicture(button, pic, "NOPORTLG");
	}

	// armorclass
	GUICommon::DisplayAC(pc, Window, 0x10000028);

	// hp now
	Control* label = GetControl(Window, 0x10000029);
	SetText(label, ToString(GemRB::GetPlayerStat(pc, IE_HITPOINTS)));
	SetTooltip(label, ieStrRef(17184));

	// hp max
	label = GetControl(Window, 0x1000002a);
	SetText(label, ToString(GemRB::GetPlayerStat(pc, IE_MAXHITPOINTS)));
	SetTooltip(label, ieStrRef(17378));

	// stats
	const int istr = GemRB::GetPlayerStat(pc, IE_STR);
	const int sstrx = GemRB::GetPlayerStat(pc, IE_STREXTRA);
	const Color cstr = GetStatColor(pc, IE_STR);
	String sstr;
	if (sstrx > 0 && istr == 18) {
		sstr = FromASCII(std::format("{}/{:02d}", istr, sstrx % 100));
	} else {
		sstr = ToString(istr);
	}

	auto setStat = [Window](ScriptingId id, const String& text, const Color& color) {
		Control* l = GetControl(Window, id);
		SetText(l, text);
		SetColor(l, color);
	};
	setStat(0x1000002f, sstr, cstr);
	setStat(0x10000009, ToString(GemRB::GetPlayerStat(pc, IE_DEX)), GetStatColor(pc, IE_DEX));
	setStat(0x1000000a, ToString(GemRB::GetPlayerStat(pc, IE_CON)), GetStatColor(pc, IE_CON));
	setStat(0x1000000b, ToString(GemRB::GetPlayerStat(pc, IE_INT)), GetStatColor(pc, IE_INT));
	setStat(0x1000000c, ToString(GemRB::GetPlayerStat(pc, IE_WIS)), GetStatColor(pc, IE_WIS));
	setStat(0x1000000d, ToString(GemRB::GetPlayerStat(pc, IE_CHR)), GetStatColor(pc, IE_CHR));

	// class
	SetText(GetControl(Window, 0x10000030), GUICommon::GetActorClassTitle(pc));

	// race
	SetText(GetControl(Window, 0x1000000f), TableRef(CommonTables::Races, GUICommon::GetRaceRowName(pc), "NAME"));

	// alignment
	const TableMgr::index_t alignRow = CommonTables::Aligns->FindTableValue(3, long(GemRB::GetPlayerStat(pc, IE_ALIGNMENT)));
	SetText(GetControl(Window, 0x10000010), TableRef(CommonTables::Aligns, alignRow, TableMgr::index_t(0)));

	// gender
	label = GetControl(Window, 0x10000011);
	if (GemRB::GetPlayerStat(pc, IE_SEX) == 1) {
		SetText(label, ieStrRef(7198));
	} else {
		SetText(label, ieStrRef(7199));
	}

	if (LastPC != pc) {
		LastPC = pc;
		UpdateActorDescription(Window);
	}

	//TODO: making window visible/shaded depending on the pc's state
}

static GUICommonWindows::TopWinLoader& ToggleLoader()
{
	static GUICommonWindows::TopWinLoader loader = GUICommonWindows::CreateTopWinLoader(2, "GUIREC", GUICommonWindows::ToggleWindow, InitRecordsWindow, UpdateRecordsWindow, true);
	return loader;
}

static GUICommonWindows::TopWinLoader& OpenLoader()
{
	static GUICommonWindows::TopWinLoader loader = GUICommonWindows::CreateTopWinLoader(2, "GUIREC", GUICommonWindows::OpenWindowOnce, InitRecordsWindow, UpdateRecordsWindow, true);
	return loader;
}

Window* ToggleRecordsWindow(Control* btn)
{
	return ToggleLoader()(btn);
}

Window* OpenRecordsWindow(Control* btn)
{
	return OpenLoader()(btn);
}

//original returns to game before continuing...
static void OpenRecReformPartyWindow()
{
	ToggleRecordsWindow(nullptr);
	RunPending("PartyReform", "OpenReformPartyWindow");
}

static long GS(int pc, unsigned int stat)
{
	return GemRB::GetPlayerStat(pc, stat);
}

static String GetReputation(long repvalue)
{
	AutoTable table = LoadTable("reptxt");
	if (repvalue > 20) {
		repvalue = 20;
	}
	const String txt = TableRef(table, TableMgr::index_t(repvalue), TableMgr::index_t(0));
	return txt + u" (" + ToString(repvalue) + u")";
}

// the column name of a class's MIXED title in kitlist or clastext
static String KitMixed(const std::string& row)
{
	return TableRef(CommonTables::KitList, row, "MIXED");
}

static String ClassMixed(const std::string& row)
{
	return TableRef(CommonTables::ClassText, row, "MIXED");
}

static String GetClassTitles(int pc, const std::array<int, 3>& LevelDiff)
{
	// class levels
	// 16480 <CLASS>: Level <LEVEL>
	// Experience: <EXPERIENCE>
	// Next Level: <NEXTLEVEL>
	Stats stats;
	// collecting tokens for stat overview
	String ClassTitle = GUICommon::GetActorClassTitle(pc);
	GemRB::SetToken("CLASS", ClassTitle);
	std::string Class = GUICommon::GetClassRowName(pc);
	const GUICommon::DualInfo Dual = GUICommon::IsDualClassedDetailed(pc);
	const std::array<int, 4> Multi = GUICommon::IsMultiClassed(pc, true);
	const long XP = GemRB::GetPlayerStat(pc, IE_XP);
	const long LevelDrain = GS(pc, IE_LEVELDRAIN);

	if (GS(pc, IE_STATE_ID) & STATE_DEAD) {
		stats.push_back(Stat::T(11829, 1L, 'c')); // DEAD
		stats.push_back(Stat::Text(u"\n"));
	}

	if (Multi[0] > 1) { // we're multiclassed
		Log(LogLevel::Message, "GUIScript", "\tMulticlassed");
		const std::array<long, 3> Levels = { GemRB::GetPlayerStat(pc, IE_LEVEL), GemRB::GetPlayerStat(pc, IE_LEVEL2), GemRB::GetPlayerStat(pc, IE_LEVEL3) };

		stats.push_back(Stat::T(19721, 1L, 'c'));
		for (int i = 0; i < Multi[0]; i++) {
			Class = GUICommon::GetClassRowNameByClass(Multi[i + 1]);
			// level 1 npc mod kits some multiclasses
			const int Kit = GUICommon::GetKitIndex(pc);
			const long KitClass = TableInt(CommonTables::KitList, std::to_string(Kit), "CLASS");
			if (Kit && KitClass == Multi[i + 1]) {
				ClassTitle = KitMixed(std::to_string(Kit));
			} else {
				ClassTitle = ClassMixed(Class);
			}
			GemRB::SetToken("CLASS", ClassTitle);
			GemRB::SetToken("LEVEL", ToString(Levels[i] + LevelDiff[i] - FloorDiv(LevelDrain, long(Multi[0]))));
			GemRB::SetToken("EXPERIENCE", ToString(FloorDiv(XP, long(Multi[0]))));
			if (LevelDrain) {
				stats.push_back(Stat::T(GemRB::GetString(ieStrRef(19720)), 1L, 'd'));
				stats.push_back(Stat::T(GemRB::GetString(ieStrRef(57435)), 1L, 'd')); // LEVEL DRAINED
			} else {
				GemRB::SetToken("NEXTLEVEL", ToString(LUCommon::GetNextLevelExp(int(Levels[i] + LevelDiff[i]), Class)));
				stats.push_back(Stat::T(GemRB::GetString(ieStrRef(16480)), String(), 'd'));
			}
			stats.push_back(Stat::Text(u"\n"));
			Log(LogLevel::Message, "GUIScript", "\t\tClass (Level): {} ({})", Class, Levels[i]);
		}
	} else if (Dual.status > 0) { // dual classed; first show the new class
		Log(LogLevel::Message, "GUIScript", "\tDual classed");
		stats.push_back(Stat::T(19722, 1L, 'c'));

		std::array<long, 3> Levels = { GemRB::GetPlayerStat(pc, IE_LEVEL), GemRB::GetPlayerStat(pc, IE_LEVEL2), GemRB::GetPlayerStat(pc, IE_LEVEL3) };

		// the levels are stored in the class order (eg. FIGHTER_MAGE)
		// the current active class does not matter!
		if (GUICommon::IsDualSwap(pc)) {
			Levels = { Levels[1], Levels[0], Levels[2] };
		}

		Levels[0] += LevelDiff[0];

		Class = Dual.second;
		const std::string kitRow = std::to_string(Dual.kitIndex);
		if (Dual.status == 3) {
			ClassTitle = KitMixed(kitRow);
		} else {
			ClassTitle = ClassMixed(Class);
		}
		GemRB::SetToken("CLASS", ClassTitle);
		GemRB::SetToken("LEVEL", ToString(Levels[0] - LevelDrain));
		const long XP2 = GemRB::GetPlayerStat(pc, IE_XP);
		GemRB::SetToken("EXPERIENCE", ToString(XP2));
		if (LevelDrain) {
			stats.push_back(Stat::T(GemRB::GetString(ieStrRef(19720)), 1L, 'd'));
			stats.push_back(Stat::T(GemRB::GetString(ieStrRef(57435)), 1L, 'd')); // LEVEL DRAINED
		} else {
			GemRB::SetToken("NEXTLEVEL", ToString(LUCommon::GetNextLevelExp(int(Levels[0]), Class)));
			stats.push_back(Stat::T(GemRB::GetString(ieStrRef(16480)), String(), 'd'));
		}
		stats.push_back(Stat::Text(u"\n"));

		// the first class (shown second)
		if (Dual.status == 1) {
			ClassTitle = KitMixed(kitRow);
		} else {
			Class = Dual.first;
			ClassTitle = ClassMixed(Class);
		}
		GemRB::SetToken("CLASS", ClassTitle);
		GemRB::SetToken("LEVEL", ToString(Levels[1]));

		// the xp table contains only classes, so we have to use the base class for kits
		// the first class' XP is discarded and set to the minimum level
		// requirement, so if you don't dual class right after a levelup,
		// the game would eat some of your XP
		const String XP1 = FromASCII(CommonTables::NextLevel->QueryField(Dual.first, std::to_string(Levels[1])));
		GemRB::SetToken("EXPERIENCE", XP1);

		// inactive until the new class SURPASSES the former
		if (Levels[0] <= Levels[1]) {
			// inactive
			stats.push_back(Stat::T(19719, 1L, 'c'));
		} else {
			stats.push_back(Stat::T(19720, 1L, 'c'));
		}
		stats.push_back(Stat::Text(u"\n"));
	} else { // single classed
		Log(LogLevel::Message, "GUIScript", "\tSingle classed");
		const long Level = GemRB::GetPlayerStat(pc, IE_LEVEL) + LevelDiff[0];
		GemRB::SetToken("LEVEL", ToString(Level - LevelDrain));
		GemRB::SetToken("EXPERIENCE", ToString(XP));
		if (LevelDrain) {
			stats.push_back(Stat::T(19720, 1L, 'c'));
			stats.push_back(Stat::T(57435, 1L, 'c')); // LEVEL DRAINED
		} else {
			GemRB::SetToken("NEXTLEVEL", ToString(LUCommon::GetNextLevelExp(int(Level), Class)));
			stats.push_back(Stat::T(16480, 1L, 'c'));
		}
		stats.push_back(Stat::Text(u"\n"));
		Log(LogLevel::Message, "GUIScript", "\t\tClass (Level): {} ({})", Class, Level);
	}
	return TypeSetStats(stats, pc);
}

static String GetEffectIcons(int pc, const std::array<int, 3>& LevelDiff)
{
	AutoTable StateTable = LoadTable("statdesc");
	Stats stats;

	// effect icons
	// but don't display them in levelup stat view
	if (LevelDiff[0] + LevelDiff[1] + LevelDiff[2] == 0) {
		const std::string effects = GemRB::GetPlayerStates(pc);
		for (const char ch : effects) {
			const int c = uint8_t(ch);
			const long tmp = TableInt(StateTable, std::to_string(c - 66), "DESCRIPTION");
			stats.push_back(Stat::T(int(tmp), long(c), 'a'));
		}
	}
	return TypeSetStats(stats, pc);
}

static String GetProficiencies(int pc, const GemRB::CombatDetails& cdet)
{
	Stats stats;
	const auto& tohit = cdet.ToHitStats;

	//proficiencies
	stats.push_back(Stat::T(8442, 1L, 'c'));

	// look ma, I can use both hands

	if (GameCheck::IsBG2OrEE()) {
		stats.push_back(Stat::T(61932, long(tohit.Base), '0'));
		if (GemRB::IsDualWielding(pc)) {
			stats.push_back(Stat::T(56911, long(tohit.Total), '0')); // main
			const auto offhand = GemRB::GetCombatDetails(pc, 1);
			// Python indexes the offhand dict; an empty one raises, as here
			if (!offhand) throw std::runtime_error("GetProficiencies: no offhand combat details");
			stats.push_back(Stat::T(56910, long(offhand->ToHitStats.Total), '0')); // offhand
		} else {
			stats.push_back(Stat::T(9457, long(tohit.Total), '0'));
		}
	} else {
		stats.push_back(Stat::T(9457, ToString(tohit.Base) + u" (" + ToString(tohit.Total) + u")", '0'));
	}

	const int tmp = cdet.APR;
	String tmp2 = ToString(tmp / 2);
	if (tmp & 1) {
		tmp2 += u"[+int=" + ToString(189) + u"]"; //must use one higher than the frame count
	} else {
		tmp2 += u" "; // add some trailing padding to ensure display in bg2
	}

	stats.push_back(Stat::T(9458, tmp2, 0));
	return TypeSetStats(stats, pc);
}

static String GetLore(int pc)
{
	Stats stats;
	long lore = GemRB::GetPlayerStat(pc, IE_LORE);
	if (lore < 0) {
		lore = 0;
	}
	stats.push_back(Stat::T(9459, lore, '0'));
	return TypeSetStats(stats, pc);
}

static String GetMagicResistance(int pc)
{
	Stats stats;

	if (GameCheck::IsBG1() || GameCheck::IsIWD1()) {
		stats.push_back(Stat::T(19224, GS(pc, IE_RESISTMAGIC), 0));
	}
	return TypeSetStats(stats, pc);
}

static String GetPartyReputation(int pc)
{
	Stats stats;
	// party's reputation
	const String reptxt = GetReputation(FloorDiv(long(GemRB::GameGetReputation()), 10L));
	stats.push_back(Stat::T(9465, reptxt, 0));
	return TypeSetStats(stats, pc);
}

static String GetSkills(int pc)
{
	using GUIRECCommon::GetValidSkill;
	Stats stats;
	stats.push_back(Stat::T(9460, GetValidSkill(pc, IE_LOCKPICKING), 0));
	stats.push_back(Stat::T(9462, GetValidSkill(pc, IE_TRAPS), 0));
	stats.push_back(Stat::T(9463, GetValidSkill(pc, IE_PICKPOCKET), 0));
	stats.push_back(Stat::T(9461, GetValidSkill(pc, IE_STEALTH), 0));
	const long HatedRace = GS(pc, IE_HATEDRACE);
	if (HatedRace) {
		AutoTable HateTable = LoadTable("haterace");
		const TableMgr::index_t Racist = HateTable->FindTableValue(1, HatedRace);
		if (Racist != TableMgr::npos) {
			stats.push_back(Stat::T(15982, TableRef(HateTable, Racist, TableMgr::index_t(0)), 0));
		}
	}

	// these skills were new in bg2
	if (GameCheck::IsBG2OrEE() || GameCheck::IsIWD1()) {
		stats.push_back(Stat::T(34120, GetValidSkill(pc, IE_HIDEINSHADOWS), 0));
		stats.push_back(Stat::T(34121, GetValidSkill(pc, IE_DETECTILLUSIONS), 0));
		stats.push_back(Stat::T(34122, GetValidSkill(pc, IE_SETTRAPS), 0));
	}
	stats.push_back(Stat::T(12128, GS(pc, IE_BACKSTABDAMAGEMULTIPLIER), 'x'));
	stats.push_back(Stat::T(12126, GS(pc, IE_TURNUNDEADLEVEL), 0));

	// the original ignored layhands.2da, hardcoding the values and display
	// the table has only a class entry, not kits
	// the values are handled by the spell, but there is an unused stat too
	if (Spellbook::HasSpell(pc, IE_SPELL_TYPE_INNATE, 0, "SPCL211") >= 0) {
		stats.push_back(Stat::T(12127, GS(pc, IE_LAYONHANDSAMOUNT), 0));
	}
	return TypeSetStats(stats, pc);
}

static String GetActiveAIscript(int pc)
{
	//script
	Stats stats;
	const std::optional<ResRef> aiscript = GemRB::GetPlayerScript(pc);
	std::optional<String> text;
	if (aiscript) text = FromASCII(aiscript->c_str());
	stats.push_back(Stat::T(2078, text, 0));
	stats.push_back(Stat::Text(u"\n"));
	return TypeSetStats(stats, pc);
}

static String GetSavingThrows(int pc)
{
	Stats stats;
	// 17379 Saving throws
	stats.push_back(Stat::Ref(17379));
	// 17380 Paralyze/Poison/Death
	stats.push_back(Stat::T(17380, long(IE_SAVEVSDEATH), 's'));
	// 17381 Rod/Staff/Wand
	stats.push_back(Stat::T(17381, long(IE_SAVEVSWANDS), 's'));
	// 17382 Petrify/Polymorph
	stats.push_back(Stat::T(17382, long(IE_SAVEVSPOLY), 's'));
	// 17383 Breath weapon
	stats.push_back(Stat::T(17383, long(IE_SAVEVSBREATH), 's'));
	// 17384 Spells
	stats.push_back(Stat::T(17384, long(IE_SAVEVSSPELL), 's'));
	stats.push_back(Stat::Text(u"\n\n"));
	return TypeSetStats(stats, pc);
}

static String GetWeaponProficiencies(int pc)
{
	Stats stats;
	// 9466 Weapon proficiencies
	stats.push_back(Stat::Ref(9466));
	AutoTable table = LoadTable("weapprof");
	const TableMgr::index_t RowCount = table->GetRowCount();
	// the first 7 profs are foobared (bg1 style)
	TableMgr::index_t offset = 0;
	if (GameCheck::IsBG2OrEE()) {
		offset = 8;
	}
	for (TableMgr::index_t i = offset; i < RowCount; i++) {
		long text;
		// iwd has separate field for capitalised strings
		if (GameCheck::IsIWD1()) {
			text = TableInt(table, i, TableMgr::index_t(3));
		} else {
			text = TableInt(table, i, TableMgr::index_t(1));
		}
		long stat = TableInt(table, i, TableMgr::index_t(0));
		if (GameCheck::IsBG1()) {
			stat = stat + IE_PROFICIENCYBASTARDSWORD;
		}
		stats.push_back(Stat::T(int(text), GS(pc, unsigned(stat)) & 0x07, '+'));
	}
	stats.push_back(Stat::Text(u"\n"));
	return TypeSetStats(stats, pc);
}

static String GetACBonuses(int pc)
{
	Stats stats;
	// 11766 AC Bonuses
	stats.push_back(Stat::Ref(11766));
	// 11770 AC vs. Crushing
	stats.push_back(Stat::T(11770, GS(pc, IE_ACCRUSHINGMOD), 'p'));
	// 11767 AC vs. Missile
	stats.push_back(Stat::T(11767, GS(pc, IE_ACMISSILEMOD), 'p'));
	// 11769 AC vs. Piercing
	stats.push_back(Stat::T(11769, GS(pc, IE_ACPIERCINGMOD), 'p'));
	// 11768 AC vs. Slashing
	stats.push_back(Stat::T(11768, GS(pc, IE_ACSLASHINGMOD), 'p'));
	stats.push_back(Stat::Text(u"\n"));
	return TypeSetStats(stats, pc);
}

static String GetResistances(int pc)
{
	Stats stats;
	// only bg2 displayed all the resistances, but it is useful information
	// Resistances
	if (GameCheck::IsBG2OrEE()) {
		stats.push_back(Stat::Ref(32204));
	} else if (!GameCheck::IsBG1()) {
		stats.push_back(Stat::Ref(15544));
	}
	// 32213 Normal Fire
	// 32222 Magic Fire
	// 32214 Normal Cold
	// 32223 Magic Cold
	if (GameCheck::IsBG2OrEE()) {
		stats.push_back(Stat::T(32213, GS(pc, IE_RESISTFIRE), '%'));
		stats.push_back(Stat::T(32222, GS(pc, IE_RESISTMAGICFIRE), '%'));
		stats.push_back(Stat::T(32214, GS(pc, IE_RESISTCOLD), '%'));
		stats.push_back(Stat::T(32223, GS(pc, IE_RESISTMAGICCOLD), '%'));
	} else if (GameCheck::IsBG1()) {
		stats.push_back(Stat::T(14012, GS(pc, IE_RESISTFIRE), '%'));
		stats.push_back(Stat::T(14077, GS(pc, IE_RESISTMAGICFIRE), '%'));
		stats.push_back(Stat::T(14014, GS(pc, IE_RESISTCOLD), '%'));
		stats.push_back(Stat::T(14078, GS(pc, IE_RESISTMAGICCOLD), '%'));
	} else {
		stats.push_back(Stat::T(15545, GS(pc, IE_RESISTFIRE), '%'));
		stats.push_back(Stat::T(15579, GS(pc, IE_RESISTMAGICFIRE), '%'));
		stats.push_back(Stat::T(15546, GS(pc, IE_RESISTCOLD), '%'));
		stats.push_back(Stat::T(15580, GS(pc, IE_RESISTMAGICCOLD), '%'));
	}
	// 32220 Electricity
	if (GameCheck::IsBG1() || GameCheck::IsIWD1()) {
		stats.push_back(Stat::T(14013, GS(pc, IE_RESISTELECTRICITY), '%'));
	} else {
		stats.push_back(Stat::T(32220, GS(pc, IE_RESISTELECTRICITY), '%'));
	}
	// 32221 Acid
	if (GameCheck::IsBG1() || GameCheck::IsIWD1()) {
		stats.push_back(Stat::T(14015, GS(pc, IE_RESISTACID), '%'));
	} else {
		stats.push_back(Stat::T(32221, GS(pc, IE_RESISTACID), '%'));
	}
	if (GameCheck::IsBG2OrEE()) {
		// Magic (others show it higher up)
		stats.push_back(Stat::T(62146, GS(pc, IE_RESISTMAGIC), '%'));
	}
	// Magic Damage
	if (GameCheck::IsIWD2()) {
		stats.push_back(Stat::T(40319, GS(pc, IE_MAGICDAMAGERESISTANCE), '%'));
	} else { // bg2
		stats.push_back(Stat::T(32233, GS(pc, IE_MAGICDAMAGERESISTANCE), '%'));
	}
	// Missile
	stats.push_back(Stat::T(11767, GS(pc, IE_RESISTMISSILE), '%'));
	// Slashing
	stats.push_back(Stat::T(11768, GS(pc, IE_RESISTSLASHING), '%'));
	// Piercing
	stats.push_back(Stat::T(11769, GS(pc, IE_RESISTPIERCING), '%'));
	// Crushing
	stats.push_back(Stat::T(11770, GS(pc, IE_RESISTCRUSHING), '%'));
	// Poison
	stats.push_back(Stat::T(14017, GS(pc, IE_RESISTPOISON), '%'));
	stats.push_back(Stat::Text(u"\n"));

	return TypeSetStats(stats, pc);
}

static String GetWeaponStyleBonuses(int pc, const GemRB::CombatDetails& cdet)
{
	Stats stats;
	if (GameCheck::IsBG2OrEE()) {
		// Weapon Style bonuses
		stats.push_back(Stat::Ref(32131));
		const int wstyle = cdet.Style; // equipped weapon style + 1000 * proficiency level
		const int profcount = wstyle / 1000;
		if (profcount) {
			static const std::map<int, std::string> wStyles = {
				{ IE_PROFICIENCY2WEAPON, "TWOWEAPON" }, { IE_PROFICIENCY2HANDED, "TWOHANDED" },
				{ IE_PROFICIENCYSINGLEWEAPON, "SINGLEWEAPON" }, { IE_PROFICIENCYSWORDANDSHIELD, "SWORDANDSHIELD" }
			};
			static const std::map<std::string, int> bonusrefs = {
				{ "THAC0_RIGHT", 56911 }, { "THAC0_LEFT", 56910 }, { "DAMAGE_RIGHT", 10336 }, { "DAMAGE_LEFT", 10336 },
				{ "CRITICALROLL", 32140 }, { "SPEED", 32141 }, { "AC_BASE", 10339 }, { "AC_MISSILE", 10340 }
			};
			AutoTable WStyleTable = LoadTable("stylbonu", true);
			for (TableMgr::index_t col = 0; col < WStyleTable->GetColumnCount(); col++) {
				const std::string& colName = WStyleTable->GetColumnName(col);
				const int stat = cdet.Style % 1000;
				const long value = TableInt(WStyleTable, std::format("{}-{}", wStyles.at(stat), profcount), colName);
				stats.push_back(Stat::T(bonusrefs.at(colName), value, 0));
			}
		}
		stats.push_back(Stat::Text(u"\n"));
	}
	return TypeSetStats(stats, pc);
}

// Basic full stat printout function for record sheet
// LevelDiff is used only from the level up code and holds the level
// difference for each class
static String GetStatOverview(int pc, std::array<int, 3> LevelDiff)
{
	const std::optional<GemRB::CombatDetails> cdet = GemRB::GetCombatDetails(pc, 0);

	String outputtext = GetClassTitles(pc, LevelDiff);
	outputtext += GetEffectIcons(pc, LevelDiff);
	if (cdet) {
		outputtext += GetProficiencies(pc, *cdet);
	}
	outputtext += GetLore(pc);
	outputtext += GetMagicResistance(pc);
	outputtext += GetPartyReputation(pc);
	outputtext += GetSkills(pc);
	outputtext += GetActiveAIscript(pc);
	outputtext += GetSavingThrows(pc);
	outputtext += GetWeaponProficiencies(pc);
	outputtext += GetACBonuses(pc);
	outputtext += GUIRECCommon::GetAbilityBonuses(pc);
	outputtext += GUIRECCommon::GetBonusSpells(pc);
	outputtext += GetResistances(pc);
	if (cdet) {
		outputtext += GetWeaponStyleBonuses(pc, *cdet);
	}

	return outputtext;
}

static String Percent(ieDword part, ieDword total)
{
	if (total != 0) {
		return ToString(long((part * 100.0) / total)) + u"%";
	}
	return u"0%";
}

static void OpenInformationWindow()
{
	Window* Window = InformationWindow = GemRB::LoadWindow(4, "GUIREC");

	// Biography
	Button* button = GetControl<Button>(Window, 26);
	SetText(button, ieStrRef(18003));
	OnPress(button, [](Control*) { GUIRECCommon::OpenBiographyWindow(); });

	// Done
	button = GetControl<Button>(Window, 24);
	SetText(button, ieStrRef(11973));
	OnPress(button, [Window](Control*) { Window->Close(); });
	MakeEscape(button);

	ieDword TotalPartyExp = 0;
	ieDword ChapterPartyExp = 0;
	ieDword TotalPartyKills = 0;
	ieDword ChapterCount = 0;
	for (int i = 1; i < GemRB::GetPartySize() + 1; i++) {
		const auto stat = GemRB::GetPCStats(i);
		if (!stat) throw std::runtime_error("OpenInformationWindow: no PC stats");
		TotalPartyExp = TotalPartyExp + stat->KillsTotalXP;
		ChapterPartyExp = ChapterPartyExp + stat->KillsChapterXP;
		TotalPartyKills = TotalPartyKills + stat->KillsTotalCount;
		ChapterCount = ChapterCount + stat->KillsChapterCount;
	}

	// These are used to get the stats
	const int pc = GemRB::GameGetSelectedPCSingle();
	const auto stat = GemRB::GetPCStats(pc);
	if (!stat) throw std::runtime_error("OpenInformationWindow: no PC stats");

	SetText(GetControl(Window, 0x10000000), GemRB::GetPlayerName(pc, 1));
	// class
	SetText(GetControl(Window, 0x10000018), GUICommon::GetActorClassTitle(pc));

	//most powerful vanquished
	//we need getstring, so -1 will translate to empty string
	SetText(GetControl(Window, 0x10000005), GemRB::GetString(stat->BestKilledName));

	SetText(GetControl(Window, 0x10000006), GUICommon::SetCurrentDateTokens(*stat));

	//favourite spell
	SetText(GetControl(Window, 0x10000007), stat->FavouriteSpell);

	//favourite weapon
	//actually it is 10479 <WEAPONNAME>, but weaponname is translated to
	//the real weapon name (which we should set using SetToken)
	//there are other strings like bow+wname/xbow+wname/sling+wname
	//are they used?
	SetText(GetControl(Window, 0x10000008), stat->FavouriteWeapon);

	//total party xp
	SetText(GetControl(Window, 0x10000013), Percent(stat->KillsTotalXP, TotalPartyExp));
	// chapter party xp
	SetText(GetControl(Window, 0x1000000f), Percent(stat->KillsChapterXP, ChapterPartyExp));
	// total kills
	SetText(GetControl(Window, 0x10000014), Percent(stat->KillsTotalCount, TotalPartyKills));
	// chapter kills
	SetText(GetControl(Window, 0x10000010), Percent(stat->KillsChapterCount, ChapterCount));

	SetText(GetControl(Window, 0x10000011), ToString(stat->KillsChapterXP));
	SetText(GetControl(Window, 0x10000015), ToString(stat->KillsTotalXP));

	//count of kills in chapter/game
	SetText(GetControl(Window, 0x10000012), ToString(stat->KillsChapterCount));
	SetText(GetControl(Window, 0x10000016), ToString(stat->KillsTotalCount));

	Window->DisplayModal(Window::ModalShadow::Gray);
}

static void KitDonePress()
{
	if (KitInfoWindow) {
		KitInfoWindow->Close();
	}
}

static void OpenKitInfoWindow()
{
	KitInfoWindow = GemRB::LoadWindow(24, "GUIREC");

	//back button (setting first, to be less error prone)
	Button* DoneButton = GetControl<Button>(KitInfoWindow, 2);
	SetText(DoneButton, ieStrRef(11973));
	OnPress(DoneButton, [](Control*) { KitDonePress(); });

	//kit or class description
	Control* TextArea = GetControl(KitInfoWindow, 0);

	const int pc = GemRB::GameGetSelectedPCSingle();
	const std::string ClassName = GUICommon::GetClassRowName(pc);
	const int Multi = GUICommon::HasMultiClassBits(pc);
	const GUICommon::DualInfo Dual = GUICommon::IsDualClassedDetailed(pc);
	String text;
	if (Multi && Dual.status == 0) { // true multi class
		text = TableRef(CommonTables::ClassText, ClassName, "DESCSTR");
	} else {
		const int KitIndex = GUICommon::GetKitIndex(pc);

		if (Dual.status) { // dual class
			const std::string kitRow = std::to_string(Dual.kitIndex);
			// first (previous) kit or class of the dual class
			if (Dual.status == 1) {
				text = TableRef(CommonTables::KitList, kitRow, "HELP");
			} else {
				text = TableRef(CommonTables::ClassText, Dual.first, "DESCSTR");
			}

			text += u"\n\n";
			if (Dual.status == 3) {
				text += TableRef(CommonTables::KitList, kitRow, "HELP");
			} else {
				text += TableRef(CommonTables::ClassText, Dual.second, "DESCSTR");
			}

		} else { // ordinary class or kit
			if (KitIndex) {
				text = TableRef(CommonTables::KitList, TableMgr::index_t(KitIndex), TableMgr::index_t(3));
			} else {
				text = TableRef(CommonTables::ClassText, ClassName, "DESCSTR");
			}
		}
	}

	SetText(TextArea, text);

	KitInfoWindow->DisplayModal(Window::ModalShadow::Gray);
}

}
}
