// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/bg2/GUIINV.py, with the parts of InventoryCommon.py, PaperDoll.py,
// Spellbook.py and GUICommon.py the inventory window uses.
#include "GUIScripts.h"
#include "CharGen.h"

#include "Button.h"
#include "Game.h"
#include "Interface.h"
#include "Label.h"
#include "Log.h"
#include "ScrollBar.h"
#include "Spell.h"
#include "Spellbook.h"
#include "TextEdit.h"
#include "ie_stats.h"

#include <set>
#include <stdexcept>

namespace ie::gs {

using namespace GUIClasses;

// Table.GetValue(row, col): numbers come back as numbers, "*" as the string
static int TableValue(const AutoTable& table, const std::string& row, const std::string& col)
{
	return int(std::strtol(table->QueryField(row, col).c_str(), nullptr, 0));
}

// Table.GetValue(row, col, GTV_REF)
static String TableRef(const AutoTable& table, const std::string& row, const std::string& col)
{
	return GemRB::GetString(ieStrRef(TableValue(table, row, col)));
}

static String TableRef(const AutoTable& table, TableMgr::index_t row, TableMgr::index_t col)
{
	return GemRB::GetString(ieStrRef(std::strtol(table->QueryField(row, col).c_str(), nullptr, 0)));
}

static String ToString(int value)
{
	const std::string s = std::to_string(value);
	return String(s.begin(), s.end());
}

// ---- GUICommon.py ----
namespace GUICommon {

String GetActorClassTitle(int actor)
{
	// Returns the string representation of the actors class.
	const int title = GemRB::GetPlayerStat(actor, IE_TITLE1);
	if (title != 0) {
		return GemRB::GetString(ieStrRef(title));
	}

	const std::string ClassName = GetClassRowName(actor);
	const int KitIndex = GetKitIndex(actor);
	const int Multi = HasMultiClassBits(actor);
	const DualInfo Dual = IsDualClassedDetailed(actor);
	const int MCFlags = GemRB::GetPlayerStat(actor, IE_MC_FLAGS);

	if (Multi && Dual.status == 0) { // true multi class
		return TableRef(CommonTables::ClassText, ClassName, "MIXED");
	}

	String ClassTitle;
	if (Dual.status) { // dual class
		// first (previous) kit or class of the dual class
		if (Dual.status == 1) {
			ClassTitle = TableRef(CommonTables::KitList, TableMgr::index_t(Dual.kitIndex), CommonTables::KitList->GetColumnIndex("MIXED"));
		} else {
			ClassTitle = TableRef(CommonTables::ClassText, Dual.first, "MIXED");
		}
		ClassTitle += u" / ";
		if (Dual.status == 3) {
			ClassTitle += TableRef(CommonTables::KitList, TableMgr::index_t(Dual.kitIndex), CommonTables::KitList->GetColumnIndex("MIXED"));
		} else {
			ClassTitle += TableRef(CommonTables::ClassText, Dual.second, "MIXED");
		}
	} else if (MCFlags & (MC_FALLEN_PALADIN | MC_FALLEN_RANGER)) { // fallen
		ieStrRef ref = ieStrRef(10369);
		if (MCFlags & MC_FALLEN_PALADIN) {
			ref = ieStrRef(10371);
		}
		ClassTitle = GemRB::GetString(ref);
	} else if (KitIndex) { // ordinary kit
		ClassTitle = TableRef(CommonTables::KitList, TableMgr::index_t(KitIndex), 2);
	} else { // ordinary class
		ClassTitle = TableRef(CommonTables::ClassText, ClassName, "MIXED");
	}

	return ClassTitle;
}

// set MAGESCHOOL to mage school (kit) index
void UpdateMageSchool(int pc)
{
	GemRB::SetVar("MAGESCHOOL", 0);
	const int KitIndex = GetKitIndex(pc);
	const std::string KitName = GetKitRowName(pc, true, KitIndex);
	if (KitIndex && GemRB::GetPlayerStat(pc, IE_CLASS) == 1) {
		AutoTable MageTable = core->gamedata->LoadTable("magesch", true);
		// Table.GetRowIndex: None for a missing row, which SetVar refuses
		const TableMgr::index_t row = MageTable->GetRowIndex(KitName);
		if (row == Table2DA::npos) throw std::runtime_error("UpdateMageSchool: no magesch row for " + KitName);
		GemRB::SetVar("MAGESCHOOL", ieDword(row));
	}
}

void AdjustWindowVisibility(Window* window, int pc, bool additionalCheck)
{
	if (!additionalCheck && GemRB::ValidTarget(pc, GA_SELECT | GA_NO_DEAD)) {
		SetDisabled(window, false);
	} else {
		SetDisabled(window, true);
	}
}

int GetACStyleBonus(int pc)
{
	AutoTable WStyleTable = core->gamedata->LoadTable("stylbonu", true);
	if (!WStyleTable) {
		return 0;
	}
	static const std::map<int, const char*> wStyles = {
		{ IE_PROFICIENCY2WEAPON, "TWOWEAPON" },
		{ IE_PROFICIENCY2HANDED, "TWOHANDED" },
		{ IE_PROFICIENCYSINGLEWEAPON, "SINGLEWEAPON" },
		{ IE_PROFICIENCYSWORDANDSHIELD, "SWORDANDSHIELD" }
	};
	const std::optional<int> style = GemRB::GetCombatDetailsStyle(pc, 0);
	if (!style) {
		return 0;
	}
	const int stat = *style % 1000;
	const int stars = *style / 1000;
	if (stat == 0) {
		return 0;
	}
	const auto it = wStyles.find(stat);
	if (it == wStyles.end()) return 0;
	return TableValue(WStyleTable, std::format("{}-{}", it->second, stars), "AC");
}

void DisplayAC(int pc, Window* window, ScriptingId labelID)
{
	const int AC = GemRB::GetPlayerStat(pc, IE_ARMORCLASS) + GetACStyleBonus(pc);
	Control* label = GetControl(window, labelID);
	SetText(label, ToString(AC));
	SetTooltip(label, ieStrRef(17183));
}

}

// ---- Spellbook.py ----
namespace Spellbook {

static constexpr int IE_SPELL_TYPE_WIZARD = 1;
static constexpr int IE_IWD2_SPELL_WIZARD = 6;

// is this a sorcerer-style learning/memo spellbook?
static int IsSorcererBook(int bookmode)
{
	return bookmode & 2;
}

int HasSorcererBook(const std::string& ClassName)
{
	if (ClassName.empty()) {
		return 0;
	}
	const std::string& field = CommonTables::ClassSkills->QueryField(ClassName, "BOOKTYPE");
	if (field == "*") {
		return 0;
	}
	const int SorcererBook = int(std::strtol(field.c_str(), nullptr, 0));
	return IsSorcererBook(SorcererBook) ? SorcererBook : 0;
}

int HasSorcererBook(int pc)
{
	return HasSorcererBook(GUICommon::GetClassRowName(pc));
}

int HasSpell(int actor, int spellType, int level, const ResRef& ref)
{
	// loop through each spell in the spell level and check for a matching ref
	const Actor* pc = GemRB::GetActor(actor);
	const unsigned int count = pc->spellbook.GetKnownSpellsCount(spellType, level);
	for (unsigned int i = 0; i < count; ++i) {
		auto ks = pc->spellbook.GetKnownSpell(spellType, level, i);
		if (!ks) throw std::runtime_error("Spell not found!");
		if (ks->SpellResRef == ref) { // ResRef compares case-insensitively
			return int(i);
		}
	}

	// not found
	return -1;
}

int LearnFromScroll(int pc, int slot)
{
	const std::optional<GemRB::SlotItem> slotItem = GemRB::GetSlotItem(pc, slot);
	if (!slotItem) throw std::runtime_error("LearnFromScroll: empty slot");
	const std::optional<GemRB::ItemInfo> item = GemRB::GetItem(slotItem->ItemResRef);
	if (!item) throw std::runtime_error("LearnFromScroll: no item");
	const ResRef spellRef = item->Spell;

	int bookType = -1;
	if (GameCheck::IsIWD2() && GemRB::GetPlayerStat(pc, IE_LEVELMAGE)) {
		bookType = IE_IWD2_SPELL_WIZARD;
	}
	const int ret = GemRB::LearnSpell(pc, spellRef, LS_STATS | LS_ADDXP, bookType);

	// destroy the scroll, just one in case of a stack
	GemRB::RemoveItem(pc, slot, 1);

	// bg2 tutorial needs this
	if (slotItem->ItemResRef == "ttscrl01") {
		GemRB::SetGlobal("TutorialLesson", "GLOBAL", 20);
	}

	return ret;
}

int CannotLearnSlotSpell(const GemRB::SlotItem& slotItem, int pc)
{
	// disqualify sorcerers immediately
	if (HasSorcererBook(pc)) {
		return LSR_STAT;
	}

	int booktype = IE_SPELL_TYPE_WIZARD;
	if (GameCheck::IsIWD2()) {
		booktype = IE_IWD2_SPELL_WIZARD;
	}

	const std::optional<GemRB::ItemInfo> item = GemRB::GetItem(slotItem.ItemResRef);
	if (!item) throw std::runtime_error("CannotLearnSlotSpell: no item");
	const ResRef spellRef = item->Spell;
	const Spell* spell = core->gamedata->GetSpell(spellRef, true);
	if (!spell) throw std::runtime_error("CannotLearnSlotSpell: no spell");
	const int level = int(spell->SpellLevel);
	core->gamedata->FreeSpell(spell, spellRef, false);

	// school conflicts are handled before this is called from inventory
	// add them here if a need arises

	// maybe she already knows this spell
	if (HasSpell(pc, booktype, level - 1, spellRef) != -1) {
		return LSR_KNOWN;
	}

	// level check on core+ difficulties (needs enough intelligence for this level of spell)
	const int dumbness = GemRB::GetPlayerStat(pc, IE_INT);
	const bool hard = GemRB::GetVar("Difficulty Level") >= 3;
	if (hard && level > core->GetIntelligenceBonus(1, dumbness)) {
		return LSR_LEVEL;
	}

	const int spellCount = int(GemRB::GetActor(pc)->spellbook.GetKnownSpellsCount(booktype, level - 1));
	if (!GameCheck::IsIWD2() && spellCount >= core->GetIntelligenceBonus(2, dumbness)) {
		return LSR_FULL;
	}

	return 0;
}

}

// ---- PaperDoll.py ----
namespace PaperDoll {

static std::string StanceAnim; // set before use

std::map<unsigned int, int> ColorStatsFromPC(int pc)
{
	return {
		{ IE_METAL_COLOR, GemRB::GetPlayerStat(pc, IE_METAL_COLOR) }, // not editable in GUI, but part of the SetPLT payload
		{ IE_MINOR_COLOR, GemRB::GetPlayerStat(pc, IE_MINOR_COLOR) },
		{ IE_MAJOR_COLOR, GemRB::GetPlayerStat(pc, IE_MAJOR_COLOR) },
		{ IE_SKIN_COLOR, GemRB::GetPlayerStat(pc, IE_SKIN_COLOR) },
		{ IE_LEATHER_COLOR, GemRB::GetPlayerStat(pc, IE_LEATHER_COLOR) },
		{ IE_ARMOR_COLOR, GemRB::GetPlayerStat(pc, IE_ARMOR_COLOR) },
		{ IE_HAIR_COLOR, GemRB::GetPlayerStat(pc, IE_HAIR_COLOR) }
	};
}

static ResRef GetActorPaperDoll0(int pc)
{
	// calculate the paperdoll animation id from the race, class and gender
	int AnimID = GemRB::GetPlayerStat(pc, IE_ANIMATION_ID);
	if (AnimID == 0x2000 || (GameCheck::IsIWD() && AnimID == 0x5101)) { // still in chargen
		AnimID = 0x6000;
		AutoTable table = core->gamedata->LoadTable("avprefr", true);
		const int Race = GemRB::GetPlayerStat(pc, IE_RACE);
		AnimID += int(std::strtol(table->QueryField(Race, 0).c_str(), nullptr, 0));
		table = core->gamedata->LoadTable("avprefc", true);
		const std::string ClassName = GUICommon::GetClassRowName(pc);
		AnimID += TableValue(table, ClassName, "PREFIX");
		table = core->gamedata->LoadTable("avprefg", true);
		const int Gender = GemRB::GetPlayerStat(pc, IE_SEX);
		AnimID += int(std::strtol(table->QueryField(Gender, 0).c_str(), nullptr, 0));
	}

	const int level = GemRB::GetPlayerStat(pc, IE_ARMOR_TYPE);
	const std::string which = std::format("LEVEL{}", level + 1);
	const std::string animRow = std::format("0x{:x}", AnimID); // python hex()
	ResRef doll = ResRef(CommonTables::Pdolls->QueryField(animRow, which));
	if (IsStar(doll)) {
		// guess a name
		doll = ResRef(std::string(GemRB::GetAvatarsValue(pc, level).c_str()) + "INV");
		if (!GemRB::HasResource(doll, IE_BAM_CLASS_ID)) {
			Log(LogLevel::Message, "GUIScript", "GetActorPaperDoll: Missing paper doll for animation {} and {}", animRow, which);
		}
	}
	return doll;
}

ResRef GetActorPaperDoll(int pc)
{
	if (GameCheck::IsIWD2()) {
		RunPending("PaperDoll", "GetActorPaperDollIWD2");
		return ResRef();
	} else if (GameCheck::IsGemRBDemo()) {
		// sometimes we need a different table and animations
		const int level = GemRB::GetPlayerStat(pc, IE_ARMOR_TYPE);
		return ResRef(std::string(GemRB::GetAvatarsValue(pc, level).c_str()) + StanceAnim);
	}
	return GetActorPaperDoll0(pc);
}

static AutoTable& ColorTable()
{
	static AutoTable table = core->gamedata->LoadTable("clowncol", true);
	return table;
}

void SaveStats(const std::map<unsigned int, int>& stats, int pc)
{
	for (const auto& [stat, color] : stats) {
		GemRB::SetPlayerStat(pc, stat, color);
	}
}

void ResetStats(int pc)
{
	const std::map<unsigned int, int> nullStats {
		{ IE_MINOR_COLOR, 0 }, { IE_MAJOR_COLOR, 0 }, { IE_SKIN_COLOR, 0 },
		{ IE_HAIR_COLOR, 0 }, { IE_LEATHER_COLOR, 0 }, { IE_ARMOR_COLOR, 0 }, { IE_METAL_COLOR, 0 }
	};
	SaveStats(nullStats, pc);
}

// the table cell, or nullopt for "*"
static std::optional<int> GetMyColor(int row, int i, int offset, const AutoTable& table)
{
	auto cell = [](const AutoTable& t, Table2DA::index_t r, Table2DA::index_t c) -> std::optional<int> {
		const std::string& v = t->QueryField(r, c);
		if (v == "*") return std::nullopt;
		return int(std::strtol(v.c_str(), nullptr, 0));
	};
	if (!GameCheck::IsIWD2()) {
		return cell(ColorTable(), row, i - offset);
	}

	if (row < 2) {
		return cell(table, i, 0);
	}
	return cell(ColorTable(), row, i);
}

Window* OpenColorPicker(int row, int pc, int PickedColor, std::string pack)
{
	ScriptingId winID;
	int first = 0;
	int last = 34;
	int offset = 0;
	if (pack == "GUICG") {
		winID = 14;
	} else if (pack == "GUIINV") {
		winID = 3;
	} else {
		// only GUIREC remains valid so treat everything else as GUIREC
		pack = "GUIREC";
		winID = 22;
		first = 1;
		last = 35;
		offset = 1;
	}

	Window* ColorPicker = GemRB::LoadWindow(winID, pack.c_str());
	// reset to single color (band) to match table values
	// needed for when the value comes from a saved stat
	PickedColor = PickedColor & 0xFF;
	GemRB::SetVar("PickedColor", ieDword(PickedColor));

	for (int i = first; i < last; ++i) {
		Button* button = GetControl<Button>(ColorPicker, i);
		SetState(button, IE_GUI_BUTTON_LOCKED);
		SetFlags(button, IE_GUI_BUTTON_PICTURE | IE_GUI_BUTTON_RADIOBUTTON, BitOp::OR);
	}

	AutoTable table = ColorTable();
	if (GameCheck::IsIWD2()) {
		AutoTable SRTable = core->gamedata->LoadTable("srlist", true);
		const std::string RaceName = GUICommon::GetRaceRowName(pc);
		const auto RaceIdx = SRTable->FindTableValue("ROWNAME", RaceName);
		const std::string RaceRow = SRTable->GetRowName(RaceIdx);
		AutoTable HairTable = core->gamedata->LoadTable(ResRef(SRTable->QueryField(RaceRow, "HAIRCLRFILE")), true);
		AutoTable SkinTable = core->gamedata->LoadTable(ResRef(SRTable->QueryField(RaceRow, "SKINCLRFILE")), true);
		if (row == 0) {
			first = 0;
			last = int(HairTable->GetRowCount());
			table = HairTable;
		} else if (row == 1) {
			first = 0;
			last = int(SkinTable->GetRowCount());
			table = SkinTable;
		}
	}

	Button* selectedBtn = nullptr; // radiobutton hack
	for (int i = first; i < last; ++i) {
		const std::optional<int> MyColor = GetMyColor(row, i, offset, table);
		if (!MyColor) {
			break;
		}
		Button* button = GetControl<Button>(ColorPicker, i);
		SetBAM(button, "COLGRAD", 2, 0, *MyColor);

		SetState(button, IE_GUI_BUTTON_ENABLED);
		SetVarAssoc(button, "PickedColor", Control::value_t(*MyColor));
		if (PickedColor == *MyColor) {
			selectedBtn = button;
		}
		OnPress(button, [ColorPicker](Control*) { ColorPicker->Close(); });
	}

	// restore value after SetVarAssoc
	GemRB::SetVar("PickedColor", ieDword(PickedColor));
	if (selectedBtn) {
		SetState(selectedBtn, IE_GUI_BUTTON_SELECTED);
	}

	if (pack == "GUICG" && GameCheck::IsBG2()) {
		CharGenCommon::PositionCharGenWin(ColorPicker, -2);
	}

	if (GameCheck::IsIWD2()) {
		Button* CancelButton = GetControl<Button>(ColorPicker, 35);
		SetText(CancelButton, ieStrRef(13727));
		OnPress(CancelButton, [ColorPicker](Control*) { ColorPicker->Close(); });
		MakeEscape(CancelButton);
	}

	return ColorPicker;
}

Window* SelectColorForPC(unsigned int stat, int pc, const std::string& pack)
{
	std::map<unsigned int, int> stats = ColorStatsFromPC(pc);

	int row = 0; // hair
	if (stat == IE_SKIN_COLOR) {
		row = 1;
	} else if (stat == IE_MAJOR_COLOR) {
		row = 2;
	} else if (stat == IE_MINOR_COLOR) {
		row = 3;
	}

	Window* Picker = OpenColorPicker(row, pc, stats[stat], pack);
	if (!GameCheck::IsBG2()) {
		Picker->DisplayModal(Window::ModalShadow::Gray);
	}

	return Picker;
}

void SelectPickerColor(int stat)
{
	const int pc = GemRB::GameGetSelectedPCSingle();
	Window* Picker = SelectColorForPC(unsigned(stat), pc, "GUIINV");
	SetWindowAction(Picker, [pc, stat](Window*) { GemRB::SetPlayerStat(pc, unsigned(stat), long(GemRB::GetVar("PickedColor"))); }, Window::Closed);
}

// overlay more images for weapons, shields and helmets
// body armor already dictates the base paperdoll
void SetupEquipment(int pc, Button* button, std::string size, const std::map<unsigned int, int>& stats)
{
	// Weapon
	std::optional<GemRB::SlotItem> slotItem = GemRB::GetSlotItem(pc, GemRB::GetEquippedQuickSlot(pc));
	if (slotItem) {
		const std::optional<GemRB::ItemInfo> item = GemRB::GetItem(slotItem->ItemResRef);
		if (item && !item->AnimationType.empty()) {
			SetPLT(button, ResRef("WP" + size + item->AnimationType + "INV"), stats, 1);
		}
	}

	// Shield
	slotItem = GemRB::GetSlotItem(pc, 3);
	if (slotItem) {
		const ResRef itemname = slotItem->ItemResRef;
		const std::optional<GemRB::ItemInfo> item = GemRB::GetItem(itemname);
		if (item && !item->AnimationType.empty()) {
			if (GemRB::CanUseItemType(SLOT_WEAPON, itemname)) {
				// off-hand weapon
				SetPLT(button, ResRef("WP" + size + item->AnimationType + "OIN"), stats, 2);
			} else {
				// shield
				SetPLT(button, ResRef("WP" + size + item->AnimationType + "INV"), stats, 2);
			}
		}
	}

	// Helmet
	slotItem = GemRB::GetSlotItem(pc, 1);
	if (slotItem) {
		// halflings use gnome helmet files
		// only weapons exist with H, so this is fine for everyone
		if (size == "H") {
			size = "S";
		}
		const std::optional<GemRB::ItemInfo> item = GemRB::GetItem(slotItem->ItemResRef);
		if (item && !item->AnimationType.empty()) {
			SetPLT(button, ResRef("WP" + size + item->AnimationType + "INV"), stats, 3);
		}
	}
}

}

// ---- InventoryCommon.py ----
namespace InventoryCommon {

static Window* ItemAmountWindow = nullptr;
static constexpr Color ColorWhite { 255, 255, 255, 255 };

// a runtime-only list of items already identified, so optionally, when you pick
// up the same item later, it's autoidentified
static std::set<ResRef> IdentifiedItems;

static void ClearMsgSys()
{
	Control* msg = GemRB::GetView<Control>("MsgSys", 1);
	if (msg) SetText(msg, String());
}

void InventoryClosed(Window* win)
{
	GemRB::LeaveContainer();
	if (GemRB::IsDraggingItem()) {
		const int pc = GemRB::GameGetSelectedPCSingle();
		//store the item in the inventory before window is closed
		GemRB::DropDraggedItem(pc, -3);
		//dropping on ground if cannot store in inventory
		if (GemRB::IsDraggingItem()) {
			GemRB::DropDraggedItem(pc, -2);
		}
	}

	GUICommonWindows::TopWindowClosed(win);
}

void OnDragItemGround(Control* btn)
{
	// Drops and item to the ground.
	const int pc = GemRB::GameGetSelectedPCSingle();
	const int slot = int(GetValue(btn));

	ClearMsgSys();

	if (!GemRB::IsDraggingItem()) {
		const std::optional<GemRB::ContainerItem> slotItem = GemRB::GetContainerItem(pc, slot);
		if (!slotItem) return;
		const std::optional<GemRB::ItemInfo> item = GemRB::GetItem(slotItem->ItemResRef);
		if (!item) return;
		GemRB::DragItem(pc, slot, item->ItemIcon, 0, 1); //container
		if (GameCheck::IsPST()) {
			GemRB::PlaySound(item->DescIcon.c_str());
		}
	} else {
		GemRB::DropDraggedItem(pc, -2); //dropping on ground
	}
}

void OnAutoEquip(Control* /*btn*/)
{
	// Auto-equips equipment if possible.
	if (!GemRB::IsDraggingItem()) {
		return;
	}

	const int pc = GemRB::GameGetSelectedPCSingle();

	//-1 : drop stuff in equipable slots (but not inventory)
	GemRB::DropDraggedItem(pc, -1);

	if (GemRB::IsDraggingItem()) {
		GemRB::PlaySound("GAM_47"); //failed equip
	}
}

void OnDragItem(Control* btn)
{
	// Updates dragging.

	//don't call when splitting items
	if (ItemAmountWindow) {
		return;
	}

	const int slot = int(GetValue(btn));
	const int pc = GemRB::GameGetSelectedPCSingle();
	const std::optional<GemRB::SlotItem> slotItem = GemRB::GetSlotItem(pc, slot);
	GemRB::SlotTypeInfo SlotType = GemRB::GetSlotType(slot, pc);

	// bg2: no armor switching during combat
	if (SlotType.Type == SLOT_ARMOUR && GemRB::EvaluateString("ActuallyInCombat()", true)) {
		int errorRef = -1;
		if (GameCheck::IsBG2OrEE()) {
			errorRef = 62024;
		} else if (GameCheck::IsBGEE()) {
			errorRef = 24169;
		} else if (GameCheck::IsPSTEE()) {
			errorRef = 68554;
		}
		if (errorRef != -1) {
			GemRB::DisplayString(ieStrRef(errorRef), ColorWhite);
			return;
		}
	}

	ClearMsgSys();

	if (!GemRB::IsDraggingItem()) {
		if (!slotItem) return;
		const std::optional<GemRB::ItemInfo> item = GemRB::GetItem(slotItem->ItemResRef);
		if (!item) return;
		GemRB::DragItem(pc, slot, item->ItemIcon, 0, 0);
		if (slot == 2) { // reset disguise
			GemRB::SetGlobal("APPEARANCE", "GLOBAL", 0);
		}
	} else {
		//special monk check
		if (GemRB::GetPlayerStat(pc, IE_CLASS) == 20 && SlotType.Effects == TYPE_OFFHAND) {
			SlotType.ResRef.Reset();
			GemRB::DisplayString(ieStrRef(61355), ColorWhite);
		}

		if (!SlotType.ResRef.IsEmpty()) {
			if (slotItem) {
				const std::optional<GemRB::ItemInfo> item = GemRB::GetItem(slotItem->ItemResRef);
				//drag items into a bag
				if (item && item->Function & ITM_F_CONTAINER) {
					//first swap them
					GemRB::DropDraggedItem(pc, slot);
					//enter the store
					GemRB::EnterStore(slotItem->ItemResRef);
					//if it is possible to add, then do it
					const int ret = GemRB::IsValidStoreItem(pc, slot, 0);
					if (ret & SHOP_SELL) {
						GemRB::ChangeStoreItem(pc, slot, SHOP_SELL);
					} else {
						int msg = 9375;
						if (ret & SHOP_FULL) {
							if (GameCheck::IsIWD1() || GameCheck::IsIWD2()) {
								msg = 24893;
							} else if (GameCheck::HasTOB()) {
								msg = 54692;
							}
						}
						GemRB::DisplayString(ieStrRef(msg), ColorWhite);
					}
					//leave (save) store
					GemRB::LeaveStore();
				}
			}

			const std::optional<GemRB::SlotItem> dragged = GemRB::GetSlotItem(0, 0);
			if (!dragged) return;
			const std::optional<GemRB::ItemInfo> itemData = GemRB::GetItem(dragged->ItemResRef);
			GemRB::DropDraggedItem(pc, slot);

			// handle pst disguises
			if (slot == 2 && dragged->ItemResRef == "DUSTROBE") {
				GemRB::SetGlobal("APPEARANCE", "GLOBAL", 2);
				// call UpdateInventoryWindow, so the paperdoll updates immediately
				GUICommonWindows::RunSelectionChangeHandler();
			} else if (slot < 21 && itemData && !itemData->AnimationType.empty()) {
				GemRB::SetGlobal("APPEARANCE", "GLOBAL", 0);
			}

			// drop item if it caused us to disable the inventory view (example: cursed berserking sword)
			if (GemRB::GetPlayerStat(pc, IE_STATE_ID) & STATE_BERSERK && GemRB::IsDraggingItem()) {
				GemRB::DropDraggedItem(pc, -3);
			}
		}
	}
}

void OnDropItemToPC(int pc)
{
	// Gives an item to another character.
	if (pc > GemRB::GetPartySize()) {
		return;
	}

	ClearMsgSys();

	//-3 : drop stuff in inventory (but not equippable slots)
	GemRB::DropDraggedItem(pc, -3);
}

static void MarkAsIdentified(int pc, int slot, GemRB::SlotItem& slotItem)
{
	GemRB::ChangeItemFlag(pc, slot, IE_INV_ITEM_IDENTIFIED, BitOp::OR);
	slotItem.Flags |= IE_INV_ITEM_IDENTIFIED;
	IdentifiedItems.insert(slotItem.ItemResRef);
}

// auto identify when lore is high enough
static bool TryAutoIdentification(int pc, const GemRB::ItemInfo& item, int slot, GemRB::SlotItem& slotItem, bool enabled)
{
	if (!enabled || slotItem.Flags & IE_INV_ITEM_IDENTIFIED) {
		return false;
	}

	if (GemRB::GetVar("GUIEnhancements") & GE_PERSISTENT_IDENTIFICATION && IdentifiedItems.count(slotItem.ItemResRef)) {
		MarkAsIdentified(pc, slot, slotItem);
		return true;
	}

	if (!GameCheck::IsIWD2()) {
		// simple logic for other games
		if (item.LoreToID <= GemRB::GetPlayerStat(pc, IE_LORE)) {
			MarkAsIdentified(pc, slot, slotItem);
			return true;
		}
		return false;
	}

	// iwd2 has extra hidden feedback strings and lore checks
	RunPending("InventoryCommon", "TryAutoIdentification (iwd2)");
	return false;
}

void UpdateInventorySlot(int pc, Button* button, const std::optional<GemRB::SlotItem>& slot, const char* type, bool equipped = false)
{
	SetFont(button, "NUMBER");

	const Color color { 128, 128, 255, 64 };
	SetBorder(button, 0, color, false, true);
	const Color colorUnusable { 255, 128, 128, 64 };
	SetBorder(button, 2, colorUnusable, false, true);
	const Color colorUMD { 255, 255, 0, 64 };
	const Color colorGreen { 0, 255, 0, 64 };

	SetText(button, String());
	GUICommon::SetButtonAnchor(button);
	SetFlags(button, IE_GUI_BUTTON_ALIGN_RIGHT | IE_GUI_BUTTON_ALIGN_BOTTOM | IE_GUI_BUTTON_PICTURE, BitOp::OR);

	if (!slot) {
		SetFlags(button, IE_GUI_BUTTON_PICTURE, BitOp::NAND);
		const std::string_view t = type;
		if (t == "container") {
			SetTooltip(button, String());
		} else if (GameCheck::IsGemRBDemo()) {
			SetTooltip(button, ieStrRef(t == "inventory" ? 82 : 83));
		} else {
			SetTooltip(button, ieStrRef(t == "inventory" ? 12013 : 12011));
		}
		EnableBorder(button, 0, false);
		EnableBorder(button, 1, false);
		EnableBorder(button, 2, false);
		return;
	}

	const std::optional<GemRB::ItemInfo> item = GemRB::GetItem(slot->ItemResRef);
	if (!item) return;
	bool identified = slot->Flags & IE_INV_ITEM_IDENTIFIED;
	const bool magical = item->Enchantment > 0;

	// gemrb extension based on ImprovedGUI - mark scrolls that the pc hasn't learned yet
	bool scroll = false;
	bool knowsScroll = false;
	if (slot->Flags & IE_INV_ITEM_IDENTIFIED && GemRB::GetVar("GUIEnhancements") & GE_MARK_SCROLLS) {
		scroll = item->Function & ITM_F_READ;
	}
	if (scroll && !Spellbook::HasSorcererBook(pc)) {
		knowsScroll = Spellbook::CannotLearnSlotSpell(*slot, pc) == LSR_KNOWN;
	}

	// MaxStackAmount holds the *maximum* item count in the stack while Usages0 holds the actual
	if (item->MaxStackAmount > 1) {
		SetText(button, ToString(slot->Usages[0]));
	}

	// auto-identify mundane items; the actual identification will happen on transfer
	if (!identified && item->LoreToID == 0) {
		identified = true;
	}

	if (!identified || item->ItemNameIdentified == ieStrRef::INVALID) {
		SetTooltip(button, item->ItemName);
		EnableBorder(button, 0, true);
	} else {
		SetTooltip(button, item->ItemNameIdentified);
		EnableBorder(button, 0, false);
	}

	const int usable = GemRB::CanUseItemType(SLOT_ALL, slot->ItemResRef, pc, equipped);
	if (usable) {
		// enable yellow overlay for "use magical device"
		if (usable & 0x100000) {
			SetBorder(button, 2, colorUMD, true, true);
			// unset green border
			EnableBorder(button, 1, false);
		} else if (scroll && !knowsScroll) {
			// set green border
			SetBorder(button, 1, colorGreen, true);
		} else {
			EnableBorder(button, 2, false);
			// unset green border
			EnableBorder(button, 1, false);
		}
	} else {
		SetBorder(button, 2, colorUnusable, true, true);
		EnableBorder(button, 1, false);
	}

	if (magical && GameCheck::IsIWD2()) {
		SetFlags(button, IE_GUI_BUTTON_HORIZONTAL, BitOp::OR);
		SetItemIcon(button, slot->ItemResRef, 0, 0, 0, ResRef(), "STORTIN3");
	} else {
		SetFlags(button, IE_GUI_BUTTON_HORIZONTAL, BitOp::NAND);
		// this check does not catch scrolls that are not learnable (e.g. priest scrolls)
		SetItemIcon(button, slot->ItemResRef, GameCheck::IsAnyEE() && scroll ? 1 : 0);
	}
}

std::optional<GemRB::SlotTypeInfo> UpdateSlot(int pc, int slot);
static void OpenItemInfoWindow(GemRB::SlotItem slotItem, int pc);

// UsedSlot and StackAmount: the split window's slot and stack size
static int UsedSlot = -1;
static int StackAmount = 0;
static constexpr Color ColorWhitish { 215, 215, 215, 255 };

// ItemPress: a button handler that runs func and closes the button's window
static std::function<void(Control*)> ItemPress(std::function<void()> func)
{
	return [func](Control* btn) {
		func();
		if (Window* win = btn->GetWindow()) win->Close();
	};
}

static String GetItemDescription(const GemRB::ItemInfo& item, int itemtype)
{
	ieStrRef ref = item.ItemDescIdentified;
	if (itemtype & 2) {
		ref = item.ItemDesc;
	}

	if (GameCheck::IsIWD2() || GameCheck::IsPST()) {
		// iwd2 lists the usability restrictions, pst colors its NOTE: paragraphs
		RunPending("InventoryCommon", "GetItemDescription (iwd2, pst)");
	}
	return GemRB::GetString(ref);
}

static void ConsumeItem(const GemRB::SlotItem& item, int pc)
{
	// Drink the potion
	// the drink item header is always the first
	// pst also requires forcing the target (eg. clot charms), which doesn't hurt elsewhere
	GemRB::UseItem(pc, item.Slot, 0, 5);
}

static void ReleaseFamiliar(const GemRB::SlotItem& item, int pc)
{
	// Simple Use Item
	// the header is always the first, target is always self
	GemRB::UseItem(pc, item.Slot, 0, 5);
}

static void OpenErrorWindow(ieStrRef strref)
{
	// Opens the error window and displays the string.
	Window* window = GemRB::LoadWindow(7, "GUIINV");
	Button* button = GetControl<Button>(window, 0);
	SetText(button, ieStrRef(GameCheck::IsPST() ? 1403 : 11973));
	OnPress(button, [window](Control*) { window->Close(); });
	MakeDefault(button);

	SetText(GetControl(window, 3), strref);
	window->DisplayModal(Window::ModalShadow::Gray);
}

static void ReadItemWindow(const GemRB::SlotItem& item, int pc)
{
	// Tries to learn the mage scroll.
	const int ret = Spellbook::CannotLearnSlotSpell(item, pc);
	if (ret) {
		// these failures are soft - the scroll is not destroyed
		int strref;
		if (ret == LSR_KNOWN && GameCheck::HasTOB()) {
			strref = 72873;
		} else if (ret == LSR_KNOWN && GameCheck::IsPST()) {
			strref = 50394;
		} else if (ret == LSR_STAT && GameCheck::HasTOB()) {
			// reached for sorcerers, schools/usability is handled before
			strref = 72874; // your spell school does not permit you to learn
		} else if (ret == LSR_LEVEL && GameCheck::HasTOB()) {
			strref = 48806; // inadequate intelligence (good enough approximation)
		} else if (ret == LSR_FULL && GameCheck::IsBG2OrEE()) {
			strref = 32097;
		} else if (ret == LSR_FULL && GameCheck::IsPST()) {
			strref = 50395;
		} else if (GameCheck::IsPST()) {
			strref = 4250;
		} else {
			strref = 10831;
		}

		GemRB::PlaySound("EFF_M10"); // failure!
		OpenErrorWindow(ieStrRef(strref));
		return;
	}

	// we already checked for most failures, but we can still fail with bad % rolls vs intelligence
	const int learned = Spellbook::LearnFromScroll(pc, item.Slot);
	int strref;
	if (learned == LSR_OK) {
		GemRB::PlaySound("GAM_44"); // success!
		if (GameCheck::IsPST()) {
			RunPending("InventoryCommon", "GetPSTPersonalizedRef");
		}
		strref = 10830;
	} else {
		GemRB::PlaySound("EFF_M10"); // failure!
		if (GameCheck::IsPST()) {
			RunPending("InventoryCommon", "GetPSTPersonalizedRef");
		}
		strref = 10831;
	}

	OpenErrorWindow(ieStrRef(strref));
}

static void OpenItemWindow(const GemRB::SlotItem& slotItem)
{
	// Displays information about the item.
	GemRB::EnterStore(slotItem.ItemResRef);
}

static void DialogItemWindow(const GemRB::SlotItem& slotItem, int pc)
{
	// Converse with an item.
	const std::optional<GemRB::ItemInfo> item = GemRB::GetItem(slotItem.ItemResRef);
	if (!item) return;
	const std::string action = std::format("StartDialogOverride(\"{}\",Myself,0,0,1)", item->Dialog.c_str());
	GemRB::ExecuteString(action.c_str(), pc);
}

static void IdentifyUseSpell(GemRB::SlotItem slotItem, int pc)
{
	// Identifies the item with a memorized spell.
	GemRB::HasSpecialSpell(pc, SP_IDENTIFY, 1);
	MarkAsIdentified(pc, slotItem.Slot, slotItem);
	if (GameCheck::IsPST()) {
		RunPending("InventoryCommon", "GetPSTPersonalizedRef");
	} else {
		GemRB::PlayDefaultSound(DEF_IDENTIFY);
	}
	OpenItemInfoWindow(slotItem, pc);
}

static void IdentifyUseScroll(GemRB::SlotItem slotItem, int pc)
{
	// Identifies the item with a scroll or other item.
	if (GemRB::HasSpecialItem(pc, 1, 1)) {
		MarkAsIdentified(pc, slotItem.Slot, slotItem);
	}
	if (GameCheck::IsPST()) {
		RunPending("InventoryCommon", "GetPSTPersonalizedRef");
	} else {
		GemRB::PlayDefaultSound(DEF_IDENTIFY);
	}
	OpenItemInfoWindow(slotItem, pc);
}

static void IdentifyItemWindow(const GemRB::SlotItem& slotItem, int pc)
{
	Window* window = GemRB::LoadWindow(9, "GUIINV");
	Button* button = GetControl<Button>(window, 0);
	SetText(button, ieStrRef(GameCheck::IsPST() ? 4259 : 17105));
	OnPress(button, ItemPress([slotItem, pc]() { IdentifyUseSpell(slotItem, pc); }));
	if (!GemRB::HasSpecialSpell(pc, SP_IDENTIFY, 0)) {
		SetState(button, IE_GUI_BUTTON_DISABLED);
	}

	button = GetControl<Button>(window, 1);
	SetText(button, ieStrRef(GameCheck::IsPST() ? 4260 : 17106));
	OnPress(button, ItemPress([slotItem, pc]() { IdentifyUseScroll(slotItem, pc); }));
	if (!GemRB::HasSpecialItem(pc, 1, 0)) {
		SetState(button, IE_GUI_BUTTON_DISABLED);
	}

	button = GetControl<Button>(window, 2);
	SetText(button, ieStrRef(GameCheck::IsPST() ? 4196 : 13727));
	OnPress(button, [window](Control*) { window->Close(); });
	MakeEscape(button);

	SetText(GetControl(window, 3), ieStrRef(GameCheck::IsPST() ? 4258 : 19394));
	window->DisplayModal(Window::ModalShadow::Gray);
}

static void DoneAbilitiesItemWindow(const GemRB::SlotItem& slotItem, int pc)
{
	GemRB::SetupQuickItemSlot(pc, 0, slotItem.Slot, int(GemRB::GetVar("Ability")));
}

static void AbilitiesItemWindow(const GemRB::SlotItem& slotItem, int pc)
{
	Window* window = GemRB::LoadWindow(6, "GUIINV");

	const std::optional<GemRB::ItemInfo> item = GemRB::GetItem(slotItem.ItemResRef);
	if (!item) return;
	const std::vector<ieStrRef>& Tips = item->Tooltips;

	GemRB::SetVar("Ability", ieDword(slotItem.Header));
	for (int i = 0; i < 3; ++i) {
		Button* button = GetControl<Button>(window, ScriptingId(i + 1));
		if (GameCheck::IsBG2OrEE()) {
			SetSprites(button, "GUIBTBUT", i, 0, 1, 2, 0);
		}
		SetFlags(button, IE_GUI_BUTTON_RADIOBUTTON, BitOp::OR);
		SetVarAssoc(button, "Ability", Control::value_t(i));
		Control* text = GetControl(window, ScriptingId(i + 0x10000003));
		if (i < int(Tips.size())) {
			SetItemIcon(button, slotItem.ItemResRef, i + 6);
			SetText(text, Tips[i]);
		} else {
			//disable button
			SetItemIcon(button, ResRef(), 3);
			SetText(text, String());
			SetState(button, IE_GUI_BUTTON_DISABLED);
		}
	}

	SetText(GetControl(window, 8), ieStrRef(11322));

	Button* button = GetControl<Button>(window, 7);
	SetText(button, ieStrRef(11973));
	OnPress(button, ItemPress([slotItem, pc]() { DoneAbilitiesItemWindow(slotItem, pc); }));
	MakeDefault(button);

	button = GetControl<Button>(window, 10);
	SetText(button, ieStrRef(13727));
	OnPress(button, [window](Control*) { window->Close(); });
	MakeEscape(button);
	window->DisplayModal(Window::ModalShadow::Gray);
}

static void UpdateItemDisplay(Window* window, const GemRB::SlotItem& slotItem, int itemtype)
{
	const std::optional<GemRB::ItemInfo> item = GemRB::GetItem(slotItem.ItemResRef);
	if (!item) return;
	std::array<ieStrRef, 7> strrefs;
	if (GameCheck::IsPST()) {
		strrefs = { ieStrRef(1403), ieStrRef(4256), ieStrRef(4255), ieStrRef(4251), ieStrRef(4252), ieStrRef(4254), ieStrRef(4279) };
	} else if (GameCheck::IsGemRBDemo()) {
		strrefs = { ieStrRef(84), ieStrRef(105), ieStrRef(106), ieStrRef(104), ieStrRef(107), item->DialogName, ieStrRef(108) };
	} else {
		strrefs = { ieStrRef(11973), ieStrRef(14133), ieStrRef(11960), ieStrRef(19392), ieStrRef(17104), item->DialogName, ieStrRef(17108) };
	}

	// item name
	SetText(GetControl(window, 0x10000000), (itemtype & 2) ? item->ItemName : item->ItemNameIdentified);

	//item icon
	Button* button = GetControl<Button>(window, 2);
	if (GameCheck::IsPST()) {
		SetFlags(button, IE_GUI_BUTTON_PICTURE | IE_GUI_BUTTON_NO_IMAGE, BitOp::SET);
		SetItemIcon(button, slotItem.ItemResRef);
	} else {
		SetFlags(button, IE_GUI_BUTTON_PICTURE, BitOp::OR);
		SetItemIcon(button, slotItem.ItemResRef, 0);
	}
	SetState(button, IE_GUI_BUTTON_LOCKED);

	//middle button
	button = GetControl<Button>(window, 4);
	SetText(button, strrefs[0]);
	OnPress(button, [window](Control*) { window->Close(); });
	MakeDefault(button);

	//textarea
	Control* text = GetControl(window, 5);
	if (GameCheck::IsBG2OrEE()) { // I believe only BG2 has special initials
		SetColor(text, ColorWhitish, TA_COLOR_INITIALS);
	}
	SetText(text, GetItemDescription(*item, itemtype));

	window->SetEventProxy(text);

	//left button
	button = GetControl<Button>(window, 8);
	const bool select = (itemtype & 1) && (item->Function & ITM_F_ABILITIES);
	const int pc = GemRB::GameGetSelectedPCSingle();

	if (itemtype & 2) {
		SetText(button, strrefs[1]);
		OnPress(button, [slotItem, pc](Control*) { IdentifyItemWindow(slotItem, pc); });
		SetFlags(button, IE_GUI_BUTTON_PICTURE, BitOp::SET);
	} else if (select && !GameCheck::IsPST()) {
		SetText(button, strrefs[2]);
		OnPress(button, [slotItem, pc](Control*) { AbilitiesItemWindow(slotItem, pc); });
		SetFlags(button, IE_GUI_BUTTON_PICTURE, BitOp::SET);
	} else {
		SetText(button, String());
		SetState(button, IE_GUI_BUTTON_LOCKED);
		SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::SET);
		OnPress(button, nullptr);
	}

