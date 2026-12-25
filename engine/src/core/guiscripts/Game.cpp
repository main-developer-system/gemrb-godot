// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/bg2/Game.py: GameExpansion brings a game up to Throne of Bhaal, with
// CharGenEnd.py's GiveEquipment and the bindings they call. EnterGame is in GUIWORLD.cpp.
#include "Common.h" // Clamp, before EnumIndex uses it
#include "CharGen.h"

#include "Game.h"
#include "GameData.h"
#include "Interface.h"
#include "Log.h"
#include "SClassID.h"
#include "WorldMap.h"
#include "ie_stats.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <stdexcept>

namespace ie::gs {

namespace GemRB {

// GemRB_AddNewArea
void AddNewArea(const ResRef& table)
{
	AutoTable newarea = core->gamedata->LoadTable(table);
	if (!newarea) throw std::runtime_error("AddNewArea: 2da not found!");

	WorldMap* wmap = core->GetWorldMap();
	if (!wmap) throw std::runtime_error("AddNewArea: no worldmap loaded!");

	const auto rows = newarea->GetRowCount();
	for (TableMgr::index_t i = 0; i < rows; ++i) {
		const ResRef area(newarea->QueryField(i, 0));
		const ieVariable script(newarea->QueryField(i, 1));
		const int flags = newarea->QueryFieldSigned<int>(i, 2);
		const int icon = newarea->QueryFieldSigned<int>(i, 3);
		const int locx = newarea->QueryFieldSigned<int>(i, 4);
		const int locy = newarea->QueryFieldSigned<int>(i, 5);
		const int label = newarea->QueryFieldSigned<int>(i, 6);
		const int name = newarea->QueryFieldSigned<int>(i, 7);
		const ResRef ltab(newarea->QueryField(i, 8));
		EnumArray<WMPDirection, ieDword> links;
		links[WMPDirection::NORTH] = newarea->QueryFieldUnsigned<ieDword>(i, 9);
		links[WMPDirection::EAST] = newarea->QueryFieldUnsigned<ieDword>(i, 10);
		links[WMPDirection::SOUTH] = newarea->QueryFieldUnsigned<ieDword>(i, 11);
		links[WMPDirection::WEST] = newarea->QueryFieldUnsigned<ieDword>(i, 12);
		//this is the number of links in the 2da, we don't need it
		const int linksto = newarea->QueryFieldSigned<int>(i, 13);

		unsigned int local = 0;
		int linkcnt = wmap->GetLinkCount();
		EnumArray<WMPDirection, ieDword> indices;
		for (WMPDirection dir : EnumIterator<WMPDirection>()) {
			indices[dir] = linkcnt;
			linkcnt += links[dir];
			local += links[dir];
		}
		const unsigned int total = linksto + local;

		AutoTable newlinks = core->gamedata->LoadTable(ltab);
		if (!newlinks || total != newlinks->GetRowCount()) throw std::runtime_error("AddNewArea: invalid links 2da!");

		WMPAreaEntry entry;
		entry.AreaName = area;
		entry.AreaResRef = area;
		entry.ScriptName = script;
		entry.SetAreaStatus(flags, BitOp::SET);
		entry.IconSeq = icon;
		entry.pos.x = locx;
		entry.pos.y = locy;
		entry.LocCaptionName = ieStrRef(label);
		entry.LocTooltipName = ieStrRef(name);
		entry.LoadScreenResRef.Reset();
		entry.AreaLinksIndex = std::move(indices);
		entry.AreaLinksCount = std::move(links);

		const int newAreaIdx = wmap->GetEntryCount(); // once we add it in the next line
		wmap->AddAreaEntry(std::move(entry));
		for (unsigned int j = 0; j < total; j++) {
			const ResRef larea(newlinks->QueryField(j, 0));
			const int lflags = newlinks->QueryFieldSigned<int>(j, 1);
			const ieVariable ename(newlinks->QueryField(j, 2));
			const int distance = newlinks->QueryFieldSigned<int>(j, 3);
			const int encprob = newlinks->QueryFieldSigned<int>(j, 4);
			std::array<ResRef, 5> enc;
			for (int k = 0; k < 5; k++) {
				enc[k] = ResRef(newlinks->QueryField(i, 5 + k)); // the row is the area's, as in GemRB
			}
			const WMPDirection linktodir = EnumIndex<WMPDirection>(newlinks->QueryFieldUnsigned<under_t<WMPDirection>>(j, 10));

			size_t areaIndex;
			const WMPAreaEntry* oarea = wmap->GetArea(larea, areaIndex);
			if (!oarea || linktodir == WMPDirection::count) throw std::runtime_error("AddNewArea: cannot establish area link!");

			WMPAreaLink link;
			link.DestEntryPoint = ename;
			link.DistanceScale = distance;
			link.DirectionFlags = lflags;
			link.EncounterChance = encprob;
			for (int k = 0; k < 5; k++) {
				if (IsStar(enc[k])) {
					link.EncounterAreaResRef[k].Reset();
				} else {
					link.EncounterAreaResRef[k] = enc[k];
				}
			}

			//first come the local links, then 'links to' this area
			// if the LINKTO_DIR column has a *, ignore it
			if (j < local && linktodir != WMPDirection::NONE) {
				link.AreaIndex = newAreaIdx;
				//linktodir may need translation
				wmap->InsertAreaLink(areaIndex, linktodir, std::move(link));
			} else {
				link.AreaIndex = static_cast<ieDword>(areaIndex);
				wmap->AddAreaLink(std::move(link));
			}
		}
	}
}

}

// ---- CharGenEnd.py ----
static void GiveEquipment(int MyChar, int KitIndex)
{
	// get the kit (or use class if no kit) to load the start table
	std::string EquipmentColName = GUICommon::GetKitRowName(MyChar, true, KitIndex);
	// sorcerers are missing from the table, use the mage equipment instead
	if (EquipmentColName == "SORCERER") EquipmentColName = "MAGE";

	AutoTable EquipmentTable = Cell::Load("25stweap");

	// a map of slots in the table to the real slots
	// SLOT_BAG is invalid, so use the inventory (first occurrence)
	// SLOT_INVENTORY: use -1 instead, that's what CreateItem expects
	static constexpr std::array<int, 20> RealSlots { SLOT_ARMOUR, SLOT_SHIELD, SLOT_HELM, -1, SLOT_RING,
							 SLOT_RING, SLOT_CLOAK, SLOT_BOOT, SLOT_AMULET, SLOT_GLOVE,
							 SLOT_BELT, SLOT_QUIVER, SLOT_QUIVER, SLOT_QUIVER,
							 SLOT_ITEM, SLOT_ITEM, SLOT_ITEM, SLOT_WEAPON, SLOT_WEAPON, SLOT_WEAPON };
	int inventory_exclusion = 0;

	//loop over rows - item slots
	const int rows = int(EquipmentTable->GetRowCount());
	for (int slot = 0; slot < rows; ++slot) {
		std::string item_resref = Cell::Str(EquipmentTable, slot, EquipmentColName);

		// no item - go to next
		if (item_resref == "*") continue;

		// the table has typos for kitted bard's armor
		if (item_resref == "LEATH14") item_resref = "LEAT14";

		// get empty slots of the requested type
		const int wanted = RealSlots.at(size_t(slot));
		std::vector<int> realslot = GemRB::GetSlots(MyChar, wanted, -1);
		if (wanted == SLOT_WEAPON && !realslot.empty()) {
			// exclude the shield slot, so the offhand stays empty
			realslot.erase(realslot.begin());
		}

		// fallback to the inventory
		if (realslot.empty()) realslot = GemRB::GetSlots(MyChar, -1, -1);
		if (realslot.empty()) { // this shouldn't happen!
			Log(LogLevel::Error, "GUIScript", "Eeek! No free slots for {}", item_resref);
			continue;
		}

		// if an item contains a comma, the rest of the value is the stack
		int count = 0;
		if (const auto comma = item_resref.find(','); comma != std::string::npos) {
			count = std::stoi(item_resref.substr(comma + 1));
			item_resref.resize(comma);
		}
		const ResRef ref(item_resref);

		// skip items already there (imported chars)
		if (GemRB::GetActor(MyChar)->inventory.FindItem(ref, IE_INV_ITEM_UNDROPPABLE) != -1) continue;

		int targetslot = realslot[0];
		const auto item = GemRB::GetItem(ref);
		if (!item) {
			Log(LogLevel::Error, "GUIScript", "Error: could not find item {} that is listed in 25stweap.2da", item_resref);
			continue;
		}

		if (inventory_exclusion & item->Exclusion) {
			// oops, too many magic items to equip, so just dump it to the inventory
			const std::vector<int> pack = GemRB::GetSlots(MyChar, -1, -1);
			if (pack.empty()) throw std::runtime_error("GiveEquipment: the inventory is full");
			targetslot = pack[0];
		} else {
			// if there are no free slots, CreateItem will create the item on the ground
			for (size_t i = 1; i < realslot.size() && !GemRB::CanUseItemType(GemRB::GetSlotType(targetslot, MyChar).Type, ref, MyChar); ++i) {
				targetslot = realslot[i];
			}
		}

		GemRB::CreateItem(MyChar, ref, targetslot, count, 0, 0);
		GemRB::ChangeItemFlag(MyChar, targetslot, IE_INV_ITEM_IDENTIFIED, BitOp::OR);
		inventory_exclusion |= item->Exclusion;
	}
}

namespace Game {

static void RemoveCompanion(int idx, int strref)
{
	GemRB::DisplayString(ieStrRef(strref), Color(0xf5, 0xf5, 0x96, 255)); // RemoveColor
	//WARNING:multiple strings are executed in reverse order
	GemRB::ExecuteString("ApplySpellRES(\"destself\",myself)", idx);
	GemRB::ExecuteString("GivePartyAllEquipment()", idx);
}

// replace bhaal powers with the improved versions
// or add the new ones, since soa transitioners lost them in hell
// abstart.2da was not updated for tob
static void FixInnates(int pc)
{
	// adds the spell: SPIN822 (slayer change) if needed
	if (Spellbook::HasSpell(pc, IE_SPELL_TYPE_INNATE, 1, "SPIN822") == -1) {
		GemRB::LearnSpell(pc, "SPIN822", LS_MEMO);
	}

	// apply starting (alignment dictated) abilities (just to be replaced later)
	const auto AlignmentAbbrev = CommonTables::Aligns->FindTableValue("VALUE", long(GemRB::GetPlayerStat(pc, IE_ALIGNMENT)));
	GUICommon::AddClassAbilities(pc, "abstart", 6, 6, AlignmentAbbrev == TableMgr::npos ? -1 : int(AlignmentAbbrev));

	// some old/new pairs are the same, so we can skip them
	// all the innates are doubled
	static constexpr std::array<std::pair<const char*, const char*>, 4> pairs { { { "SPIN101", "SPIN200" }, { "SPIN102", "SPIN201" }, { "SPIN104", "SPIN202" }, { "SPIN105", "SPIN203" } } };
	for (const auto& [oldSpell, newSpell] : pairs) {
		if (GemRB::RemoveSpell(pc, ResRef(oldSpell))) {
			Spellbook::LearnSpell(pc, ResRef(newSpell), IE_SPELL_TYPE_INNATE, 3, 2, LS_MEMO);
		}
	}
}

//do all the stuff not done yet
static void FixProtagonist(int idx)
{
	const std::string ClassName = GUICommon::GetClassRowName(idx);

	// fresh tob game? Grant all the equipment if we're not importing a pc (they get a poorer bag, but only if low-level enough)
	if (!GemRB::GetVar("oldgame") && !GemRB::GetVar("ImportedChar")) {
		GiveEquipment(idx, GUICommon::GetKitIndex(idx));
		FixInnates(idx);
		return;
	}

	// prepare to adjust the XP to the minimum if it is lower than what new characters start with
	// but don't let dualclassed characters get more xp than the rest
	long XP = GemRB::GetPlayerStat(idx, IE_XP);
	const long XP2 = Cell::Int(CommonTables::ClassSkills, ClassName, "STARTXP2");
	const auto Dual = GUICommon::IsDualClassedDetailed(idx);
	if (Dual.status > 0) {
		const int OldLevel = GemRB::GetPlayerStat(idx, GUICommon::IsDualSwap(idx) ? IE_LEVEL2 : IE_LEVEL);
		XP += LUCommon::GetNextLevelExp(OldLevel, Dual.first);
	}

	// only give a few items for transitions from soa or if we're upgrading an imported character
	// give the Amulet of Seldarine to the pc's first empty inventory slot
	const std::vector<int> invslot = GemRB::GetSlots(idx, -1, -1);
	GemRB::CreateItem(idx, "AMUL27", invslot.at(0), 1, 0, 0);
	GemRB::ChangeItemFlag(idx, invslot[0], IE_INV_ITEM_IDENTIFIED, BitOp::OR);

	// adjust the XP and set a hardcoded difficulty variable to the difference
	if (XP <= XP2) {
		GemRB::SetPlayerStat(idx, IE_XP, XP2);
		GemRB::SetGlobal("XPGIVEN", "GLOBAL", int(XP2 - XP));
		// extra bag of goodies to go along with all that learning
		// bag19b-bag19e are unused and identical
		GemRB::CreateItem(idx, GemRB::GetVar("ImportedChar") ? "BAG19A" : "BAG19", invslot.at(1), 1, 0, 0);
		GemRB::ChangeItemFlag(idx, invslot[1], IE_INV_ITEM_IDENTIFIED, BitOp::OR);
	}

	// FixFamiliar does nothing: fx_familiar_marker upgrades the familiar
	FixInnates(idx);
}

//upgrade savegame to next version
void GameExpansion()
{
	if (GameCheck::IsBGEE()) return;

	const auto version = core->GetGame()->Expansion;
	if (version < 3) {
		GemRB::GameSetReputation(100);
	}

	if (!GameCheck::HasTOB()) return;

	// old singleplayer soa or bgt soa/tutorial hybrid
	// bgt reuses the tutorial for its soa mode (playmode==0 is bg1)
	const auto PlayMode = GemRB::GetVarOpt("PlayMode"); // Python's None is not 0
	if (version < 5 && ((PlayMode && *PlayMode == 0) || GameCheck::IsBGT("soa")) && GemRB::GetVar("oldgame")) {
		//upgrade SoA to ToB/SoA
		if (GemRB::GameSetExpansion(4)) {
			GemRB::AddNewArea("xnewarea");
		}
		return;
	}

	if (!GemRB::GameSetExpansion(5)) return;

	//upgrade to ToB only
	GemRB::SetMasterScript("BALDUR25", "WORLDM25");
	for (const char* done : { "INTOB", "HADELLESIMEDREAM1", "HADELLESIMEDREAM2", "HADIMOENDREAM1", "HADSLAYERDREAM", "HADJONDREAM1", "HADJONDREAM2" }) {
		GemRB::SetGlobal(done, "GLOBAL", 1);
	}
	AutoTable PDialogTable = Cell::Load("pdialog");

	for (int idx = GemRB::GetPartySize(); idx > 0; --idx) {
		std::string name = MBStringFromString(GemRB::GetPlayerName(idx, 2)); //scripting name
		std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::toupper(c)); });
		if (name == "NONE") {
			FixProtagonist(idx);
			GemRB::GameSelectPC(idx, true, SELECT_REPLACE);
			continue;
		}

		// change the override script to the new one
		const ResRef newScript(Cell::Str(PDialogTable, name, "25OVERRIDE_SCRIPT_FILE"));
		const ResRef newDialog(Cell::Str(PDialogTable, name, "25JOIN_DIALOG_FILE"));
		Actor* actor = GemRB::GetActor(idx);
		actor->SetScript(newScript, SCR_OVERRIDE, true);
		actor->SetDialog(newDialog);

		if (name == "YOSHIMO") {
			RemoveCompanion(idx, 72046);
		} else if (name == "IMOEN") {
			RemoveCompanion(idx, 72047);
		} else if (name == "EDWIN") {
			GemRB::ApplySpell(idx, "SPIN661");
		} else if (name == "ANOMEN" && GemRB::GetPlayerStat(idx, IE_ALIGNMENT) == 0x12) { //lawful neutral
			GemRB::ApplySpell(idx, "SPIN678");
		}
	}
}

}

}
