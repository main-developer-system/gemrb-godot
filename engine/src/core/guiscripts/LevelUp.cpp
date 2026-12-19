// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/LevelUp.py (the level-up window and what it saves) and
// bg2/LUHLASelection.py (Throne of Bhaal's high-level abilities). The choice pages inside
// the window and the statistics are in LevelUpChoices.cpp. Actor.py is only printed there.
#include "CharGen.h"
#include "GUIDefines.h"

#include "Button.h"
#include "Label.h"
#include "Log.h"
#include "SClassID.h"
#include "ScrollBar.h"
#include "Spellbook.h"
#include "TextArea.h"
#include "ie_stats.h"

#include <algorithm>
#include <array>
#include <numeric>
#include <stdexcept>

namespace ie::gs {

using namespace GUIClasses;

constexpr ScriptingId LABEL = 0x10000000;

static bool IsBG2Window()
{
	return GameCheck::IsBG2() || GameCheck::IsAnyEE();
}

static int Stat(int pc, unsigned int stat, bool base = false)
{
	return GemRB::GetPlayerStat(pc, stat, base);
}

static std::string SkillCell(const std::string& className, const char* column)
{
	return Cell::Str(CommonTables::ClassSkills, className, column);
}

// ---- LUCommon.py: the level targets ----
namespace LUCommon {

// the next level the PC will attain based on current XP
Levels GetNextLevels(int actor, const std::vector<int>& Classes)
{
	Levels Level = { 0, 0, 0 };

	// Used only for TNO, all other games divide XP/Number of classes
	static constexpr std::array<unsigned int, 3> XPStat = { IE_XP, IE_XP_MAGE, IE_XP_THIEF };
	const bool TNO = GUICommon::IsNamelessOne(actor);

	// Dual class character only care about the first class
	// However the inactive class is needed to handle reactivation
	size_t NumClasses;
	if (GUICommon::IsDualClassed(actor)) {
		NumClasses = 1;
		Level[1] = Stat(actor, GUICommon::IsDualSwap(actor) ? IE_LEVEL : IE_LEVEL2);
	} else if (TNO) {
		// no guaranteed class-getting order
		NumClasses = 3;
	} else {
		NumClasses = size_t(std::count_if(Classes.begin(), Classes.end(), [](int c) { return c > 0; }));
	}

	for (size_t i = 0; i < NumClasses; i++) {
		// TNO is the only character in all games that tracks individual XP stats
		// In all other cases, XP cut exactly by number of classes
		const int XP = TNO ? Stat(actor, XPStat[i]) : Stat(actor, IE_XP) / int(NumClasses);
		Level[i] = GetNextLevelFromExp(XP, Classes.at(i));
	}
	return Level;
}

// the number of new levels based on current levels
Levels GetLevelDiff(int actor, const Levels& Level)
{
	// Dual Swap: since dual class characters are based on mc combinations
	// the level stat used by the 'new' class must be the one that
	// matches the multiclass combo. EG a Fighter that duals to a Mage
	// will now advance the IE_LEVEL2 stat since he will be FIGHTER_MAGE
	std::array<unsigned int, 3> LevelStat = { IE_LEVEL, IE_LEVEL2, IE_LEVEL3 };
	if (GUICommon::IsDualSwap(actor)) std::swap(LevelStat[0], LevelStat[1]);

	Levels LevelDiff = { 0, 0, 0 };
	for (size_t i = 0; i < Level.size(); i++) {
		LevelDiff[i] = std::max(0, Level[i] - Stat(actor, LevelStat[i]));
	}
	return LevelDiff;
}

}

// ---- LUHLASelection.py ----
namespace LUHLASelection {

struct Ability {
	std::string Ref; // GA_ or AP_, then the spell
	bool Learnable = false;
	int Memorized = 0;
	std::string PreReq;
	std::string Excluded;
	bool Picked = false; // HLANewAbilities
};

static WindowRef HLAWindow;
static std::vector<Ability> Abilities; // all the classes' abilities
static int HLACount = 0; // selections left
static int pc = 0;
static int NumClasses = 0;
static std::vector<int> Classes;
static std::vector<int> Level;

static ResRef SpellOf(const std::string& ref)
{
	return ref.size() > 3 ? ResRef(ref.substr(3)) : ResRef();
}

static Button* DoneButton()
{
	return GetControl<Button>(HLAWindow.Get(), GameCheck::IsBG2EE() ? 42 : 28);
}

static Control* Description()
{
	return GetControl(HLAWindow.Get(), GameCheck::IsBG2EE() ? 41 : 26);
}

static int FirstShown()
{
	return int(GemRB::GetVar("HLATopIndex")) * 5;
}

static void ShowPointsLeft()
{
	SetText(GetControl(HLAWindow.Get(), LABEL + 0x18), ToText(HLACount));
}

static int CountHLA(const std::string& ref)
{
	return GemRB::CountEffects(pc, "HLA", -1, -1, SpellOf(ref));
}

// Updates Abilities with all the choosable class HLAs.
static void GetHLAs()
{
	const int Kit = GUICommon::GetKitIndex(pc);
	const bool IsDual = GUICommon::IsDualClassed(pc);
	const int Alignment = Stat(pc, IE_ALIGNMENT);
	int MaxHLACount = 0;
	Abilities.clear();

	// the HLA table lookup table
	AutoTable AbbrTable = Cell::Load("luabbr");

	for (int i = 0; i < NumClasses; i++) {
		const int CurrentLevel = Level.at(size_t(i));
		std::string ClassName = GUICommon::GetClassRowNameByClass(Classes.at(size_t(i)));
		const std::string KitName = GUICommon::GetKitRowName(pc, NumClasses == 1 && !IsDual, Kit);
		if (KitName != ClassName) { // kitted single-class
			ClassName = KitName;
		}
		AutoTable ClassTable = Cell::Load("lu" + Cell::Str(AbbrTable, ClassName, "ABBREV"));

		// save all our HLAs from this class
		const int rows = int(ClassTable->GetRowCount());
		for (int j = 0; j < rows; j++) {
			Ability hla;
			hla.Ref = Cell::Str(ClassTable, j, 0);
			// make sure we have an ability here
			if (hla.Ref == "*") break;
			hla.Memorized = CountHLA(hla.Ref);
			hla.PreReq = Cell::Str(ClassTable, j, 6);
			hla.Excluded = Cell::Str(ClassTable, j, 7);

			// make sure we fall within the min and max parameters
			const bool inRange = Cell::Int(ClassTable, j, 3) <= CurrentLevel && Cell::Int(ClassTable, j, 4) >= CurrentLevel;
			if (inRange) {
				// see if we're alignment restricted: don't even save what we can never get
				const std::string Align = Cell::Str(ClassTable, j, 8);
				if (Align == "ALL_EVIL" && Alignment < 6) continue;
				if (Align == "ALL_GOOD" && Alignment > 2) continue;

				// not past the number of times memorizable, not excluded by one we have,
				// and with its prerequisite
				hla.Learnable = hla.Memorized < Cell::Int(ClassTable, j, 5) && (hla.Excluded == "*" || CountHLA(hla.Excluded) <= 0) && (hla.PreReq == "*" || CountHLA(hla.PreReq) > 0);
				if (hla.Learnable) MaxHLACount++;
			}
			Abilities.push_back(std::move(hla));
		}
	}

	// make sure we don't get stuck with HLAs we can't apply
	if (MaxHLACount < HLACount) {
		HLACount = MaxHLACount;
		GemRB::SetVar("HLACount", ieDword(HLACount));
	}
}

// Enables, disables, or highlights the given button.
static void MarkButton(int i, bool select)
{
	int state = IE_GUI_BUTTON_LOCKED; // can't learn
	if (select) {
		state = IE_GUI_BUTTON_SELECTED;
	} else if (Abilities[size_t(i)].Learnable) {
		state = IE_GUI_BUTTON_ENABLED;
	}
	// we have to use the index on the actual grid
	SetState(GetControl<Button>(HLAWindow.Get(), ScriptingId(i - FirstShown())), state);
}

// Marks all of the selected abilities.
static void ShowSelectedAbilities()
{
	const int top = FirstShown();
	for (int i = top; i < std::min(top + 25, int(Abilities.size())); i++) {
		// GemRB reaches for the 25th button even when the window has none
		if (!GetControl(HLAWindow.Get(), ScriptingId(i - top))) break;
		MarkButton(i, Abilities[size_t(i)].Picked);
	}
}

// Rechecks the HLA prerequisites on the index on the fly.
static void RecheckPrereqs(size_t index)
{
	const std::string Ref = Abilities[index].Ref;
	const int Memorized = Abilities[index].Memorized;
	auto Have = [](const std::string& ref, bool have) {
		return std::any_of(Abilities.begin(), Abilities.end(), [&](const Ability& a) { return a.Ref == ref && (a.Memorized > 0) == have; });
	};

	for (size_t i = 0; i < Abilities.size(); i++) {
		// we don't need to check the index
		// this also fixes the assassination bug (it is excluded by itself)
		if (i == index) continue;
		Ability& hla = Abilities[i];

		// check for exclusions first
		if (hla.Excluded == Ref) {
			if (Memorized > 0) { // can't learn it
				hla.Learnable = false;
			} else if (hla.PreReq == "*" || Have(hla.PreReq, true)) {
				hla.Learnable = true;
			}
		}

		// check for prereqs
		if (hla.PreReq == Ref) {
			if (Memorized <= 0) { // prereqs not met
				hla.Learnable = false;
			} else if (hla.Excluded == "*" || Have(hla.Excluded, false)) {
				hla.Learnable = true;
			}
		}
	}
}

static void SelectPress(Control* btn);

// Updates the HLA selections window.
static void ShowAbilities()
{
	Window* win = HLAWindow.Get();
	const int top = FirstShown();

	// we have a grid of 24+1 abilites
	for (int i = 0; i < 25; i++) {
		// break if we don't need extra 25th button
		if (Abilities.size() < 25 && i == 24) break;
		Button* button = GetControl<Button>(win, ScriptingId(i));
		if (i + top >= int(Abilities.size())) {
			SetDisabled(button, true);
			SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::SET);
			continue;
		}
		SetDisabled(button, false);
		SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::NAND);

