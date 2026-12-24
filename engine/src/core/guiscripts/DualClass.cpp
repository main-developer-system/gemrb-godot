// SPDX-FileCopyrightText: 2003, 2004 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/DualClass.py: a human's change to a second class, from the record
// screen: class, proficiencies, then the new class' thief skills or mage spells.
// GUICommon.RemoveClassAbilities is here too, since only this uses it.
#include "CharGen.h"
#include "GUIDefines.h"

#include "Button.h"
#include "Inventory.h"
#include "Label.h"
#include "Log.h"
#include "SClassID.h"
#include "Spellbook.h"
#include "TextArea.h"
#include "ie_stats.h"

#include <array>
#include <stdexcept>

namespace ie::gs {

using namespace GUIClasses;

constexpr ScriptingId LABEL = 0x10000000;

// ---- GUICommon.py ----
namespace GUICommon {

static void RemoveClassAbility(int pc, std::string ab)
{
	if (ab.empty() || ab == "****") return;

	// seems all SPINs act like GA_*
	if (ab.starts_with("SPIN")) ab = "GA_" + ab;

	// apply spell (AP_) or gain spell (GA_)?
	if (ab.starts_with("AP_")) {
		GemRB::RemoveEffects(pc, ResRef(ab.substr(3)));
	} else if (ab.starts_with("GA_")) {
		// TODO: get the correct counts to avoid removing an innate ability
		// given by more than one thing?
		// RemoveSpell will unmemorize them all too
		const int SpellIndex = Spellbook::HasSpell(pc, IE_SPELL_TYPE_INNATE, 0, ResRef(ab.substr(3)));
		if (SpellIndex >= 0) GemRB::RemoveSpell(pc, IE_SPELL_TYPE_INNATE, 0, SpellIndex);
	} else if (!ab.starts_with("FA_") && !ab.starts_with("FS_")) {
		Log(LogLevel::Error, "RemoveClassAbilities", "Unknown class ability (type): {}", ab);
	}
}

// remove all class abilities up to the given level
void RemoveClassAbilities(int pc, const std::string& table, int Level)
{
	AutoTable TmpTable = Cell::Load(table);

	// gotta stay positive
	if (Level < 0) return;

	// make sure we don't go out too far
	const int jMax = std::min(Level, int(TmpTable->GetColumnCount()));
	for (int i = 0; i < int(TmpTable->GetRowCount()); i++) {
		for (int j = 0; j < jMax; j++) {
			RemoveClassAbility(pc, Cell::Str(TmpTable, i, j));
		}
	}
}

}

// ---- DualClass.py ----
namespace DualClass {

static int pc = 0;
static std::string OldClassName;
static std::string OldKitName;
static std::string ClassName; // the new class
static int NewClassId = 0;
static bool NewMageSpells = false;
static int NewPriestMask = 0;
static AutoTable DualClassTable;
static std::vector<std::string> DCClasses; // what dualclas.2da can turn into

static WindowRef MainWindow, ClassWindow, ProfsWindow, SkillsWindow;
static int MainStep = 0; // 1 class, 2 skills, 3 done
static int DCClass = -1;

static void Enable(const WindowRef& window, ScriptingId id, bool on)
{
	SetState(GetControl<Button>(window.Get(), id), on ? IE_GUI_BUTTON_ENABLED : IE_GUI_BUTTON_DISABLED);
}

static Button* SetupButton(Window* win, ScriptingId id, int strref, void (*handler)(Control*), bool on)
{
	Button* button = GetControl<Button>(win, id);
	if (strref) SetText(button, ieStrRef(strref));
	OnPress(button, handler);
	SetState(button, on ? IE_GUI_BUTTON_ENABLED : IE_GUI_BUTTON_DISABLED);
	return button;
}

static void ShowMain()
{
	if (Window* win = MainWindow.Get()) win->DisplayModal(Window::ModalShadow::Gray);
}

// the main window's buttons
constexpr ScriptingId CANCEL = 1, DONE = 2, CLASS = 3, SKILLS = 4, BACK = 5;

// Dumps everything in the inventory that is now unusable.
static void DumpUnusableItems()
{
	static constexpr std::array<int, 12> SlotTypes = { SLOT_ARMOUR, SLOT_SHIELD, SLOT_HELM, SLOT_RING, SLOT_CLOAK, SLOT_BOOT, SLOT_AMULET, SLOT_GLOVE, SLOT_BELT, SLOT_ITEM, SLOT_WEAPON, SLOT_QUIVER };
	for (int stype : SlotTypes) {
		for (int slot : GemRB::GetSlots(pc, stype)) {
			const auto SlotType = GemRB::GetSlotType(slot, pc);
			const auto CREItem = GemRB::GetSlotItem(pc, slot);
			if (!CREItem || GemRB::CanUseItemType(SlotType.Type, CREItem->ItemResRef, pc)) continue;

			// move it to a free inventory slot by mimicking dragging
			const auto Item = GemRB::GetItem(CREItem->ItemResRef);
			if (!Item) continue;
			GemRB::DragItem(pc, slot, Item->ItemIcon);
			if (GemRB::DropDraggedItem(pc, -3) <= 0) { // ASI_FAILED
				// inventory was probably too full, drop to ground
				GemRB::DropDraggedItem(pc, -2);
			}
		}
	}
}

// Saves our dualclass changes and closes the window.
//
// This de-activates our old class and readjusts the basic actor stats, such as
// THAC0, spell casting, proficiencies, and so forth, to the new class.
static void MainDonePress(Control*)
{
	// save our proficiencies
	LUProfsSelection::ProfsSave(pc, LUProfsSelection::LUPROFS_TYPE_DUALCLASS);

	// remove old class abilities
	const int KitIndex = GUICommon::GetKitIndex(pc);
	std::string ABTable = KitIndex ? Cell::Str(CommonTables::KitList, std::to_string(KitIndex), "ABILITIES") : Cell::Str(CommonTables::ClassSkills, OldClassName, "ABILITIES");
	if (ABTable != "*" && GemRB::HasResource(ABTable, IE_2DA_CLASS_ID, true)) {
		GUICommon::RemoveClassAbilities(pc, ABTable, GemRB::GetPlayerStat(pc, IE_LEVEL));
	}

	// remove old class casting
	if (!NewMageSpells) {
		for (int i = 0; i < 9; i++) {
			GemRB::SetMemorizableSpellsCount(pc, 0, IE_SPELL_TYPE_WIZARD, i);
		}
	}
	Spellbook::RemoveKnownSpells(pc, IE_SPELL_TYPE_PRIEST, 1, 7, true);

	// apply our class abilities
	ABTable = Cell::Str(CommonTables::ClassSkills, ClassName, "ABILITIES");
	if (ABTable != "*" && GemRB::HasResource(ABTable, IE_2DA_CLASS_ID, true)) {
		GUICommon::AddClassAbilities(pc, ABTable);
	}

	// learn our new priest spells
	if (NewPriestMask) {
		Spellbook::LearnPriestSpells(pc, 1, NewPriestMask);
		GemRB::SetMemorizableSpellsCount(pc, 1, IE_SPELL_TYPE_PRIEST, 0);
	}

	// save our thief skills if we have them
	LUSkillsSelection::SkillsSave(pc);

	// NOTE: the ordering here is very deliberate, don't touch!
	// for the dc detection code to work in core, some level and mc bits info has to be there
	// 3 PCF functions (class, kit, level) all need more info
	// testcase: dualclassing and checking how the actionbar evolves

	// mark the actor as dualclassed
	const int OldMCFlags = GemRB::GetPlayerStat(pc, IE_MC_FLAGS, true);
	const long NewMCBit = Cell::Int(CommonTables::Classes, OldClassName, "MC_WAS_ID");
	GemRB::SetPlayerStat(pc, IE_MC_FLAGS, OldMCFlags | NewMCBit);

	// calculate new dc/mc class combo
	const int OldClassId = GemRB::GetPlayerStat(pc, IE_CLASS);
	const long MultiBits = (1L << (NewClassId - 1)) | (1L << (OldClassId - 1));
	const auto MultiRow = CommonTables::Classes->FindTableValue("MULTI", MultiBits);
	if (MultiRow == Table2DA::npos) throw std::runtime_error("No class combines " + OldClassName + " and " + ClassName);
	const std::string MultiName = CommonTables::Classes->GetRowName(MultiRow);
	const long MultClassId = Cell::Int(CommonTables::ClassText, MultiName, "CLASSID");

	// GUICommon.IsDualSwap with the classes to be: whether the old class comes first in the name
	const bool DualSwap = MultiName.substr(0, MultiName.find('_')) == OldClassName;

	// fake update our levels (no PCF), so the PCF can be ran later on correct values
	// core only looks at the level difference when determining dc class order
	const int Level1 = GemRB::GetPlayerStat(pc, IE_LEVEL);
	if (DualSwap) {
		GemRB::SetPlayerStat(pc, IE_LEVEL2, 0, false);
	} else {
		GemRB::SetPlayerStat(pc, IE_LEVEL2, Level1 - 1, false);
		GemRB::SetPlayerStat(pc, IE_LEVEL, 0, false);
	}

	// finally set the new class
	GemRB::SetPlayerStat(pc, IE_CLASS, MultClassId);

	// update our levels and xp
	if (DualSwap) {
		GemRB::SetPlayerStat(pc, IE_LEVEL2, 1);
	} else {
		GemRB::SetPlayerStat(pc, IE_LEVEL2, Level1, false);
		GemRB::SetPlayerStat(pc, IE_LEVEL, 1);
	}
	GemRB::SetPlayerStat(pc, IE_XP, 0);

	// END of order matters NOTE

	// new thac0
	GemRB::SetPlayerStat(pc, IE_TOHIT, Cell::Int(Cell::Load("THAC0"), NewClassId - 1, 0));

	// new saves
	AutoTable SavesTable = Cell::Load(Cell::Str(CommonTables::Classes, ClassName, "SAVE"));
	for (int i = 0; i < 5; i++) {
		GemRB::SetPlayerStat(pc, unsigned(IE_SAVEVSDEATH + i), Cell::Int(SavesTable, i, 0));
	}

	// dump any equipped items that are now unusable
	DumpUnusableItems();

	GUIREC::UpdateActorDescription(GemRB::GetView<Window>("WIN_TOP"));
	MainWindow.Close();
}

// Reverts all current changes and reverts back to the previous step.
static void StepBack()
{
	if (MainStep == 2) { // class selected, wait to choose skills
		// disable the skills button and re-enable the class button
		// the class will be reset when the class button is clicked
		Enable(MainWindow, SKILLS, false);
		Enable(MainWindow, CLASS, true);
		MainStep = 1;
	} else if (MainStep == 3) { // skills selected
		Enable(MainWindow, SKILLS, true);

		// un-learn our spells and skills
		// GemRB forgets only the first level, but a new mage may have picked from all nine
		if (NewMageSpells) Spellbook::RemoveKnownSpells(pc, IE_SPELL_TYPE_WIZARD, 1, 9, true);
		LUSkillsSelection::SkillsNullify();
		NewPriestMask = 0;
		NewMageSpells = false;

		// GemRB leaves Done on here, which would save a class without its choices
		Enable(MainWindow, DONE, false);
		MainStep = 2;
	}
}

static void MainBackPress(Control*)
{
	StepBack();
}

// Revert all changes and close the dual class window.
static void MainCancelPress(Control*)
{
	// simulate pressing the back button until we get back to the first step
	// to unset all things from the new class
	while (MainStep > 1) StepBack();
	MainWindow.Close();
}

// Determines if a given class can be dualed into.
static bool CanDualInto(size_t index)
{
	// make sure index isn't out of range
	if (index >= DCClasses.size()) return false;
	const std::string& target = DCClasses[index];

	// return 0 if we can't dual into the class
	// a kit without a row of its own counts as its class, as in CanDualClass; GemRB looks
	// only for the kit here, which would leave every button off
	const bool hasRow = DualClassTable->GetRowIndex(OldKitName) != Table2DA::npos;
	if (!Cell::Int(DualClassTable, hasRow ? OldKitName : OldClassName, target)) return false;

	// make sure we aren't restricted by alignment
	AutoTable AlignmentTable = Cell::Load("alignmnt");
	const auto Row = CommonTables::Aligns->FindTableValue(3, long(GemRB::GetPlayerStat(pc, IE_ALIGNMENT)));
	if (!Cell::Int(AlignmentTable, target, Cell::Str(CommonTables::Aligns, Row, 4))) return false;

	// make sure we have the minimum stats required for the next class
	static const std::map<std::string, unsigned int> Stats = {
		{ "STR", IE_STR }, { "DEX", IE_DEX }, { "CON", IE_CON }, { "INT", IE_INT }, { "WIS", IE_WIS }, { "CHR", IE_CHR }
	};
	AutoTable StatTable = Cell::Load("abdcdsrq");
	const auto ClassStatIndex = StatTable->GetRowIndex(target);
	for (int stat = 0; stat < 6; stat++) {
		const std::string name = StatTable->GetColumnName(Table2DA::index_t(stat));
		if (GemRB::GetPlayerStat(pc, Stats.at(name.substr(4))) < Cell::Int(StatTable, ClassStatIndex, stat)) return false;
	}

	// if we made it here, we can dual to the class
	return true;
}

// ---- the class window ----

// Updates the current class based on the button pressed.
static void ClassSelect(Control*)
{
	constexpr ScriptingId ClassDone = 8;

	// un-select the old button and save and select the new one
	if (DCClass >= 0) Enable(ClassWindow, ScriptingId(DCClass + 1), true);

	// if we clicked the same class twice, turn the done button off (toggled)
	const int picked = int(GemRB::GetVar("DCClass"));
	if (DCClass == picked) {
		Enable(ClassWindow, ClassDone, false);
		DCClass = -1;
		// don't need to worry about setting a new text area, as it would be the same
		return;
	}

	// save the new class, select it's button, and enable the done button
	DCClass = picked;
	SetState(GetControl<Button>(ClassWindow.Get(), ScriptingId(DCClass + 1)), IE_GUI_BUTTON_SELECTED);
	Enable(ClassWindow, ClassDone, true);

	// update the text are with the new string
	SetText(GetControl(ClassWindow.Get(), 9), ieStrRef(Cell::Int(CommonTables::ClassText, DCClasses.at(size_t(DCClass)), "DESCSTR")));
}

// Stores the selected class and moves to the next step.
static void ClassDonePress(Control*)
{
	// unload our class selection window
	ClassWindow.Close();
	ShowMain();

	// enable the skills button and disable the class selection button
	Enable(MainWindow, CLASS, false);
	Enable(MainWindow, SKILLS, true);

	// save the class
	ClassName = DCClasses.at(size_t(DCClass));
	NewClassId = int(Cell::Int(CommonTables::ClassText, ClassName, "CLASSID"));

	// set our step to 2 so that the back button knows where we are
	MainStep = 2;
}

// Unloads the class selection window without making any changes.
static void ClassBackPress(Control*)
{
	ClassWindow.Close();
	ShowMain();
}

// Opens the class selection window.
static void MainClassPress(Control*)
{
	// we default the class back down to -1
	DCClass = -1;
	GemRB::SetVar("DCClass", ieDword(-1));

	Window* win = GemRB::LoadWindow(6, "GUIREC");
	ClassWindow = win;

	// setup the class buttons
	for (size_t i = 0; i < 6 && i < DCClasses.size(); i++) {
		// get the button and associate it with the correct var
		Button* button = GetControl<Button>(win, ScriptingId(i + 1));
		OnPress(button, ClassSelect);
		SetVarAssoc(button, "DCClass", Control::value_t(i));
		SetText(button, ieStrRef(Cell::Int(CommonTables::ClassText, DCClasses[i], "LOWER")));

		// enable only if we can dual into the given class
		SetState(button, CanDualInto(i) ? IE_GUI_BUTTON_ENABLED : IE_GUI_BUTTON_DISABLED);
	}

	MakeDefault(SetupButton(win, 8, 11973, ClassDonePress, false));
	MakeEscape(SetupButton(win, 7, 15416, ClassBackPress, true));

	// setup the text area with default text
	SetText(GetControl(win, 9), ieStrRef(10949));
	win->DisplayModal(Window::ModalShadow::Gray);
}

// ---- the thief skills window ----

// Called whenever a skill is assigned or removed.
static void SkillsRedraw()
{
	// no points left? we can be done! :)
	if (SkillsWindow) Enable(SkillsWindow, 25, int(GemRB::GetVar("SkillPointsLeft")) <= 0);
}

// Reverts all changes to this points.
static void SkillsBackPress(Control*)
{
	SkillsWindow.Close();
	ShowMain();
	LUSkillsSelection::SkillsNullify();
	StepBack();
}

static void SkillsDonePress(Control*)
{
	SkillsWindow.Close();
}

// This will allow the selection of thief skills for appropriate classes, or
// auto-assign them for classes that receive skills based on level.
static void OpenSkillsWindow()
{
	Window* win = GemRB::LoadWindow(7, "GUIREC");
	SkillsWindow = win;
	LUSkillsSelection::SetupSkillsWindow(pc, LUSkillsSelection::LUSKILLS_TYPE_DUALCLASS, win, SkillsRedraw, { 0, 0, 0 }, { 1, 1, 1 }, NewClassId, GameCheck::IsBG2OrEE());

	// just go back if we can't assign skills
	if (!GemRB::GetVar("SkillPointsLeft")) {
		SkillsWindow.Close();
		return;
	}

	// setup the back and done buttons
	Control* BackButton = GetControl(win, 24);
	SetText(BackButton, ieStrRef(15416));
	MakeEscape(BackButton);
	OnPress(BackButton, SkillsBackPress);
	MakeDefault(SetupButton(win, 25, 11973, SkillsDonePress, false));

	// setup the default text area
	SetText(GetControl(win, 22), ieStrRef(17248));

	win->DisplayModal(Window::ModalShadow::Gray);
	SkillsRedraw();
}

// ---- the proficiency window ----

// Called whenever a proficiency is assigned or removed.
static void ProfsRedraw()
{
	if (ProfsWindow) Enable(ProfsWindow, 76, GemRB::GetVar("ProfsPointsLeft") == 0);
}

// Goes to the next applicable step.
// This is either skill selection, spell selection, or nothing.
static void ProfsDonePress(Control*)
{
	// check for mage spells and thief skills
	const std::string SpellTable = Cell::Str(CommonTables::ClassSkills, ClassName, "MAGESPELL");
	const std::string ClericTable = Cell::Str(CommonTables::ClassSkills, ClassName, "CLERICSPELL");
	const std::string DruidTable = Cell::Str(CommonTables::ClassSkills, ClassName, "DRUIDSPELL");
	if (SpellTable != "*") {
		LUSpellSelection::OpenSpellsWindow(pc, SpellTable, 1, 1, 0);
		GemRB::SetMemorizableSpellsCount(pc, int(Cell::Int(Cell::Load(SpellTable), 0, 0)), IE_SPELL_TYPE_WIZARD, 0);
		NewMageSpells = true;
	}

	if (ClericTable != "*" || DruidTable != "*") {
		const bool cleric = ClericTable != "*";
		const int flag = Spellbook::GetClassFlag(cleric ? ClericTable : DruidTable);
		AutoTable table = Cell::Load(cleric ? ClericTable : Spellbook::GetPriestSpellTable(DruidTable));
		// make sure we can cast spells at this level (paladins, rangers)
		if (table->GetRowName(0) == "1") NewPriestMask = flag;
	}

	// open the thieves selection window
	OpenSkillsWindow();

	// we can be done now
	Enable(MainWindow, DONE, true);

	// close out the profs window (don't assign yet!)
	ProfsWindow.Close();
}

static void ProfsCancelPress(Control*)
{
	// close out the profs window and go back a step
	ProfsWindow.Close();
	ShowMain();
	StepBack();
}

// Opens the proficiency selection window.
// Then follows the skills proficiency and spells windows, if required.
static void MainSkillsPress(Control*)
{
	// we're onto the next step
	Enable(MainWindow, SKILLS, false);
	MainStep = 3;

	// load up our window and set some basic variables
	Window* win = GemRB::LoadWindow(15, "GUIREC");
	ProfsWindow = win;
	const bool bg2 = GameCheck::IsBG2OrEE();
	LUProfsSelection::SetupProfsWindow(pc, LUProfsSelection::LUPROFS_TYPE_DUALCLASS, win, ProfsRedraw, { 0, 0, 0 }, { 1, 1, 1 }, NewClassId, bg2, bg2 ? 8 : 0);

	// setup the done and cancel
	MakeDefault(SetupButton(win, 76, 11973, ProfsDonePress, false));
	MakeEscape(SetupButton(win, 77, 13727, ProfsCancelPress, true));

	// show the window and draw away
	win->DisplayModal(Window::ModalShadow::Gray);
	ProfsRedraw();
}

// Opens the dual class selection window.
void DualClassWindow()
{
	CommonTables::Load();
	pc = GemRB::GameGetSelectedPCSingle();
	MainStep = 1;

	// make sure to nullify old values
	NewPriestMask = 0;
	NewMageSpells = false;
	NewClassId = 0;

	Window* win = GemRB::LoadWindow(5, "GUIREC");
	MainWindow = win;
	SetupButton(win, DONE, 11973, MainDonePress, false);
	MakeEscape(SetupButton(win, CANCEL, 13727, MainCancelPress, true));
	MakeDefault(SetupButton(win, CLASS, 11959, MainClassPress, true));
	SetupButton(win, SKILLS, 17372, MainSkillsPress, false);
	SetupButton(win, BACK, GameCheck::IsBG2OrEE() ? 15416 : 0, MainBackPress, true);

	// picture of character
	Button* Picture = GetControl<Button>(win, 6);
	SetState(Picture, IE_GUI_BUTTON_LOCKED);
	SetFlags(Picture, IE_GUI_BUTTON_NO_IMAGE | IE_GUI_BUTTON_PICTURE, BitOp::SET);
	SetPicture(Picture, GemRB::GetPlayerPortrait(pc, 0), ResRef()) /* a creature without a portrait shows none: its Sprite is None, which clears the picture before the default is looked at */;

	// text area warning, character name, class name
	SetText(GetControl(win, 7), ieStrRef(10811));
	SetText(GetControl(win, LABEL + 8), GemRB::GetPlayerName(pc, 0));
	OldClassName = GUICommon::GetClassRowName(pc);
	OldKitName = GUICommon::GetKitRowName(pc);
	SetText(GetControl(win, LABEL + 9), GUICommon::GetActorClassTitle(pc));

	// get the names of the classes we can dual to
	DualClassTable = Cell::Load("dualclas");
	DCClasses.clear();
	for (Table2DA::index_t i = 0; i < DualClassTable->GetColumnCount(); i++) {
		DCClasses.push_back(DualClassTable->GetColumnName(i));
	}

	win->DisplayModal(Window::ModalShadow::Gray);
}

}

}