	// description icon (not present in iwds)
	if (!GameCheck::IsIWD1() && !GameCheck::IsIWD2()) {
		button = GetControl<Button>(window, 7);
		SetFlags(button, IE_GUI_BUTTON_PICTURE | (GameCheck::IsBG2EE() ? 0 : IE_GUI_BUTTON_CENTER_PICTURES) | IE_GUI_BUTTON_NO_IMAGE, BitOp::OR);
		if (GameCheck::IsPST()) {
			SetItemIcon(button, slotItem.ItemResRef, 1); // no DescIcon
		} else {
			SetItemIcon(button, slotItem.ItemResRef, 2);
		}
		SetState(button, IE_GUI_BUTTON_LOCKED);
	}

	//right button
	button = GetControl<Button>(window, 9);
	SetFlags(button, IE_GUI_BUTTON_PICTURE, BitOp::SET);
	bool drink = (itemtype & 1) && (item->Function & ITM_F_DRINK);
	int read = (itemtype & 1) && (item->Function & ITM_F_READ);
	// only mages and some bards can learn spells (externalize this to clskills.2da?)
	const std::string ClassName = GUICommon::GetClassRowName(pc);
	if (GameCheck::IsIWD2()) {
		if (GemRB::GetPlayerStat(pc, IE_LEVELMAGE) == 0) {
			read = 0;
		}
	} else {
		if (ClassName.find("MAGE") == std::string::npos && ClassName.find("BARD") == std::string::npos) {
			read = 0;
		}
	}
	// furthermore there might be school exclusions present
	if (read) {
		read = GemRB::CanUseItemType(SLOT_ALL, slotItem.ItemResRef, pc, false);
	}
	const bool container = (itemtype & 1) && (item->Function & ITM_F_CONTAINER);
	const bool dialog = (itemtype & 1) && (!item->Dialog.IsEmpty() && !IsStar(item->Dialog));
	const bool familiar = (itemtype & 1) && (item->Type == 38) && (slotItem.Flags & IE_INV_ITEM_UNDROPPABLE);