		// fill in the button with the spell data
		const Ability& hla = Abilities[size_t(i + top)];
		const ResRef ref = SpellOf(hla.Ref);
		if (ref.IsEmpty()) continue;
		const auto spell = GemRB::GetSpell(ref);
		if (!spell) throw std::runtime_error("HLA spell not found: " + hla.Ref);
		SetTooltip(button, spell->SpellName);
		SetSpellIcon(button, ref, 1);
		SetVarAssoc(button, "ButtonPressed", Control::value_t(i));
		OnPress(button, SelectPress);
		SetSprites(button, "GUIBTBUT", 0, 0, 1, 2, 3);
		SetFlags(button, IE_GUI_BUTTON_PICTURE, BitOp::OR);

		// don't allow the selection of an un-learnable ability
		if (!hla.Learnable) {
			SetState(button, IE_GUI_BUTTON_LOCKED);
			// shade red
			SetBorder(button, 0, Color(200, 0, 0, 100), true, true);
		} else {
			SetState(button, IE_GUI_BUTTON_ENABLED);
			// unset any borders on this button or an un-learnable from last level
			// will still shade red even though it is clickable
			SetBorder(button, 0, Color());
		}
	}

	// show which spells are selected
	ShowSelectedAbilities();

	GemRB::SetToken("number", ToText(HLACount));
	SetText(Description(), ieStrRef(63817));
	ShowPointsLeft();
}

