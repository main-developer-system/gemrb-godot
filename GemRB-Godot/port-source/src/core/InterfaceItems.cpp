// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Interface.cpp, the item half: Roll, the random item tables (randitem.2da),
// ReadItem, SanitizeItem and ResolveRandomItem, copied whole.
#include "Interface.h"

#include "Game.h"
#include "GameData.h"
#include "Inventory.h"
#include "Item.h"
#include "Log.h"
#include "Tables.h"

namespace ie {

int Interface::Roll(int dice, int size, int add) const
{
	if (dice < 1) {
		return add;
	}
	if (size < 1) {
		return add;
	}
	if (dice > 100) {
		return add + dice * size / 2;
	}
	for (int i = 0; i < dice; i++) {
		add += RAND(1, size);
	}
	return add;
}


bool Interface::ReadItemTable(const ResRef& TableName, const std::string& Prefix)
{
	auto tab = core->gamedata->LoadTable(TableName);
	if (!tab) {
		return false;
	}

	TableMgr::index_t i = tab->GetRowCount();
	for (TableMgr::index_t j = 0; j < i; j++) {
		ResRef ItemName;
		if (!Prefix.empty()) {
			ItemName.Format("{}{:02d}", Prefix, (j + 1) % 100);
		} else {
			ItemName = tab->GetRowName(j);
		}

		TableMgr::index_t l = tab->GetColumnCount(j);
		if (l < 1) continue;
		int cl = atoi(tab->GetColumnName(0).c_str());
		std::vector<ResRef> refs;
		for (TableMgr::index_t k = 0; k < l; k++) {
			refs.push_back(tab->QueryField(j, k));
		}
		RtRows.emplace(ItemName, ItemList(std::move(refs), cl));
	}
	return true;
}

bool Interface::ReadRandomItems()
{
	//rt norm or rt fury
	ieDword difflev = GetDictionary().Get("Nightmare Mode", 0);
	RtRows.clear();

	auto tab = core->gamedata->LoadTable("randitem");
	if (!tab) {
		return false;
	}
	if (difflev >= tab->GetColumnCount()) {
		difflev = tab->GetColumnCount() - 1;
	}

	//the gold item
	GoldResRef = tab->QueryField(size_t(0), size_t(0));
	if (GoldResRef[0] == '*') {
		return false;
	}
	ResRef randTreasureRef = tab->QueryField(1, difflev);
	int i = atoi(randTreasureRef.c_str());
	if (i < 1) {
		ReadItemTable(randTreasureRef, ""); //reading the table itself
		return true;
	}
	if (i > 5) {
		i = 5;
	}
	while (i--) {
		randTreasureRef = tab->QueryField(2 + i, difflev);
		ReadItemTable(randTreasureRef, tab->GetRowName(2 + i));
	}
	return true;
}


CREItem* Interface::ReadItem(DataStream* str) const
{
	CREItem* itm = new CREItem();
	if (ReadItem(str, itm)) return itm;
	delete itm;
	return nullptr;
}

CREItem* Interface::ReadItem(DataStream* str, CREItem* itm) const
{
	str->ReadResRef(itm->ItemResRef);
	str->ReadWord(itm->Expired);
	// if the party is read from the GAM while the Game isn't installed yet,
	// later call to Game::ResolveItemExpiry will handle that
	const Game* curGame = GetGame();
	if (curGame) {
		itm->ResolveExpiry(curGame->GameTime / Time.hour_size);
	}

	str->ReadWord(itm->Usages[0]);
	str->ReadWord(itm->Usages[1]);
	str->ReadWord(itm->Usages[2]);
	str->ReadDword(itm->Flags);

	// iwds used the second gold charge for extra loot randomisation
	if (itm->Usages[1] > 0 && !core->config.UseAsLibrary && itm->ItemResRef == core->GoldResRef) {
		itm->Usages[0] += core->Roll(1, itm->Usages[1], -1);
		itm->Usages[1] = 0;
	}

	if (ResolveRandomItem(itm)) {
		SanitizeItem(itm);
		return itm;
	}
	return nullptr;
}

// set charge counters for non-rechargeable items if their charge is zero
// set charge counters for items not using charges to one
static void SanitizeCharges(CREItem* item, const Item* itm)
{
	if (core->config.UseAsLibrary) return;

	for (size_t i = 0; i < item->Usages.size(); i++) {
		const ITMExtHeader* h = itm->GetExtHeader(i);
		// skip for example bg1 scrl2k with an empty extended header
		// skip for example bg1 hamm03 with just a regular melee extended header
		if (!h || h->features.empty() || h->AttackType != ITEM_AT_MAGIC) {
			// there's a bg1 dagg01 in one of the mpsave inventories with 8 charges
			// skip clearing when testing, so the savegame diff is smaller
			item->Usages[i] = 0;
			continue;
		}

		if (item->Usages[i] != 0 && h->Charges == 0) {
			item->Usages[i] = 1;
			continue;
		}

		// ignore rechargeable items depleted for today
		// bg1 clck08 in the mpsave is an example
		int usedUp = itm->UseCharge(item->Usages, i, false);
		if (usedUp == CHG_NONE || usedUp == CHG_DAY) {
			continue;
		}

		if (item->Usages[i] == 0 && !(h->RechargeFlags & IE_ITEM_RECHARGE)) {
			// HACK: the original (bg2) allows for 0 charged gems
			item->Usages[i] = std::max<ieWord>(1, h->Charges);
		}
	}
}

//Make sure the item attributes are valid
//we don't update all flags here because some need to be set later (like
//unmovable items in containers (e.g. the bg2 portal key) so that they
//can actually be picked up)
void Interface::SanitizeItem(CREItem* item) const
{
	//the stacked flag will be set by the engine if the item is indeed stacked
	//this is to fix buggy saves so TakeItemNum works
	//the equipped bit is also reset
	item->Flags &= ~(IE_INV_ITEM_STACKED | IE_INV_ITEM_EQUIPPED);

	//this is for converting IWD items magic flag
	if ((item->Flags & IE_INV_ITEM_UNDROPPABLE) && HasFeature(GFFlags::MAGICBIT)) {
		item->Flags |= IE_INV_ITEM_MAGICAL;
		item->Flags &= ~IE_INV_ITEM_UNDROPPABLE;
	}
	if (core->HasFeature(GFFlags::NO_UNDROPPABLE)) {
		item->Flags &= ~IE_INV_ITEM_UNDROPPABLE;
	}

	const Item* itm = core->gamedata->GetItem(item->ItemResRef, true);
	if (!itm) return;

	if (itm->Flags & IE_ITEM_NO_DISPEL) item->Flags |= IE_INV_ITEM_NO_DISPEL;
	if (itm->Flags & IE_ITEM_NOT_OFFHAND) item->Flags |= IE_INV_ITEM_NOT_OFFHAND;
	if (itm->Flags & IE_ITEM_ADAMANTINE) item->Flags |= IE_INV_ITEM_ADAMANTINE;

	item->MaxStackAmount = itm->MaxStackAmount;
	//if item is stacked mark it as so
	if (itm->MaxStackAmount) {
		item->Flags |= IE_INV_ITEM_STACKED;
		if (item->Usages[0] == 0) {
			item->Usages[0] = 1;
		}
	} else {
		SanitizeCharges(item, itm);
	}

	// simply adding the item flags to the slot
	if (HasFeature(GFFlags::MAGICBIT)) {
		item->Flags |= (itm->Flags & ~IE_ITEM_MAGICAL) << 8; // handled above
	} else {
		item->Flags |= itm->Flags << 8;
	}
	// some slot flags might be affected by the item flags
	if (!(item->Flags & IE_INV_ITEM_CRITICAL)) {
		item->Flags |= IE_INV_ITEM_DESTRUCTIBLE;
	}

	// pst has no stolen flag, but "steel" in its place
	if ((item->Flags & IE_INV_ITEM_STOLEN2) && !HasFeature(GFFlags::PST_STATE_FLAGS)) {
		item->Flags |= IE_INV_ITEM_STOLEN;
	}

	// auto identify basic items
	if (!itm->LoreToID) {
		item->Flags |= IE_INV_ITEM_IDENTIFIED;
	}

	core->gamedata->FreeItem(itm, item->ItemResRef, false);
}

// special iwd logic for random loot UP entries
static ResRef UpgradeRandomItem(const ResRef& pickedItem, const ResRef& workResRef)
{
	static const std::string upgradeProgressionStr = "lmrvvvvv";
	ResRef inputResRef = workResRef;
	inputResRef = ResRef(inputResRef.Str()); // StringToLower: ResRefs are lowercase already
	uint8_t nameLength = inputResRef.length();
	char lastCharInInput = inputResRef[nameLength - 1];
	int currentTierIndex = int(upgradeProgressionStr.find_first_of(lastCharInInput));
	if (currentTierIndex == -1) {
		// invalid tier
		return inputResRef;
	}

	char lastCharInSelected = pickedItem[pickedItem.length() - 1];
	int upgradeAmount;
	switch (lastCharInSelected) {
		case '1':
		case '2':
		case '3':
			upgradeAmount = lastCharInSelected - '3' + 3;
			break;
		case 'P':
		case 'p':
			if (pickedItem.length() == 2) {
				// was just "up"
				upgradeAmount = 1;
				break;
			}
			// intentional fallthrough
		default:
			// invalid input
			return inputResRef;
	}

	char targetUpgradeTier = upgradeProgressionStr[currentTierIndex + upgradeAmount];
	if (lastCharInInput != targetUpgradeTier) {
		// replace last character in inputResRef to upgraded tier
		inputResRef[nameLength - 1] = targetUpgradeTier;
	}
	return inputResRef;
}

//This function generates random items based on the randitem.2da file
//there could be a loop, but we don't want to freeze, so there is a limit
// table entries are either:
// - working items
// - working items with a *N suffix, setting the stack count (eg. BOLT04*5)
// - references to other random tables to be resolved (eg. RNDMAG02 meaning the second row of RNDMAG.2da)
// - numbers only — gold amount
// - "UP", which causes a pick from one of the next rows (RT01_L -> RT01_M -> RT01_R -> RT01_V)
bool Interface::ResolveRandomItem(CREItem* itm) const
{
	if (RtRows.empty() || core->config.UseAsLibrary) return true;

	auto pickFromRow = [this](const ResRef& itemRef) {
		const ItemList& itemList = RtRows.at(itemRef);
		int idx;
		if (itemList.WeightOdds) {
			// instead of 1d19 we calculate with 2d10 (which also has 19 possible values)
			idx = Roll(2, (int(itemList.ResRefs.size()) + 1) / 2, -2);
		} else {
			idx = Roll(1, int(itemList.ResRefs.size()), -1);
		}
		return itemList.ResRefs[idx];
	};

	for (int loop = 0; loop < 10; loop++) {
		if (RtRows.count(itm->ItemResRef) == 0) {
			const Item* item = core->gamedata->GetItem(itm->ItemResRef, true);
			if (!item) {
				Log(LogLevel::Error, "Interface", "Nonexistent random item (bad table entry) detected: {}", itm->ItemResRef);
				return false;
			}
			// try detecting malformed / placeholder items, present in iwd2
			core->gamedata->FreeItem(item, itm->ItemResRef, false);
			return item->ItemName != ieStrRef::INVALID || item->ItemNameIdentified != ieStrRef::INVALID || item->ItemType || item->GetExtHeader(0);
		}

		ResRef pickedItem = pickFromRow(itm->ItemResRef);
		uint8_t nameLength = itm->ItemResRef.length();
		if (pickedItem == "UP" && nameLength > 2 && itm->ItemResRef[nameLength - 2] == '_') {
			ResRef newItem = UpgradeRandomItem(pickedItem, itm->ItemResRef);
			if (newItem == pickedItem) return false;
			pickedItem = pickFromRow(newItem);
		}

		// Explode to ResRef, so that there is a null terminator for strtounsigned
		std::vector<ResRef> parts;
		for (const auto& part : Explode(pickedItem.Str(), '*', 1)) parts.emplace_back(part);
		ieWord diceSides;
		bool isGold = false;
		bool stacked = false;
		if (parts.size() > 1) {
			// create a stack
			stacked = true;
			diceSides = strtounsigned<ieWord>(parts[1].c_str(), nullptr, 10);
		} else {
			// gold or regular item (can have leading digits)
			char* endptr;
			diceSides = strtounsigned<ieWord>(parts[0].c_str(), &endptr, 10);
			if (!*endptr) {
				isGold = true;
			}
		}

		if (isGold) {
			itm->ItemResRef = GoldResRef;
			itm->Usages[0] = diceSides;
		} else if (parts[0] == "no_drop") {
			return false;
		} else {
			itm->ItemResRef = parts[0];
			if (stacked) { // at minimum iwd2 needs us to not overwrite the charges set in the creitem
				itm->Usages[0] = RAND<ieWord>(1, diceSides);
			}
		}
	}
	Log(LogLevel::Error, "Interface", "Loop detected while generating random item: {}", itm->ItemResRef);
	return false;
}

int Interface::CanMoveItem(const CREItem* item) const
{
	//This is an inventory slot, switch to IE_ITEM_* if you use Item
	if (item->Flags & IE_INV_ITEM_UNDROPPABLE && !HasFeature(GFFlags::NO_DROP_CAN_MOVE)) {
		return 0;
	}
	//not gold, we allow only one single coin ResRef, this is good
	//for all of the original games
	if (GoldResRef != item->ItemResRef) {
		return -1;
	}
	//gold, returns the gold value (stack size)
	return item->Usages[0];
}

} // namespace ie