	// The "conversable" bit in PST actually means "usable", eg clot charm
	// unlike BG2 (which only has the bit set on SW2H14 Lilarcor)
	// Meanwhile IWD series has the bit set on important quest items
	// So the widely accepted name of this bit is misleading (see use of GFFlags::SELLABLE_CRITS_NO_CONV)

	// There are also items in PST, cube.itm and doll.itm
	// that are not flagged usable but still have dialog attached.
	// this is how the original game draws the distinction between 'use item' and 'talk to item'

	// if the item has dialog and is flagged usable = use item string, open dialog
	// if the item has dialog and is not flagged usable = talk to item, open dialog
	// if the item has no dialog and is flagged usable = use item string, consume item

	if (GameCheck::IsPST() && slotItem.Flags & IE_INV_ITEM_CONVERSABLE) {
		drink = true; // "Use"
	}

	if (drink && !dialog) {
		// Standard consumable item
		SetText(button, strrefs[3]);
		OnPress(button, ItemPress([slotItem, pc]() { ConsumeItem(slotItem, pc); }));
	} else if (read) {
		SetText(button, strrefs[4]);
		OnPress(button, ItemPress([slotItem, pc]() { ReadItemWindow(slotItem, pc); }));
	} else if (container) {
		// Just skip the redundant info page and go directly to the container
		if (GemRB::GetVar("GUIEnhancements") & GE_ALWAYS_OPEN_CONTAINER_ITEMS) {
			OpenItemWindow(slotItem);
			window->Close();
			return;
		}
		if (GameCheck::IsIWD2() || GameCheck::IsHOW()) {
			SetText(button, ieStrRef(24891)); // Open Container
		} else if (GameCheck::IsBG2OrEE()) {
			SetText(button, ieStrRef(44002)); // open container
		} else {
			// a fallback, since the originals have nothing appropriate from not having any bags
			SetText(button, u"Open container");
		}
		OnPress(button, ItemPress([slotItem]() { OpenItemWindow(slotItem); }));
	} else if (dialog) {
		if (drink) {
			// Dialog item that is 'used'
			SetText(button, strrefs[3]);
		} else {
			// Dialog item that is 'talked to'
			SetText(button, strrefs[5]);
		}
		OnPress(button, ItemPress([slotItem, pc]() { DialogItemWindow(slotItem, pc); }));
	} else if (familiar && !GameCheck::IsPST()) {
		// PST earings share a type with familiars, so no
		// mods that allow familiars would be possible in PST
		SetText(button, ieStrRef(4373));
		OnPress(button, ItemPress([slotItem, pc]() { ReleaseFamiliar(slotItem, pc); }));
	} else {
		SetState(button, IE_GUI_BUTTON_LOCKED);
		SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::SET);
		SetText(button, String());
		OnPress(button, nullptr);
	}