// Toggles the HLA and displays a description string.
static void SelectPress(Control*)
{
	const size_t i = size_t(int(GemRB::GetVar("ButtonPressed")) + FirstShown());
	Ability& hla = Abilities.at(i);

	// get the spell that's been pushed
	const auto spell = GemRB::GetSpell(SpellOf(hla.Ref));
	if (!spell) throw std::runtime_error("HLA spell not found: " + hla.Ref);
	SetText(Description(), spell->SpellDesc);

	// make sure we can learn the spell
	if (hla.Learnable) {
		if (hla.Picked) { // already picked -- unselecting
			// make we aren't the pre-req to another spell that is selected
			for (const Ability& other : Abilities) {
				if (other.PreReq == hla.Ref && other.Picked) {
					ShowSelectedAbilities(); // so our pre-req is still highlighted
					return;
				}
			}
			HLACount++;
			hla.Picked = false;
			hla.Memorized--; // internal counter
			SetDisabled(DoneButton(), true);
		} else { // selecting
			// we don't have any picks left
			if (HLACount == 0) {
				MarkButton(int(i), false);
				return;
			}
			// select the spell and change the done state if need be
			HLACount--;
			hla.Picked = true;
			hla.Memorized++; // increment internal counter
			if (HLACount == 0) SetDisabled(DoneButton(), false);
		}
		// recheck internal exclusions and prereqs
		RecheckPrereqs(i);
	}

	// show selected spells
	ShowAbilities();
	SetText(Description(), spell->SpellDesc);
}

// Saves the new HLAs and closes the HLA selection window.
static void DonePress(Control*)
{
	for (const Ability& hla : Abilities) {
		// see if we're going to learn this ability
		if (!hla.Picked) continue;

		// figure out the ability type
		const ResRef ref = SpellOf(hla.Ref);
		const std::string kind = hla.Ref.size() > 7 ? hla.Ref.substr(5, 2) : "";
		int type = IE_SPELL_TYPE_INNATE;
		int level = 0;
		if (kind == "PR" || kind == "WI") {
			type = kind == "PR" ? IE_SPELL_TYPE_PRIEST : IE_SPELL_TYPE_WIZARD;
			level = hla.Ref[7] - '0' - 1;
		}

		// do we need to apply or learn it?
		if (hla.Ref.starts_with("AP")) {
			GemRB::ApplySpell(pc, ref);
		} else if (hla.Ref.starts_with("GA")) {
			// learn it or memorize another one
			Spellbook::LearnSpell(pc, ref, type, level, 1, LS_MEMO);
		}

		// save the number of this HLA memorized
		GemRB::ApplyEffect(pc, "HLA", hla.Memorized, 0, ref);
	}

	HLAWindow.Close();

	// so redraw skills knows we're done
	GemRB::SetVar("HLACount", 0);
}

// Opens the HLA selection window.
static void OpenHLAWindow(int actor, int numclasses, const std::vector<int>& classes, const std::vector<int>& levels)
{
	pc = actor;
	NumClasses = numclasses;
	Classes = classes;
	Level = levels;
	HLACount = int(GemRB::GetVar("HLACount"));

	// we use the same window as sorcerer spell selection
	Window* win = GemRB::LoadWindow(8, "GUIREC");
	HLAWindow = win;
	GetHLAs();

	// change the title to ABILITIES
	SetText(GetControl(win, LABEL + 0x17), ieStrRef(63818));

	OnPress(DoneButton(), DonePress);
	SetText(DoneButton(), ieStrRef(11973));
	MakeDefault(DoneButton());
	SetDisabled(DoneButton(), HLACount != 0);

	// create a scrollbar if need-be
	GemRB::SetVar("HLATopIndex", 0);
	if (Abilities.size() >= 25) {
		// setup extra 25th HLA slot:
		if (!GetControl(win, 24)) CreateButton(win, 24, Region(231, 345, 42, 42));
		if (Abilities.size() > 25) {
			ScrollBar* sb = CreateScrollBar(win, 1000, Region(290, 142, 16, 252), "GUISCRCW");
			OnChange(sb, [](Control*) { ShowAbilities(); });
			// with enhanced GUI we have 5 rows of 5 abilities (the last one is 'the extra slot')
			const int count = (int(Abilities.size()) - 25 + 4) / 5 + 1;
			SetScrollVarAssoc(sb, "HLATopIndex", count, 0, count);
			win->SetEventProxy(sb);
		}
	}

	// draw our HLAs and show the window
	ShowAbilities();
	win->DisplayModal(Window::ModalShadow::Gray);
}

}

