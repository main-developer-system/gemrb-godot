// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Interface.cpp: the item type and inventory slot tables (itemtype.2da,
// itemdata.2da, slottype.2da) and the queries on them.

#include "Interface.h"

#include "Actor.h"
#include "DisplayMessage.h"
#include "GameData.h"
#include "Inventory.h"
#include "Item.h"
#include "Log.h"
#include "Tables.h"

#include <stdexcept>

namespace ie {

static const ieWord IDT_FAILURE = 0;
static const ieWord IDT_CRITRANGE = 1;
static const ieWord IDT_CRITMULTI = 2;
static const ieWord IDT_SKILLPENALTY = 3;

static void ThrowException(const std::string& msg)
{
	throw std::runtime_error(msg);
}

void Interface::InitItemTypes()
{
	auto it = core->gamedata->LoadTable("itemtype");
	if (!it) {
		ThrowException("Could not open itemtype table.");
	}
	ItemTypes = it->GetRowCount(); //number of itemtypes

	TableMgr::index_t InvSlotTypes = it->GetColumnCount();
	if (InvSlotTypes > 32) { //bit count limit
		InvSlotTypes = 32;
	}
	//make sure unsigned int is 32 bits
	slotmatrix.resize(ItemTypes);
	for (TableMgr::index_t i = 0; i < ItemTypes; i++) {
		unsigned int value = 0;
		unsigned int k = 1;
		for (TableMgr::index_t j = 0; j < InvSlotTypes; ++j) {
			if (it->QueryFieldSigned<long>(i, j)) {
				value |= k;
			}
			k <<= 1;
		}
		//we let any items in the inventory
		slotmatrix[i] = value | SLOT_INVENTORY;
	}

	//itemtype data stores (armor failure and critical damage multipliers), critical range
	itemtypedata.reserve(ItemTypes);
	for (TableMgr::index_t i = 0; i < ItemTypes; i++) {
		itemtypedata.emplace_back(4);
		//default values in case itemdata is missing (it is needed only for iwd2)
		if (slotmatrix[i] & SLOT_WEAPON) {
			itemtypedata[i][IDT_FAILURE] = 0; // armor malus
			itemtypedata[i][IDT_CRITRANGE] = 20; // crit range
			itemtypedata[i][IDT_CRITMULTI] = 2; // crit multiplier
			itemtypedata[i][IDT_SKILLPENALTY] = 0; // skill check malus
		}
	}
	auto af = core->gamedata->LoadTable("itemdata", true);
	if (af) {
		TableMgr::index_t armcount = af->GetRowCount();
		TableMgr::index_t colcount = af->GetColumnCount();
		for (TableMgr::index_t i = 0; i < armcount; i++) {
			uint16_t itemtype = af->QueryFieldUnsigned<uint16_t>(i, 0);
			if (itemtype < ItemTypes) {
				// we don't need the itemtype column, since it is equal to the position
				for (TableMgr::index_t j = 0; j < colcount - 1; ++j) {
					itemtypedata[itemtype][j] = af->QueryFieldSigned<int>(i, j + 1);
				}
			}
		}
	}

	//slottype describes the inventory structure
	Inventory::Init();
	auto st = core->gamedata->LoadTable("slottype");
	if (!st) {
		ThrowException("Could not open slottype table.");
	}

	SlotTypes = st->GetRowCount();
	//make sure unsigned int is 32 bits
	slotTypes.resize(SlotTypes);
	for (unsigned int row = 0; row < SlotTypes; row++) {
		bool alias;
		ieDword i = strtounsigned<ieDword>(st->GetRowName(row).c_str());
		if (i >= SlotTypes) continue;
		slotTypes[row].slot = i;
		if (slotTypes[i].slotEffects == 100) { // default value of slotEffects - SLOT_EFFECT_ALIAS
			alias = false;
		} else {
			i = row;
			alias = true;
		}
		slotTypes[i].slotType = st->QueryFieldUnsigned<ieDword>(row, 0);
		slotTypes[i].slotID = st->QueryFieldUnsigned<ieDword>(row, 1);
		slotTypes[i].slotResRef = st->QueryField(row, 2);
		slotTypes[i].slotTip = st->QueryFieldUnsigned<ieDword>(row, 3);
		slotTypes[i].slotFlags = st->QueryFieldUnsigned<ieDword>(row, 5);
		//don't fill sloteffects for aliased slots (pst)
		if (alias) {
			continue;
		}
		slotTypes[i].slotEffects = st->QueryFieldUnsigned<ieDword>(row, 4);
		//setting special slots
		if (slotTypes[i].slotType & SLOT_ITEM) {
			if (slotTypes[i].slotType & SLOT_INVENTORY) {
				Inventory::SetInventorySlot(i);
			} else {
				Inventory::SetQuickSlot(i);
			}
		}
		switch (slotTypes[i].slotEffects) {
				//fist slot, not saved, default weapon
			case SLOT_EFFECT_FIST:
				Inventory::SetFistSlot(i);
				break;
				//magic weapon slot, overrides all weapons
			case SLOT_EFFECT_MAGIC:
				Inventory::SetMagicSlot(i);
				break;
				//weapon slot, Equipping marker is relative to it
			case SLOT_EFFECT_MELEE:
				Inventory::SetWeaponSlot(i);
				break;
				//ranged slot
			case SLOT_EFFECT_MISSILE:
				Inventory::SetRangedSlot(i);
				break;
				//right hand
			case SLOT_EFFECT_LEFT:
				Inventory::SetShieldSlot(i);
				break;
				//head (for averting critical hit)
			case SLOT_EFFECT_HEAD:
				Inventory::SetHeadSlot(i);
				break;
				//armor slot
			case SLOT_EFFECT_ITEM:
				Inventory::SetArmorSlot(i);
				break;
			default:;
		}
	}
}

ieDword Interface::FindSlot(unsigned int idx) const
{
	for (ieDword i = 0; i < SlotTypes; i++) {
		if (idx == slotTypes[i].slot) {
			return i;
		}
	}
	return 0;
}

ieDword Interface::QuerySlot(unsigned int idx) const
{
	if (idx >= SlotTypes) {
		return 0;
	}
	return slotTypes[idx].slot;
}

ieDword Interface::QuerySlotType(unsigned int idx) const
{
	if (idx >= SlotTypes) {
		return 0;
	}
	return slotTypes[idx].slotType;
}

ieDword Interface::QuerySlottip(unsigned int idx) const
{
	if (idx >= SlotTypes) {
		return 0;
	}
	return slotTypes[idx].slotTip;
}

ieDword Interface::QuerySlotID(unsigned int idx) const
{
	if (idx >= SlotTypes) {
		return 0;
	}
	return slotTypes[idx].slotID;
}

ieDword Interface::QuerySlotFlags(unsigned int idx) const
{
	if (idx >= SlotTypes) {
		return 0;
	}
	return slotTypes[idx].slotFlags;
}

ieDword Interface::QuerySlotEffects(unsigned int idx) const
{
	if (idx >= SlotTypes) {
		return 0;
	}
	return slotTypes[idx].slotEffects;
}

const ResRef& Interface::QuerySlotResRef(unsigned int idx) const
{
	if (idx >= SlotTypes) {
		static ResRef blank;
		return blank;
	}
	return slotTypes[idx].slotResRef;
}

int Interface::GetArmorFailure(unsigned int itemtype) const
{
	if (itemtype >= ItemTypes) {
		return 0;
	}
	if (slotmatrix[itemtype] & SLOT_ARMOUR) return itemtypedata[itemtype][IDT_FAILURE];
	return 0;
}

int Interface::GetShieldPenalty(unsigned int itemtype) const
{
	if (itemtype >= ItemTypes) {
		return 0;
	}
	if (slotmatrix[itemtype] & SLOT_SHIELD) return itemtypedata[itemtype][IDT_SKILLPENALTY];
	return 0;
}

int Interface::GetCriticalMultiplier(unsigned int itemtype) const
{
	if (itemtype >= ItemTypes) {
		return 2;
	}
	if (slotmatrix[itemtype] & SLOT_WEAPON) return itemtypedata[itemtype][IDT_CRITMULTI];
	return 2;
}

int Interface::GetCriticalRange(unsigned int itemtype) const
{
	if (itemtype >= ItemTypes) {
		return 20;
	}
	if (slotmatrix[itemtype] & SLOT_WEAPON) return itemtypedata[itemtype][IDT_CRITRANGE];
	return 20;
}

int Interface::CanUseItemType(int slottype, const Item* item, const Actor* actor, bool feedback, bool equipped) const
{
	//inventory is a special case, we allow any items to enter it
	if (slottype == -1) {
		return SLOT_INVENTORY;
	}
	//if we look for ALL slot types, then SLOT_SHIELD shouldn't interfere
	//with twohandedness
	//As long as this is an Item, use the ITEM constant
	//switch for IE_INV_ITEM_* if it is a CREItem
	if (item->Flags & IE_ITEM_TWO_HANDED) {
		//if the item is twohanded and there are more slots, drop the shield slot
		if (slottype & ~SLOT_SHIELD) {
			slottype &= ~SLOT_SHIELD;
		}
		if (slottype & SLOT_SHIELD) {
			//cannot equip twohanded in offhand
			if (feedback) displaymsg->DisplayConstantString(HCStrings::NotInOffhand, GUIColors::WHITE);
			return 0;
		}
	}

	if (item->ItemType >= ItemTypes) {
		//invalid itemtype
		if (feedback) displaymsg->DisplayConstantString(HCStrings::WrongItemType, GUIColors::WHITE);
		return 0;
	}

	//if actor is supplied, check its usability fields
	if (actor) {
		//custom strings
		ieStrRef str = actor->Disabled(item->Name, item->ItemType);
		if (str != ieStrRef::INVALID && !equipped) {
			if (feedback) displaymsg->DisplayString(str, GUIColors::WHITE, STRING_FLAGS::NONE);
			return 0;
		}

		//constant strings
		HCStrings idx = actor->Unusable(item);
		if (idx != HCStrings::count) {
			if (feedback) displaymsg->DisplayConstantString(idx, GUIColors::WHITE);
			return 0;
		}
	}

	//if any bit is true, the answer counts as true
	int ret = (slotmatrix[item->ItemType] & slottype);
	if (ret && actor && actor->RequiresUMD(item)) {
		// set an ugly marker for Use magic device, but only if the item is already known to be usable
		ret |= SLOT_UMD;
	}

	if (!ret) {
		if (feedback) displaymsg->DisplayConstantString(HCStrings::WrongItemType, GUIColors::WHITE);
		return 0;
	}

	//this warning comes only when feedback is enabled
	if (!feedback) {
		return ret;
	}

	// this was, but that disabled equipping of amber earrings in PST
	// if (slotmatrix[item->ItemType]&(SLOT_QUIVER|SLOT_WEAPON|SLOT_ITEM)) {
	if (!(ret & (SLOT_QUIVER | SLOT_WEAPON | SLOT_ITEM))) {
		return ret;
	}

	// don't ruin the return variable, it contains the usable slot bits
	int flg = 0;
	if (ret & SLOT_QUIVER) {
		if (item->GetWeaponHeader(true)) flg = 1;
	}

	if (ret & SLOT_WEAPON) {
		//melee
		if (item->GetWeaponHeader(false)) flg = 1;
		//ranged
		if (!flg && item->GetWeaponHeader(true)) flg = 1;
	}

	if (ret & SLOT_ITEM) {
		if (item->GetEquipmentHeaderNumber(0) != 0xffff) flg = 1;
	}

	if (!flg) {
		displaymsg->DisplayConstantString(HCStrings::ItemUnusable, GUIColors::WHITE);
		return 0;
	}

	return ret;
}

}