	Control* label = GetControl(window, 0x1000000b);
	if (label) {
		if (itemtype & 2) {
			// NOT IDENTIFIED
			SetText(label, strrefs[6]);
		} else {
			SetText(label, String());
		}
	}

	// in pst one can cycle through all the items from the description window
	if (GameCheck::IsPST()) {
		RunPending("InventoryCommon", "CycleDisplayItem");
	}

	window->DisplayModal(Window::ModalShadow::Gray);
}

static void DisplayItem(const GemRB::SlotItem& slotItem, bool ground = false)
{
	Window* window = GemRB::LoadWindow(5, "GUIINV");

	// the ground items are only displayable
	int value = (slotItem.Flags & IE_INV_ITEM_IDENTIFIED) ? 0 : 2;
	if (!ground) {
		value += 1;
	}

	UpdateItemDisplay(window, slotItem, value);
}

static void OpenItemInfoWindow(GemRB::SlotItem slotItem, int pc)
{
	// PST: an empty first quick weapon slot shows the "default" weapon; this is never called
	// with an empty slot elsewhere
	const std::optional<GemRB::ItemInfo> item = GemRB::GetItem(slotItem.ItemResRef);
	if (!item) return;

	TryAutoIdentification(pc, *item, slotItem.Slot, slotItem, true);
	DisplayItem(slotItem);
}