// ---- LevelUp.py ----
namespace LevelUp {

static WindowRef LevelUpWindow;
static bool ShowNews = false; // InfoCounter: what the info button shows next
static int NewProfPoints = 0;
static int NewSkillPoints = 0;
static std::vector<int> Level, LevelDiff;
static std::vector<int> Classes;
static int NumClasses = 0;
static bool DualSwap = false;
static bool IsDual = false;
static int pc = 0;

// old values (so we don't add too much)
static int OldHPMax = 0;
static std::array<int, 5> OldSaves {};
static int OldThaco = 0;
static int OldLore = 0;

// memorizable spells per level, before and after
struct SpellSlots {
	std::vector<int> Old, New;
	int Delta() const { return std::accumulate(New.begin(), New.end(), 0) - std::accumulate(Old.begin(), Old.end(), 0); }
	// one class' row of the table; GemRB overwrites what an earlier class gave
	void Read(const AutoTable& table, int from, int to, int extra = 0)
	{
		const int columns = std::min(int(table->GetColumnCount()), int(New.size()));
		auto Row = [&](std::vector<int>& slots, int level) {
			for (int j = 0; j < columns; j++) {
				slots[size_t(j)] = int(Cell::Int(table, std::to_string(level), std::to_string(j + 1)));
				// don't want specialist to get 1 in levels they should have 0
				if (slots[size_t(j)] > 0) slots[size_t(j)] += extra;
			}
		};
		Row(New, to);
		Row(Old, from);
	}
};
static SpellSlots Divine, Wizard;
static int DeltaDSpells = 0, DeltaWSpells = 0; // total new spells

static Button* DoneButton()
{
	return GetControl<Button>(LevelUpWindow.Get(), 0);
}

static String Line(int strref, int value)
{
	return GemRB::GetString(ieStrRef(strref)) + u": " + ToText(value) + u"\n";
}

// whether the new class has just passed the old one of a dual class
static bool Reactivated()
{
	return IsDual && Level[0] - LevelDiff[0] <= Level[1] && Level[0] > Level[1];
}

// Scan each class for new memorizable spells.
static void GetNewSpells(int Kit)
{
	// clear the globals, since we may get called multiple times with different classes
	Divine.Old.assign(7, 0);
	Divine.New.assign(7, 0);
	Wizard.Old.assign(9, 0);
	Wizard.New.assign(9, 0);
	DeltaDSpells = DeltaWSpells = 0;
	bool HaveCleric = false;

	for (size_t i = 0; i < Classes.size(); i++) {
		if (Classes[i] == 0) break;
		const std::string ClassName = GUICommon::GetClassRowNameByClass(Classes[i]);
		const int StartLevel = Level[i] - LevelDiff[i];
		const std::string DruidTable = SkillCell(ClassName, "DRUIDSPELL");
		const std::string ClericTable = SkillCell(ClassName, "CLERICSPELL");
		const std::string MageTable = SkillCell(ClassName, "MAGESPELL");

		if (MageTable != "*") {
			// we get 1 extra spell per level if we're a specialist
			const int Specialist = Cell::Int(CommonTables::KitList, Kit, 7) == 1 ? 1 : 0;
			Wizard.Read(Cell::Load(MageTable), StartLevel, Level[i], Specialist);
			DeltaWSpells = Wizard.Delta();
		} else if (ClericTable != "*") {
			HaveCleric = true;
			Divine.Read(Cell::Load(ClericTable), StartLevel, Level[i]);
			DeltaDSpells = Divine.Delta();
		} else if (DruidTable != "*" && !HaveCleric) {
			// clerics have precedence in multis (ranger/cleric)
			Divine.Read(Cell::Load(Spellbook::GetPriestSpellTable(DruidTable)), StartLevel, Level[i]);
			DeltaDSpells = Divine.Delta();
		}
	}
}

static void SaveNewSpells()
{
	// save our number of memorizable spells per level
	if (DeltaWSpells > 0) {
		for (size_t i = 0; i < Wizard.New.size(); i++) {
			if (Wizard.New[i] > 0) { // we have new spells, so update
				GemRB::SetMemorizableSpellsCount(pc, Wizard.New[i], IE_SPELL_TYPE_WIZARD, int(i));
			}
		}
	}

	// save our number of memorizable priest spells
	if (DeltaDSpells <= 0) return; // druids and clerics count

	for (int i = 0; i < int(Divine.New.size()); i++) {
		if (Divine.New[size_t(i)] > 0) {
			GemRB::SetMemorizableSpellsCount(pc, Divine.New[size_t(i)], IE_SPELL_TYPE_PRIEST, i);
		}

		// can we memorize spells of this level?
		// bonus spells don't count in determining if we can use this level
		if (GemRB::GetMemorizableSpellsCount(pc, IE_SPELL_TYPE_PRIEST, i, false) <= 0) continue;

		// learn all the spells we're given, but don't have, up to our given casting level
		for (int j = 0; j < NumClasses; j++) {
			const std::string ClassName = GUICommon::GetClassRowNameByClass(Classes[size_t(j)]);
			const std::string IsDruid = SkillCell(ClassName, "DRUIDSPELL");
			const std::string IsCleric = SkillCell(ClassName, "CLERICSPELL");
			// no divine spells (so mage/cleric multis don't screw up)
			if (IsCleric == "*" && IsDruid == "*") continue;
			Spellbook::LearnPriestSpells(pc, i + 1, Spellbook::GetClassFlag(IsCleric == "*" ? IsDruid : IsCleric));
		}
	}
}

// the "Level <LEVEL> Spells" lines, only for levels with new spells
static String SpellNews(int title, const SpellSlots& slots)
{
	String News = GemRB::GetString(ieStrRef(title)) + u"\n";
	for (size_t i = 0; i < slots.New.size(); i++) {
		const int gain = slots.New[i] - slots.Old[i];
		if (gain == 0) continue;
		GemRB::SetToken("LEVEL", ToText(long(i) + 1));
		News += Line(61269, gain);
	}
	return News + u"\n";
}

// Returns a string containing improvements gain on level up.
static String GetLevelUpNews()
{
	// display if our class has been reactivated
	String News = GemRB::GetString(ieStrRef(Reactivated() ? 5261 : 5259)) + u"\n\n";

	// 5271 - Additional weapon proficiencies
	if (NewProfPoints > 0) News += Line(5271, NewProfPoints) + u"\n";

	int LOHGain = 0;
	int BackstabMult = 0;
	for (int i = 0; i < NumClasses; i++) {
		const int cls = Classes[size_t(i)];
		const int level = Level[size_t(i)];

		// backstab
		// NOTE: Stalkers and assassins should get the correct mods at the correct levels based
		//	on AP_SPCL332 in their respective CLAB files.
		if (cls == 4 && Stat(pc, IE_BACKSTABDAMAGEMULTIPLIER, true) > 1) { // we have a thief who can backstab (2 at level 1)
			BackstabMult = int(Cell::Int(Cell::Load("BACKSTAB"), 0, level));
		}

		// lay on hands
		// inquisitors and undead hunters don't get lay on hands out the chute, whereas cavaliers
		// and unkitted paladins do; therefore, we check for the existence of lay on hands to ensure
		// the character should get the new value
		const std::string LOHName = SkillCell(GUICommon::GetClassRowNameByClass(cls), "LAYHANDS");
		if (LOHName != "*" && Spellbook::HasSpell(pc, IE_SPELL_TYPE_INNATE, 0, "SPCL211") >= 0) {
			AutoTable LOHTable = Cell::Load(LOHName);
			LOHGain = int(Cell::Int(LOHTable, 0, level) - Cell::Int(LOHTable, 0, level - LevelDiff[size_t(i)]));
		}
	}

	// saving throws: death, wand, polymorph, breath, spell
	static constexpr std::array<int, 5> SaveStrings = { 5277, 5278, 5279, 5282, 5292 };
	bool Changed = false;
	for (size_t i = 0; i < OldSaves.size(); i++) {
		const int CurrentSave = Stat(pc, unsigned(IE_SAVEVSDEATH + i), true);
		if (CurrentSave < OldSaves[i]) {
			News += Line(SaveStrings[i], OldSaves[i] - CurrentSave);
			Changed = true;
		}
	}
	if (Changed) News += u"\n";

	// 5305 - THAC0 Reduced by
	const int NewThaco = Stat(pc, IE_TOHIT, true);
	if (NewThaco < OldThaco) News += Line(5305, OldThaco - NewThaco) + u"\n";

	// new spell slots
	if (DeltaDSpells > 0) News += SpellNews(5373, Divine);
	if (DeltaWSpells > 0) News += SpellNews(5374, Wizard);

	// 5375 - Backstab Multiplier Increased by
	// this auto-updates... we just need to inform of the update
	const int BSGain = BackstabMult - Stat(pc, IE_BACKSTABDAMAGEMULTIPLIER, true);
	if (BSGain > 0) News += Line(5375, BSGain) + u"\n";

	// 5376 - Lay on Hands increased
	if (LOHGain > 0) News += Line(5376, LOHGain) + u"\n";

	// 5293 - HP increased by
	const int HPMax = Stat(pc, IE_MAXHITPOINTS, true);
	if (OldHPMax != HPMax) News += Line(5293, HPMax - OldHPMax);

	// 5377 - Lore Increased by
	const int NewLore = Stat(pc, IE_LORE, true);
	if (NewLore > OldLore) News += Line(5377, NewLore - OldLore) + u"\n";

	// 5378 - Additional Skill Points
	// ranger and bard skill(point) gain is not mentioned here in the original
	if (NewSkillPoints > 0) News += Line(5378, NewSkillPoints);

	return News;
}

static std::array<int, 3> Diffs()
{
	return { LevelDiff[0], LevelDiff[1], LevelDiff[2] };
}

// Alternates between overall and modified stats.
static void InfoPress(Control*)
{
	// call GetStatOverview with the new levels, so the future overview is shown
	SetText(GetControl(LevelUpWindow.Get(), 110), ShowNews ? GetLevelUpNews() : GUIREC::GetStatOverview(pc, Diffs()));
	ShowNews = !ShowNews;
}

// Hides the given skill label from view.
static void HideSkills(int i)
{
	Window* win = LevelUpWindow.Get();
	SetText(GetControl(win, LABEL + 32 + ScriptingId(i)), String());
	for (int id : { i * 2 + 17, i * 2 + 18 }) {
		Button* button = GetControl<Button>(win, ScriptingId(id));
		SetState(button, IE_GUI_BUTTON_DISABLED);
		SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::OR);
	}
	SetText(GetControl(win, LABEL + 43 + ScriptingId(i)), String());
}