void OpenGroundItemInfoWindow(Control* btn)
{
	const int pc = GemRB::GameGetSelectedPCSingle();
	const int slot = int(GetValue(btn));
	const std::optional<GemRB::ContainerItem> item = GemRB::GetContainerItem(pc, slot);
	if (!item) return;
	GemRB::SlotItem slotItem;
	slotItem.ItemResRef = item->ItemResRef;
	slotItem.Usages = item->Usages;
	slotItem.Flags = item->Flags;

	DisplayItem(slotItem, true);
}

static void DecreaseStackAmount(Control*)
{
	// Decreases the split size.
	TextEdit* text = GetControl<TextEdit>(ItemAmountWindow, 6);
	const std::string amount = MBStringFromString(text->QueryText());
	int number = int(std::strtol(("0" + amount).c_str(), nullptr, 10)) - 1;
	if (number < 1) {
		number = 1;
	}
	SetText(text, ToString(number));
}

static void IncreaseStackAmount(Control*)
{
	// Increases the split size.
	TextEdit* text = GetControl<TextEdit>(ItemAmountWindow, 6);
	const std::string amount = MBStringFromString(text->QueryText());
	int number = int(std::strtol(("0" + amount).c_str(), nullptr, 10)) + 1;
	if (number > StackAmount) {
		number = StackAmount;
	}
	SetText(text, ToString(number));
}