// Called whenever a state changes, such as a proficiency or skill being added or taken away.
static void RedrawSkills()
{
	Window* win = LevelUpWindow.Get();
	if (!win) return;

	// we need to disable the HLA button if we don't have any HLAs left
	const int HLACount = int(GemRB::GetVar("HLACount"));
	if (IsBG2Window() && HLACount == 0) {
		SetState(GetControl<Button>(win, 126), IE_GUI_BUTTON_DISABLED);
	}

	// enable the done button if they've allocated all points
	// sorcerer spell selection (if applicable) comes after hitting the done button
	const bool done = GemRB::GetVar("ProfsPointsLeft") == 0 && GemRB::GetVar("SkillPointsLeft") == 0 && HLACount == 0;
	SetState(DoneButton(), done ? IE_GUI_BUTTON_ENABLED : IE_GUI_BUTTON_DISABLED);
}

// Opens the HLA selection window.
static void HLAPress(Control*)
{
	// we can turn the button off and temporarily set HLACount to 0
	// because there is no cancel button on the HLA window; therefore,
	// it's guaranteed to come back as 0
	const ieDword TmpCount = GemRB::GetVar("HLACount");
	GemRB::SetVar("HLACount", 0);
	RedrawSkills();
	GemRB::SetVar("HLACount", TmpCount);

	LUHLASelection::OpenHLAWindow(pc, NumClasses, Classes, Level);
}

// Raises the memorizable count of one spell level, never lowers it
static void RaiseSlots(int NumSpells, int type, int level)
{
	if (NumSpells > GemRB::GetMemorizableSpellsCount(pc, type, level, true)) {
		GemRB::SetMemorizableSpellsCount(pc, NumSpells, type, level);
	}
}

// Regains all abilities of the base dual-class: proficiencies, THAC0, saves, spells,
// and innate abilites, most notably.
static void ReactivateBaseClass()
{
	// the active class is always first and the base is second
	const std::string ClassName = GUICommon::GetClassRowNameByClass(Classes[1]);
	const int BaseLevel = Level[1];

	// force reinitialization of the actionbar by forcing the PCF to run
	const int ClassID = Stat(pc, IE_CLASS);
	GemRB::SetPlayerStat(pc, IE_CLASS, 0, false);
	GemRB::SetPlayerStat(pc, IE_CLASS, ClassID);

	// reactivate all our proficiencies
	AutoTable ProfsTable = Cell::Load("weapprof");
	const bool bg2 = GameCheck::IsBG2OrEE();
	// skip bg1 weapprof.2da proficiencies
	for (int i = bg2 ? 8 : 0; i < int(ProfsTable->GetRowCount()); i++) {
		unsigned int ProfID = unsigned(Cell::Int(ProfsTable, i, 0));
		if (GameCheck::IsBG1()) ProfID += IE_PROFICIENCYBASTARDSWORD;
		const int Value = Stat(pc, ProfID);
		const int OldProf = (Value & 0x38) >> 3;
		const int NewProf = Value & 0x07;
		if (OldProf <= NewProf) continue;
		const int Both = (OldProf << 3) | OldProf;
		if (bg2) {
			GemRB::ApplyEffect(pc, "Proficiency", Both, int(ProfID));
		} else {
			GemRB::SetPlayerStat(pc, ProfID, Both);
		}
	}

	// see if this thac0 is lower than our current thac0
	const long Thaco = Cell::Int(Cell::Load("THAC0"), Classes[1] - 1, BaseLevel - 1);
	if (Thaco < Stat(pc, IE_TOHIT, true)) GemRB::SetPlayerStat(pc, IE_TOHIT, Thaco);

	// see if all our saves are lower than our current saves
	AutoTable SavesTable = Cell::Load(Cell::Str(CommonTables::Classes, ClassName, "SAVE"));
	for (int i = 0; i < 5; i++) {
		const unsigned int stat = unsigned(IE_SAVEVSDEATH + i);
		const long Save = Cell::Int(SavesTable, i, BaseLevel - 1);
		if (Save < Stat(pc, stat, true)) GemRB::SetPlayerStat(pc, stat, Save);
	}

	// see if we're a caster
	const std::string DruidTable = SkillCell(ClassName, "DRUIDSPELL");
	const std::string ClericTable = SkillCell(ClassName, "CLERICSPELL");
	const std::string MageTable = SkillCell(ClassName, "MAGESPELL");
	if (MageTable != "*") { // casts mage spells
		// set up our memorizations
		AutoTable SpellTable = Cell::Load(MageTable);
		for (int i = 0; i < 9; i++) {
			// if we can cast more spells at this level (should be always), then update
			RaiseSlots(int(Cell::Int(SpellTable, BaseLevel - 1, i)), IE_SPELL_TYPE_WIZARD, i);
		}
	} else if (ClericTable != "*" || DruidTable != "*") { // casts priest spells
		// get the correct table and mask
		const bool cleric = ClericTable != "*";
		const int ClassMask = Spellbook::GetClassFlag(cleric ? ClericTable : DruidTable);
		AutoTable SpellTable = Cell::Load(cleric ? ClericTable : Spellbook::GetPriestSpellTable(DruidTable));

		// loop through each spell level
		for (int i = 0; i < 7; i++) {
			// update if we can cast more spells at this level
			const int NumSpells = int(Cell::Int(SpellTable, std::to_string(BaseLevel), std::to_string(i + 1)));
			if (!NumSpells) continue;
			RaiseSlots(NumSpells, IE_SPELL_TYPE_PRIEST, i);

			// also re-learn the spells if we have to
			// WARNING: this fixes the error whereby rangers dualed to clerics still got all druid spells
			//	they will now only get druid spells up to the level they could cast
			for (const ResRef& spell : Spellbook::GetLearnablePriestSpells(ClassMask, Stat(pc, IE_ALIGNMENT), i + 1)) {
				// only write it if we don't yet know it
				if (Spellbook::HasSpell(pc, IE_SPELL_TYPE_PRIEST, i, spell) < 0) GemRB::LearnSpell(pc, spell);
			}
		}
	}
}