static void DragItemAmount(const ResRef& itemRef, bool haveItem, const std::string& location)
{
	// Drag a split item.
	const int pc = GemRB::GameGetSelectedPCSingle();

	//emergency dropping
	if (GemRB::IsDraggingItem()) {
		GemRB::DropDraggedItem(pc, UsedSlot);
		UpdateSlot(pc, UsedSlot - 1);
	}

	//if dropping didn't help, don't die if slot_item isn't here
	if (haveItem) {
		TextEdit* text = GetControl<TextEdit>(ItemAmountWindow, 6);
		const std::string amount = MBStringFromString(text->QueryText());
		const int Amount = int(std::strtol(("0" + amount).c_str(), nullptr, 10)); // QueryInteger
		const std::optional<GemRB::ItemInfo> item = GemRB::GetItem(itemRef);
		if (item) GemRB::DragItem(pc, UsedSlot, item->ItemIcon, Amount, location == "ground");
	}
	ItemAmountWindow->Close();
}

static void ItemAmountWindowClosed(Window*)
{
	ItemAmountWindow = nullptr;
	UsedSlot = -1;
}

static void OpenItemAmountWindow(Control* btn, const std::string& location)
{
	// Open the split window.
	const int pc = GemRB::GameGetSelectedPCSingle();

	UsedSlot = int(GetValue(btn));
	if (GemRB::IsDraggingItem()) {
		GemRB::DropDraggedItem(pc, UsedSlot);
		//redraw slot
		UpdateSlot(pc, UsedSlot - 1);
		// disallow splitting while holding split items (double splitting)
		if (GemRB::IsDraggingItem()) {
			return;
		}
	}

	ResRef itemRef;
	int usages0 = 0;
	bool haveItem = false;
	if (location == "inventory") {
		if (const auto slotItem = GemRB::GetSlotItem(pc, UsedSlot)) {
			itemRef = slotItem->ItemResRef;
			usages0 = slotItem->Usages[0];
			haveItem = true;
		}
	} else if (const auto slotItem = GemRB::GetContainerItem(pc, UsedSlot)) {
		itemRef = slotItem->ItemResRef;
		usages0 = slotItem->Usages[0];
		haveItem = true;
	}
	// Python reads slot_item['ItemResRef'] first, so an empty slot raises here
	if (!haveItem) throw std::runtime_error("OpenItemAmountWindow: empty slot");

	const std::optional<GemRB::ItemInfo> item = GemRB::GetItem(itemRef);
	if (!item || item->MaxStackAmount <= 1) { // is it stackable at all?
		return;
	}

	StackAmount = usages0;
	if (StackAmount <= 1) {
		UpdateSlot(pc, UsedSlot - 1);
		return;
	}

	Window* window = GemRB::LoadWindow(4, "GUIINV");
	ItemAmountWindow = window;
	SetFlags(window, WF_ALPHA_CHANNEL, BitOp::OR);
	SetWindowAction(window, [](Window* w) { ItemAmountWindowClosed(w); }, Window::Closed);

	ieStrRef done = ieStrRef(11973);
	ieStrRef cancel = ieStrRef(13727);
	if (GameCheck::IsPST()) {
		done = ieStrRef(1403);
		cancel = ieStrRef(4196);
	} else if (GameCheck::IsGemRBDemo()) {
		done = ieStrRef(84);
		cancel = ieStrRef(103);
	}

	// item icon
	Button* icon = GetControl<Button>(window, 0);
	SetFlags(icon, IE_GUI_BUTTON_PICTURE | IE_GUI_BUTTON_NO_IMAGE, BitOp::SET);
	SetItemIcon(icon, itemRef);

	// item amount
	TextEdit* text = GetControl<TextEdit>(window, 6);
	if (GameCheck::IsIWD2()) {
		SetSize(text, 40, 40);
	}
	SetText(text, ToString(StackAmount / 2));
	SetFlags(text, TextEdit::Alpha, BitOp::NAND);
	Focus(text);

	// Decrease
	Button* button = GetControl<Button>(window, 4);
	OnPress(button, DecreaseStackAmount);
	button->SetActionInterval(200);

	// Increase
	button = GetControl<Button>(window, 3);
	OnPress(button, IncreaseStackAmount);
	button->SetActionInterval(200);

	// Done
	button = GetControl<Button>(window, 2);
	SetText(button, done);
	OnPress(button, [itemRef, haveItem, location](Control*) { DragItemAmount(itemRef, haveItem, location); });
	MakeDefault(button);

	// Cancel
	button = GetControl<Button>(window, 1);
	SetText(button, cancel);
	OnPress(button, [window](Control*) { window->Close(); });
	MakeEscape(button);

	window->DisplayModal(Window::ModalShadow::Gray);
}

void OpenItemAmountWindow(Control* btn)
{
	OpenItemAmountWindow(btn, "inventory");
}

void OpenGroundItemAmountWindow(Control* btn)
{
	OpenItemAmountWindow(btn, "ground");
}

std::optional<GemRB::SlotTypeInfo> UpdateSlot(int pc, int slot)
{
	// Updates a specific slot.
	Window* window = GemRB::GetView<Window>("WIN_INV");

	if (GameCheck::IsPST()) {
		RunPending("InventoryCommon", "UpdateSlot (pst SlotMap)");
		return std::nullopt;
	}
	const GemRB::SlotTypeInfo SlotType = GemRB::GetSlotType(slot + 1, pc);
	std::optional<GemRB::SlotItem> slotItem = GemRB::GetSlotItem(pc, slot + 1);

	const int ControlID = SlotType.ID;

	if (ControlID == -1) {
		return std::nullopt;
	}

	ResRef itemname;
	if (GemRB::IsDraggingItem()) {
		//get dragged item
		const std::optional<GemRB::SlotItem> dragItem = GemRB::GetSlotItem(0, 0);
		if (dragItem) itemname = dragItem->ItemResRef;
	}

	Button* button = window ? GetControl<Button>(window, ScriptingId(ControlID)) : nullptr;

	// It is important to check for a control - some games use CID 0 for slots with no control, others -1
	if (!button) {
		return std::nullopt;
	}

	SetAction(button, OnDragItem, Control::DragDropDest);
	SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::NAND);

	// characters should auto-identify any item they receive
	if (slotItem) {
		const std::optional<GemRB::ItemInfo> item = GemRB::GetItem(slotItem->ItemResRef);
		if (item) {
			TryAutoIdentification(pc, *item, slot + 1, *slotItem, GemRB::GetVar("GUIEnhancements") & GE_TRY_IDENTIFY_ON_TRANSFER);
		}
	}

	UpdateInventorySlot(pc, button, slotItem, "inventory", (SlotType.Type & SLOT_INVENTORY) == 0);

	if (slotItem) {
		SetAction(button, OnDragItem, Control::DragDropCreate);
		OnPress(button, OnDragItem);
		const GemRB::SlotItem info = *slotItem;
		OnRightPress(button, [info, pc](Control*) { OpenItemInfoWindow(info, pc); });
		OnShiftPress(button, [](Control* b) { OpenItemAmountWindow(b); });
		// the 'default' weapon (fists) is shown only in pst
		if (GameCheck::IsIWD2() && (ControlID == 15 || ControlID == 16 || ControlID == 17)) {
			// perhaps we should do it for all, but so far only the quiver was identified as problematic
			SetSprites(button, "STONSLOT", 3 + (ControlID - 15), 0, 1, 2, 3);
		}
	} else {
		if (IsStar(SlotType.ResRef)) {
			SetBAM(button, ResRef(), 0, 0);
			SetTooltip(button, SlotType.Tip);
			itemname.Reset();
		} else if (SlotType.ResRef.IsEmpty()) {
			SetBAM(button, ResRef(), 0, 0);
			SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::OR);
			SetTooltip(button, String());
			itemname.Reset();
		} else {
			if (SlotType.Flags & 2) {
				SetPicture(button, nullptr, SlotType.ResRef);
			} else {
				SetBAM(button, SlotType.ResRef, 0, 0);
			}
			SetTooltip(button, SlotType.Tip);
		}

		OnPress(button, nullptr);
		OnRightPress(button, nullptr);
		OnShiftPress(button, nullptr);
		OnDoublePress(button, [](Control* b) { OpenItemAmountWindow(b); });
	}
	if (!slotItem) {
		SetState(button, IE_GUI_BUTTON_LOCKED);
	} else if ((SlotType.Type & SLOT_INVENTORY) || !GemRB::CanUseItemType(SlotType.Type, itemname)) {
		SetState(button, IE_GUI_BUTTON_ENABLED);
	} else {
		SetState(button, IE_GUI_BUTTON_FAKEPRESSED);
	}

	// highlight equipped weapons and ammo
	if (slotItem && (GemRB::GetEquippedQuickSlot(pc) == slot + 1 || GemRB::GetEquippedAmmunition(pc) == slot + 1)) {
		SetState(button, IE_GUI_BUTTON_FAKEDISABLED);
	}

	return SlotType;
}

void MouseEnterSlot(Control* btn)
{
	const int pc = GemRB::GameGetSelectedPCSingle();

	if (GemRB::IsDraggingItem()) {
		const std::optional<GemRB::SlotItem> dragItem = GemRB::GetSlotItem(0, 0);
		const std::optional<GemRB::SlotTypeInfo> SlotType = UpdateSlot(pc, int(GetValue(btn)) - 1);
		if (!dragItem || !SlotType) return;

		Button* button = static_cast<Button*>(btn);
		if (GemRB::CanUseItemType(SlotType->Type, dragItem->ItemResRef)) {
			SetState(button, IE_GUI_BUTTON_SELECTED);
		} else {
			SetState(button, IE_GUI_BUTTON_ENABLED);
		}
	}
}

void MouseLeaveSlot(Control* btn)
{
	const int pc = GemRB::GameGetSelectedPCSingle();
	UpdateSlot(pc, int(GetValue(btn)) - 1);
}

void MouseEnterGround(Control* btn)
{
	if (GemRB::IsDraggingItem()) {
		SetState(static_cast<Button*>(btn), IE_GUI_BUTTON_SELECTED);
	}
}

void MouseLeaveGround(Control* btn)
{
	if (GemRB::IsDraggingItem()) {
		SetState(static_cast<Button*>(btn), IE_GUI_BUTTON_FAKEPRESSED);
	}
}

// PST uses a button, IWD2 two types, the rest are the same with two labels
void SetEncumbranceLabels(Window* window, ScriptingId ControlID, ScriptingId Control2ID, int pc)
{
	// Displays the encumbrance as a ratio of current to maximum.

	// encumbrance
	const int encumbrance = GemRB::GetPlayerStat(pc, IE_ENCUMBRANCE);
	const int maxEncumb = GemRB::GetMaxEncumbrance(pc);

	Control* control = GetControl(window, ControlID);
	Control* control2 = nullptr;
	if (GameCheck::IsPST()) {
		// FIXME: there should be a space before LB symbol (':') - but there is no frame for it and our doesn't cut it
		SetText(control, ToString(encumbrance) + u":\n\n" + ToString(maxEncumb) + u":");
	} else if (GameCheck::IsIWD2() && !Control2ID) {
		SetText(control, ToString(encumbrance) + u"/" + ToString(maxEncumb) + GemRB::GetString(ieStrRef(39537)));
	} else {
		SetText(control, ToString(encumbrance) + u":");
		if (!Control2ID) { // shouldn't happen
			Log(LogLevel::Message, "GUIScript", "Missing second control parameter to SetEncumbranceLabels!");
			return;
		}
		control2 = GetControl(window, Control2ID);
		SetText(control2, ToString(maxEncumb) + u":");
	}

	const double ratio = double(encumbrance) / maxEncumb;
	if (GameCheck::IsIWD2() || GameCheck::IsPST()) {
		if (ratio > 1.0) {
			SetColor(control, Color(255, 0, 0, 255));
		} else if (ratio > 0.8) {
			SetColor(control, Color(255, 255, 0, 255));
		} else {
			SetColor(control, Color(255, 255, 255, 255));
		}

		if (control2) {
			SetColor(control2, Color(255, 0, 0, 255));
		}
	} else {
		if (ratio > 1.0) {
			SetFont(control, "NUMBER3");
		} else if (ratio > 0.8) {
			SetFont(control, "NUMBER2");
		} else {
			SetFont(control, "NUMBER");
		}
	}
}

}