// Updates the PC with the new choices and closes the window.
static void DonePress(Control*)
{
	LUProfsSelection::ProfsSave(pc);
	LUSkillsSelection::SkillsSave(pc);

	// level
	// swap the IE_LEVELs around if a backward dual
	GemRB::SetPlayerStat(pc, DualSwap ? IE_LEVEL2 : IE_LEVEL, Level[0]);
	GemRB::SetPlayerStat(pc, DualSwap ? IE_LEVEL : IE_LEVEL2, Level[1]);
	GemRB::SetPlayerStat(pc, IE_LEVEL3, Level[2]);

	SaveNewSpells();

	// hlas
	// level, xp and other stuff by the core?

	// 5261 - Regained abilities from inactive class
	if (Reactivated()) ReactivateBaseClass();

	LevelUpWindow.Close();
	PortraitWindow::UpdatePortraitWindow();
	GUIREC::UpdateActorDescription(GemRB::GetView<Window>("WIN_TOP"));
}

// how many high-level abilities the new levels bring; uses total levels
static int CountHLAs(const std::string& ClassName, bool IsMulti)
{
	AutoTable HLATable = Cell::Load("lunumab");
	int HLACount = 0;
	// we need to check each level against a multi value (this is kinda screwy)
	for (int i = 0; i < NumClasses; i++) {
		std::string MultiName = ClassName;
		if (IsMulti) {
			// get the row name for lookup ex. MULTI2FIGHTER, MULTI3THIEF
			MultiName = "MULTI" + std::to_string(NumClasses) + GUICommon::GetClassRowNameByClass(Classes[size_t(i)]);
		}

		// if we can't learn for this class, we can't learn at all
		const int FirstLevel = int(Cell::Int(HLATable, MultiName, "FIRST_LEVEL"));
		const int level = Level[size_t(i)];
		const int diff = LevelDiff[size_t(i)];
		if (level < FirstLevel) {
			HLACount = 0;
			break;
		}
		// count only from FirstLevel up
		HLACount += level - diff < FirstLevel ? level - FirstLevel + 1 : diff;
	}
	const int Rate = int(Cell::Int(HLATable, ClassName, "RATE"));
	if (Rate <= 0) throw std::runtime_error("lunumab has no RATE for " + ClassName);
	return HLACount / Rate;
}