// ---- bg2/GUIINV.py ----
namespace GUIINV {

static void RefreshInventoryWindow(Window* window);

static void InitInventoryWindow(Window* window)
{
	// Opens the inventory window.
	PaperDoll::StanceAnim = "G11";

	AddAlias(window, "WIN_INV");

	// info label, game paused, etc
	Control* feedback;
	if (GameCheck::IsBGEE() || GameCheck::IsBG2EE()) {
		// text area instead of label
		feedback = GetControl(window, 64);
	} else {
		feedback = GetControl(window, 0x1000003f);
	}
	AddAlias(feedback, "MsgSys", 1);
	SetText(feedback, String());

	//ground items scrollbar
	Control* scrollBar = GetControl(window, 66);
	SetAction(scrollBar, [window](Control*) { RefreshInventoryWindow(window); }, Control::ValueChange);

	//Ground Item
	for (int i = 0; i < 5 + GameCheck::IsAnyEE() * 3; ++i) {
		Button* button = GetControl<Button>(window, ScriptingId(i + 68));
		SetAction(button, InventoryCommon::MouseEnterGround, Control::HoverBegin);
		SetAction(button, InventoryCommon::MouseLeaveGround, Control::HoverEnd);
		SetSprites(button, "STONSLOT", 0, 0, 2, 4, 3);
	}

	//major & minor clothing color
	Button* button = GetControl<Button>(window, 62);
	SetSprites(button, "INVBUT", 0, 0, 1, 0, 0);
	SetFlags(button, IE_GUI_BUTTON_PICTURE, BitOp::OR);
	OnPress(button, [](Control*) { PaperDoll::SelectPickerColor(IE_MAJOR_COLOR); });
	SetTooltip(button, ieStrRef(12007));

	button = GetControl<Button>(window, 63);
	SetSprites(button, "INVBUT", 0, 0, 1, 0, 0);
	SetFlags(button, IE_GUI_BUTTON_PICTURE, BitOp::OR);
	OnPress(button, [](Control*) { PaperDoll::SelectPickerColor(IE_MINOR_COLOR); });
	SetTooltip(button, ieStrRef(12008));

	//portrait
	button = GetControl<Button>(window, 50);
	SetState(button, IE_GUI_BUTTON_LOCKED);
	SetFlags(button, IE_GUI_BUTTON_NO_IMAGE | IE_GUI_BUTTON_PICTURE, BitOp::SET);
	SetAction(button, InventoryCommon::OnAutoEquip, Control::DragDropDest);

	//encumbrance
	button = GetControl<Button>(window, 67);
	Region frame = GetFrame(button);
	frame.x = frame.y = 0;
	CreateLabel(button, 0x10000043, frame, "NUMBER", u"0:", IE_FONT_ALIGN_LEFT | IE_FONT_ALIGN_TOP | IE_FONT_SINGLE_LINE);
	CreateLabel(button, 0x10000044, frame, "NUMBER", u"0:", IE_FONT_ALIGN_RIGHT | IE_FONT_ALIGN_BOTTOM | IE_FONT_SINGLE_LINE);

	// armor class handled on refresh

	// hp current
	SetTooltip(GetControl(window, 0x10000039), ieStrRef(17184));

	// hp max
	SetTooltip(GetControl(window, 0x1000003a), ieStrRef(17378));

	// TODO: ee, by default ees load the dragging window, where stats are
	// displayed before and after equipping an item
	// loading the normal INVSTATS bam as an overlay is done by ui.menu,
	// which also takes care of the missing bg of the AC/HP/THAC0/damage buttons

	const int SlotCount = GemRB::GetSlotTypeCount();
	for (int slot = 0; slot < SlotCount; ++slot) {
		const GemRB::SlotTypeInfo SlotType = GemRB::GetSlotType(slot + 1);
		if (SlotType.ID) {
			button = GetControl<Button>(window, ScriptingId(SlotType.ID));
			SetAction(button, InventoryCommon::MouseEnterSlot, Control::HoverBegin);
			SetAction(button, InventoryCommon::MouseLeaveSlot, Control::HoverEnd);
			SetVarAssoc(button, "ItemButton", Control::value_t(slot + 1));
			//keeping 2 in the original place, because it is how
			//the gui resource has it, but setting the other cycles
			SetSprites(button, "STONSLOT", 0, 0, 2, 4, 3);
		}
	}

	GemRB::SetVar("TopIndex", 0);
}

static void UpdateInventoryWindow(Window* window)
{
	// Redraws the inventory window and resets TopIndex.
	SetWindowAction(window, [](Window* w) { InventoryCommon::InventoryClosed(w); }, Window::Closed);
	const int pc = GemRB::GameGetSelectedPCSingle();
	int Count;
	if (GemRB::GetPlayerStat(pc, IE_STATE_ID) & STATE_DEAD) {
		Count = 0;
	} else {
		const GemRB::ContainerInfo container = GemRB::GetContainer(pc, true);
		Count = std::max(0, container.ItemCount - 4);
	}
	Control* scrollBar = GetControl(window, 66);
	SetVarAssoc(scrollBar, "TopIndex", Control::value_t(GemRB::GetVar("TopIndex")), 0, Control::value_t(Count));
	RefreshInventoryWindow(window);
	//populate inventory slot controls
	const int SlotCount = GemRB::GetSlotTypeCount();

	for (int i = 0; i < SlotCount; ++i) {
		InventoryCommon::UpdateSlot(pc, i);
	}
}

static void RefreshInventoryWindow(Window* window)
{
	// Partial redraw without resetting TopIndex.
	const int pc = GemRB::GameGetSelectedPCSingle();

	// name
	SetText(GetControl(window, 0x10000032), GemRB::GetPlayerName(pc, 0));

	// class
	SetText(GetControl(window, 0x10000042), GUICommon::GetActorClassTitle(pc));

	// portrait
	Button* button = GetControl<Button>(window, 50);
	std::map<unsigned int, int> stats = PaperDoll::ColorStatsFromPC(pc);
	// disable coloring and equipment for non-humanoid dolls (shapes/morphs, mod additions)
	// ... which doesn't include ogres and flinds, who are also clown-colored
	// if one more exception needs to be added, rather externalise this to a new pdolls.2da flags column
	const int animID = GemRB::GetPlayerStat(pc, IE_ANIMATION_ID);
	if ((animID < 0x5000 || animID >= 0x7000 || animID == 0x6404) && (animID != 0x8000 && animID != 0x9000)) {
		stats[IE_METAL_COLOR] = -1;
	}
	SetPLT(button, PaperDoll::GetActorPaperDoll(pc), stats, 0);
	// disable equipment for flinds and ogres and Sarevok (Recovery Mod)
	if (animID == 0x8000 || animID == 0x9000 || animID == 0x6404) {
		stats[IE_METAL_COLOR] = -1;
	}

	const std::string row = std::format("0x{:04X}", animID);
	const std::string size = CommonTables::Pdolls->QueryField(row, "SIZE");

	if (stats[IE_METAL_COLOR] != -1) {
		PaperDoll::SetupEquipment(pc, button, size, stats);
	}

	// encumbrance
	InventoryCommon::SetEncumbranceLabels(window, 0x10000043, 0x10000044, pc);

	// armor class
	GUICommon::DisplayAC(pc, window, 0x10000038);

	// hp current
	const int hp = GemRB::GetPlayerStat(pc, IE_HITPOINTS);
	Control* label = GetControl(window, 0x10000039);
	SetText(label, ToString(hp));
	SetTooltip(label, ieStrRef(17184));

	// hp max
	const int hpmax = GemRB::GetPlayerStat(pc, IE_MAXHITPOINTS);
	label = GetControl(window, 0x1000003a);
	SetText(label, ToString(hpmax));
	SetTooltip(label, ieStrRef(17378));

	// party gold
	SetText(GetControl(window, 0x10000040), ToString(GemRB::GameGetPartyGold()));

	button = GetControl<Button>(window, 62);
	int color = GemRB::GetPlayerStat(pc, IE_MAJOR_COLOR, true) & 0xFF;
	SetBAM(button, "COLGRAD", 0, 0, color);

	button = GetControl<Button>(window, 63);
	color = GemRB::GetPlayerStat(pc, IE_MINOR_COLOR, true) & 0xFF;
	SetBAM(button, "COLGRAD", 0, 0, color);

	// update ground inventory slots
	if (GemRB::GetPlayerStat(pc, IE_STATE_ID) & STATE_DEAD) {
		GUICommon::AdjustWindowVisibility(window, pc, false);
		return;
	}

	const int TopIndex = int(GemRB::GetVar("TopIndex"));
	for (int i = 0; i < 5 + GameCheck::IsAnyEE() * 3; ++i) {
		button = GetControl<Button>(window, ScriptingId(i + 68));
		const std::optional<GemRB::ContainerItem> slot = GemRB::GetContainerItem(pc, i + TopIndex);
		if (GemRB::IsDraggingItem()) {
			SetState(button, IE_GUI_BUTTON_FAKEPRESSED);
		} else if (!slot) {
			SetState(button, IE_GUI_BUTTON_LOCKED);
		} else {
			SetState(button, IE_GUI_BUTTON_ENABLED);
		}

		SetAction(button, InventoryCommon::OnDragItemGround, Control::DragDropDest);

		if (!slot) {
			OnPress(button, nullptr);
			OnRightPress(button, nullptr);
			OnShiftPress(button, nullptr);
			OnDoublePress(button, nullptr);
		} else {
			button->SetValue(Control::value_t(i + TopIndex));
			SetAction(button, InventoryCommon::OnDragItemGround, Control::DragDropCreate);
			OnPress(button, InventoryCommon::OnDragItemGround);
			OnRightPress(button, InventoryCommon::OpenGroundItemInfoWindow);
			OnShiftPress(button, InventoryCommon::OpenGroundItemAmountWindow);
			OnDoublePress(button, InventoryCommon::OpenGroundItemAmountWindow);
		}

		std::optional<GemRB::SlotItem> asSlot;
		if (slot) {
			GemRB::SlotItem s;
			s.ItemResRef = slot->ItemResRef;
			s.Usages = slot->Usages;
			s.Flags = slot->Flags;
			asSlot = s;
		}
		InventoryCommon::UpdateInventorySlot(pc, button, asSlot, "ground");
	}

	// making window visible/shaded depending on the pc's state
	GUICommon::AdjustWindowVisibility(window, pc, false);
}

static GUICommonWindows::TopWinLoader& ToggleLoader()
{
	static GUICommonWindows::TopWinLoader loader = GUICommonWindows::CreateTopWinLoader(2, "GUIINV", GUICommonWindows::ToggleWindow, InitInventoryWindow, UpdateInventoryWindow, true);
	return loader;
}

static GUICommonWindows::TopWinLoader& OpenLoader()
{
	static GUICommonWindows::TopWinLoader loader = GUICommonWindows::CreateTopWinLoader(2, "GUIINV", GUICommonWindows::OpenWindowOnce, InitInventoryWindow, UpdateInventoryWindow, true);
	return loader;
}

Window* ToggleInventoryWindow(Control* btn)
{
	return ToggleLoader()(btn);
}

Window* OpenInventoryWindow(Control* btn)
{
	return OpenLoader()(btn);
}

}

}