// Sets up the level up window.
void OpenLevelUpWindow()
{
	CommonTables::Load();
	Window* win = GemRB::LoadWindow(3, "GUIREC");
	LevelUpWindow = win;
	ShowNews = false;

	if (IsBG2Window()) {
		Button* InfoButton = GetControl<Button>(win, 125);
		SetText(InfoButton, ieStrRef(13707));
		OnPress(InfoButton, InfoPress);
		// hide "Character Generation"
		DeleteControl(win, 0x1000007e);
	}

	SetText(DoneButton(), ieStrRef(11962));
	OnPress(DoneButton(), DonePress);
	SetState(DoneButton(), IE_GUI_BUTTON_DISABLED);
	MakeDefault(DoneButton());
	// also disable closing by ESC, so we don't stack upgrades
	MakeEscape(DoneButton());

	// name
	pc = GemRB::GameGetSelectedPCSingle();
	SetText(GetControl(win, LABEL + 90), GemRB::GetPlayerName(pc));

	// some current values
	OldHPMax = Stat(pc, IE_MAXHITPOINTS, true);
	OldThaco = Stat(pc, IE_TOHIT, true);
	OldLore = Stat(pc, IE_LORE, true);
	for (size_t i = 0; i < OldSaves.size(); i++) {
		OldSaves[i] = Stat(pc, unsigned(IE_SAVEVSDEATH + i), true);
	}

	// class
	SetText(GetControl(win, LABEL + 106), GUICommon::GetActorClassTitle(pc));
	const int Class = Stat(pc, IE_CLASS);
	std::string ClassName = GUICommon::GetClassRowNameByClass(Class);
	const int Kit = GUICommon::GetKitIndex(pc);

	// our multiclass variables
	const std::array<int, 4> Multi = GUICommon::IsMultiClassed(pc, true);
	const bool IsMulti = Multi[0] > 1;
	IsDual = false;
	DualSwap = false;
	if (IsMulti) {
		NumClasses = Multi[0]; // 2 or 3
		Classes = { Multi[1], Multi[2], Multi[3] };
	} else {
		// not multi, check dual; either dual or single only care about 1 class
		NumClasses = 1;
		const GUICommon::DualInfo Dual = GUICommon::IsDualClassedDetailed(pc);
		IsDual = Dual.status > 0;
		if (IsDual) { // resolve kits to classes (new class goes first)
			Classes = { int(Cell::Int(CommonTables::ClassText, Dual.second, "CLASSID")), int(Cell::Int(CommonTables::ClassText, Dual.first, "CLASSID")) };
			DualSwap = GUICommon::IsDualSwap(pc);
			// GemRB takes the new class id as a row index here, which names another class;
			// only the high-level abilities use the name
			ClassName = Dual.second;
		} else {
			Classes = { Class };
		}
	}

	// get the next target levels and difference between levels
	Level = LUCommon::GetNextLevels(pc, Classes);
	LevelDiff = LUCommon::GetLevelDiff(pc, Level);
	GetNewSpells(Kit);

	// the class abilities are handled by core

	// update our saves, thaco, hp and lore
	LUCommon::SetupSavingThrows(pc, Level);
	LUCommon::SetupThaco(pc, Level);
	LUCommon::SetupLore(pc, LevelDiff);
	LUCommon::SetupHP(pc, Level, LevelDiff);

	// we set up these labels so late, so they can show the new HP
	if (GameCheck::IsBG1() || GameCheck::IsIWD1()) {
		auto Show = [win](ScriptingId id, unsigned int stat, int tip) {
			Control* label = GetControl(win, id);
			SetText(label, ToText(Stat(pc, stat)));
			SetTooltip(label, ieStrRef(tip));
		};
		Show(0x10000057, IE_ARMORCLASS, 17183);
		Show(0x10000058, IE_HITPOINTS, 17184);
		Show(0x10000059, IE_MAXHITPOINTS, 17378);
	}

	// make sure SoA doesn't try to get the HLAs
	const int HLACount = GameCheck::HasTOB() ? CountHLAs(ClassName, IsMulti) : 0;
	GemRB::SetVar("HLACount", ieDword(HLACount));
	if (IsBG2Window()) {
		Button* HLAButton = GetControl<Button>(win, 126);
		if (HLACount) {
			SetText(HLAButton, ieStrRef(4954));
			OnPress(HLAButton, HLAPress);
		} else {
			SetFlags(HLAButton, IE_GUI_BUTTON_DISABLED, BitOp::OR);
		}
	}

	// setup our profs
	std::vector<int> Level1;
	for (size_t i = 0; i < Level.size(); i++) Level1.push_back(Level[i] - LevelDiff[i]);
	const bool bg2 = IsBG2Window();
	LUProfsSelection::SetupProfsWindow(pc, LUProfsSelection::LUPROFS_TYPE_LEVELUP, win, RedrawSkills, Level1, Level, 0, bg2, bg2 ? 8 : 0);
	NewProfPoints = int(GemRB::GetVar("ProfsPointsLeft"));

	// we autohide the skills and let SetupSkillsWindow show them if needbe
	for (int i = 0; i < 4; i++) HideSkills(i);
	LUSkillsSelection::SetupSkillsWindow(pc, LUSkillsSelection::LUSKILLS_TYPE_LEVELUP, win, RedrawSkills, Level1, Level, 0, bg2);
	NewSkillPoints = int(GemRB::GetVar("SkillPointsLeft"));

	if (bg2) {
		SetText(GetControl(win, 110), GetLevelUpNews());
	} else {
		SetText(GetControl(win, 42), GUIREC::GetStatOverview(pc, Diffs()));
	}

	RedrawSkills();
	win->DisplayModal(Window::ModalShadow::Gray);

	// if we have a sorcerer who can learn spells, we need to do spell selection
	for (int c = 0; c < NumClasses; c++) {
		const std::string Name = GUICommon::GetClassRowNameByClass(Classes[size_t(c)]);
		if (DeltaWSpells > 0 && Spellbook::HasSorcererBook(Name)) {
			LUSpellSelection::OpenSpellsWindow(pc, SkillCell(Name, "MAGESPELL"), Level[size_t(c)], LevelDiff[size_t(c)]);
		}
	}
}

}

}
