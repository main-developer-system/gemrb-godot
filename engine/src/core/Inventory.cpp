// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

//This class represents the inventory of stores (.sto), area containers (.are)
//or actors (.cre).

#include "Inventory.h"

#include "ie_stats.h"
#include "strrefs.h"

#include "CharAnimations.h"
#include "Game.h"
#include "GameData.h"
#include "Interface.h"
#include "Item.h"
#include "Map.h"

#include "script/GSUtils.h"
#include "Actor.h"

namespace ie {

static int SLOT_HEAD = -1;
static int SLOT_MAGIC = -1;
static int SLOT_FIST = -1;
static int SLOT_MELEE = -1;
static int LAST_MELEE = -1;
static int SLOT_RANGED = -1;
static int LAST_RANGED = -1;
static int SLOT_QUICK = -1;
static int SLOT_INV = -1;
static int LAST_INV = -1;
static int SLOT_LEFT = -1;
static int SLOT_ARMOR = -1;

//IWD2 style slots
static bool IWD2 = false;


void ItemExtHeader::CopyITMExtHeader(const ITMExtHeader& src)
{
	AttackType = src.AttackType;
	UseIcon = src.UseIcon;
	Tooltip = src.Tooltip;
	Target = src.Target;
	TargetNumber = src.TargetNumber;
	Range = src.Range;
	Charges = src.Charges;
	ChargeDepletion = src.ChargeDepletion;
	ProjectileAnimation = src.ProjectileAnimation;
}


void Inventory::Init()
{
	SLOT_MAGIC = -1;
	SLOT_FIST = -1;
	SLOT_MELEE = -1;
	LAST_MELEE = -1;
	SLOT_RANGED = -1;
	LAST_RANGED = -1;
	SLOT_QUICK = -1;
	SLOT_LEFT = -1;
	SLOT_ARMOR = -1;
	IWD2 = core->HasFeature(GFFlags::HAS_WEAPON_SETS);
}

Inventory::~Inventory()
{
	for (auto& slot : Slots) {
		delete slot;
		slot = nullptr;
	}
}


void Inventory::AddItem(CREItem* item)
{
	if (!item) return; //invalid items get no slot
	Slots.push_back(item);
	CalculateWeight();
}




void Inventory::SetInventoryType(ieInventoryType arg)
{
	InventoryType = arg;
}


/** if you supply a "" string, then it checks if the slot is empty */
bool Inventory::HasItemInSlot(const ResRef& resref, unsigned int slot) const
{
	if (slot >= Slots.size()) {
		return false;
	}
	const CREItem* item = Slots[slot];
	if (!item) {
		return false;
	}
	if (resref.IsEmpty() || item->ItemResRef == resref) {
		return true;
	}
	return false;
}

bool Inventory::IsSlotEmpty(unsigned int slot) const
{
	return !HasItemInSlot("", slot);
}

bool Inventory::HasItemType(ieDword type) const
{
	if (type > 255) return false;
	int idx = type / 32;
	int bit = type % 32;
	return (ItemTypes[idx] & (1 << bit)) != 0;
}

/** counts the items in the inventory, if stacks == 1 then stacks are
		accounted for their heap size */

/** this function can look for stolen, equipped, identified, destructible
		etc, items. You just have to specify the flags in the bitmask
		specifying 1 in a bit signifies a requirement */

/** if resref is "", then destroy ALL items

CREItem* Inventory::RemoveItem(unsigned int slot, unsigned int count)
{
	CREItem* item;

	if (slot >= Slots.size()) {
		InvalidSlot(slot);
	}
	item = Slots[slot];

	if (!item) {
		return NULL;
	}

	if (!count || !(item->Flags & IE_INV_ITEM_STACKED) || (count >= item->Usages[0])) {
		KillSlot(slot);
		return item;
	}

	CREItem* returned = new CREItem(*item);
	item->Usages[0] -= count;
	returned->Usages[0] = (ieWord) count;
	CalculateWeight();
	return returned;
}

//flags set disable item transfer
//except for undroppable which is opposite (and shouldn't be set)
int Inventory::RemoveItem(const ResRef& resref, unsigned int flags, CREItem** res_item, int count)
{
	size_t slot = Slots.size();
	unsigned int mask = (flags ^ IE_INV_ITEM_UNDROPPABLE);
	if (core->HasFeature(GFFlags::NO_DROP_CAN_MOVE)) {
		mask &= ~IE_INV_ITEM_UNDROPPABLE;
	}
	while (slot--) {
		const CREItem* item = Slots[slot];
		if (!item) {
			continue;
		}

		if (flags && (mask & item->Flags) == flags) {
			continue;
		}
		if (!flags && (mask & item->Flags) != 0) {
			continue;
		}
		if (resref[0] && item->ItemResRef != resref) {
			continue;
		}
		*res_item = RemoveItem((unsigned int) slot, count);
		return (int) slot;
	}
	*res_item = NULL;
	return -1;
}

void Inventory::SetSlotItem(CREItem* item, unsigned int slot)
{
	if (slot >= Slots.size()) {
		InvalidSlot(slot);
	}

	delete Slots[slot];
	Slots[slot] = item;

	CalculateWeight();

	//update the action bar next time
	if (Owner->IsSelected()) {
		core->SetEventFlag(EF_ACTION);
	}
}


//Used by FillSlot
void Inventory::TryEquipAll(int slot)
{
	for (int i = SLOT_INV; i <= LAST_INV; i++) {
		CREItem* item = Slots[i];
		if (!item) {
			continue;
		}

		Slots[i] = NULL;
		if (AddSlotItem(item, slot) == ASI_SUCCESS) {
			return;
		}
		//try to stuff it back, it should work
		if (AddSlotItem(item, i) != ASI_SUCCESS) {
			delete item;
		}
	}
}

int Inventory::AddStoreItem(STOItem* item, StoreActionType action)
{
	CREItem* temp;
	int ret = -1;

	// item->PurchasedAmount is the number of items bought
	// (you can still add grouped objects in a single step,
	// just set up STOItem)
	while (item->PurchasedAmount) {
		//the first part of a STOItem is essentially a CREItem
		temp = new CREItem(item);

		//except the Expired flag
		temp->Expired = 0;
		if (action == StoreActionType::Steal && !core->HasFeature(GFFlags::PST_STATE_FLAGS)) {
			temp->Flags |= IE_INV_ITEM_STOLEN; // "steel" in pst
		}
		temp->Flags &= ~IE_INV_ITEM_SELECTED;

		ret = AddSlotItem(temp, SLOT_ONLYINVENTORY);
		if (ret != ASI_SUCCESS) {
			delete temp;
			break;
		}
		if (item->InfiniteSupply != -1) {
			if (!item->AmountInStock) {
				break;
			}
			item->AmountInStock--;
		}
		item->PurchasedAmount--;
	}
	return ret;
}

/* could the source item be dropped on the target item to merge them */
bool Inventory::ItemsAreCompatible(const CREItem* target, const CREItem* source) const
{
	if (!target) {
		//this isn't always ok, please check!
		Log(LogLevel::Warning, "Inventory", "Null item encountered by ItemsAreCompatible()");
		return true;
	}

	if (!(source->Flags & IE_INV_ITEM_STACKED)) {
		return false;
	}

	return target->ItemResRef == source->ItemResRef;
}


// if flags is 0, skips undroppable items
// if flags is IE_INV_ITEM_UNDROPPABLE, doesn't skip undroppable items
// TODO: once all callers have been checked, this can be reversed to make more sense
// you can pass "" for the name to scan the whole inventory
int Inventory::FindItem(const ResRef& resref, unsigned int flags, unsigned int skip) const
{
	unsigned int mask = (flags ^ IE_INV_ITEM_UNDROPPABLE);
	if (core->HasFeature(GFFlags::NO_DROP_CAN_MOVE)) {
		mask &= ~IE_INV_ITEM_UNDROPPABLE;
	}
	for (size_t i = 0; i < Slots.size(); i++) {
		const CREItem* item = Slots[i];
		if (!item) {
			continue;
		}
		if (mask & item->Flags) {
			continue;
		}
		if (!resref.IsEmpty() && item->ItemResRef != resref) {
			continue;
		}
		if (skip) {
			skip--;
		} else {
			return (int) i;
		}
	}
	return -1;
}




ieDword Inventory::GetItemFlag(unsigned int slot) const
{
	const CREItem* item = GetSlotItem(slot);
	if (!item) {
		return 0;
	}
	return item->Flags;
}

bool Inventory::ChangeItemFlag(ieDword slot, ieDword arg, BitOp op) const
{
	CREItem* item = GetSlotItem(slot);
	if (!item) {
		return false;
	}
	SetBits(item->Flags, arg, op);
	return true;
}




// find which bow is attached to the projectile marked by 'Equipped'
// returns slotcode
int Inventory::FindRangedWeapon() const
{
	if (Equipped >= 0) return SLOT_FIST;
	return FindSlotRangedWeapon(GetEquippedSlot());
}




void Inventory::SetHeadSlot(int arg)
{
	SLOT_HEAD = arg;
}
void Inventory::SetFistSlot(int arg)
{
	SLOT_FIST = arg;
}
void Inventory::SetMagicSlot(int arg)
{
	SLOT_MAGIC = arg;
}
void Inventory::SetWeaponSlot(int arg)
{
	if (SLOT_MELEE == -1) {
		SLOT_MELEE = arg;
	}
	LAST_MELEE = arg;
}

//ranged slots should be before MELEE slots
void Inventory::SetRangedSlot(int arg)
{
	assert(SLOT_MELEE != -1);
	if (SLOT_RANGED == -1) {
		SLOT_RANGED = arg;
	}
	LAST_RANGED = arg;
}

void Inventory::SetQuickSlot(int arg)
{
	if (SLOT_QUICK == -1) {
		SLOT_QUICK = arg;
	}
}

void Inventory::SetInventorySlot(int arg)
{
	if (SLOT_INV == -1) {
		SLOT_INV = arg;
	}
	LAST_INV = arg;
}

void Inventory::SetArmorSlot(int arg)
{
	if (SLOT_ARMOR == -1) {
		SLOT_ARMOR = arg;
	}
}

//multiple shield slots are allowed
//but in this case they should be interspersed with melee slots
void Inventory::SetShieldSlot(int arg)
{
	if (SLOT_LEFT != -1) {
		assert(SLOT_MELEE + 1 == SLOT_LEFT);
		return;
	}
	SLOT_LEFT = arg;
}

int Inventory::GetHeadSlot()
{
	return SLOT_HEAD;
}

int Inventory::GetFistSlot()
{
	return SLOT_FIST;
}

int Inventory::GetMagicSlot()
{
	return SLOT_MAGIC;
}

int Inventory::GetWeaponSlot()
{
	return SLOT_MELEE;
}

int Inventory::GetWeaponQuickSlot(int weaponslot)
{
	int slot = weaponslot - SLOT_MELEE;
	if (IWD2 && (slot >= 0 && slot <= 7)) slot /= 2;
	return slot;
}

int Inventory::GetWeaponSlot(int quickslot)
{
	if (IWD2 && (quickslot >= 0 && quickslot <= 3)) quickslot *= 2;
	return quickslot + SLOT_MELEE;
}

int Inventory::GetQuickSlot()
{
	return SLOT_QUICK;
}

int Inventory::GetInventorySlot()
{
	return SLOT_INV;
}

int Inventory::GetArmorSlot()
{
	return SLOT_ARMOR;
}

//if shield slot is empty, call again for fist slot!
int Inventory::GetShieldSlot() const
{
	if (IWD2) {
		//actually, in IWD2, the equipped slot never becomes IW_NO_EQUIPPED, it is always 0-3
		//this is just a hack to prevent invalid shots from happening
		if (Equipped == IW_NO_EQUIPPED) return SLOT_MELEE + 1;

		if (Equipped >= 0 && Equipped <= 3) {
			return Equipped * 2 + SLOT_MELEE + 1;
		}
		//still, what about magic weapons...
		return -1;
	}
	return SLOT_LEFT;
}

int Inventory::GetEquippedSlot() const
{
	if (Equipped == IW_NO_EQUIPPED) {
		return SLOT_FIST;
	}
	if (IWD2 && Equipped >= 0) {
		//Equipped should never become IW_NO_EQUIPPED, this is just a hack to cover the bug
		//about it still becoming invalid
		if (Equipped >= 4) {
			return SLOT_MELEE;
		}
		return Equipped * 2 + SLOT_MELEE;
	}
	return Equipped + SLOT_MELEE;
}


int Inventory::GetEquipped() const
{
	return Equipped;
}

int Inventory::GetEquippedHeader() const
{
	return EquippedHeader;
}


void Inventory::SetEquipped(ieWordSigned slot, ieWord header)
{
	Equipped = slot;
	EquippedHeader = header;
	// CacheAllWeaponInfo will be called later in all callers
}



bool Inventory::FistsEquipped() const
{
	return Equipped == IW_NO_EQUIPPED;
}

bool Inventory::MagicSlotEquipped() const
{
	if (SLOT_MAGIC != -1) {
		return Slots[SLOT_MAGIC] != NULL;
	}
	return false;
}








std::string Inventory::dump(bool print) const
{
	std::string buffer("INVENTORY:\n");
	for (unsigned int i = 0; i < Slots.size(); i++) {
		const CREItem* itm = Slots[i];

		if (!itm) {
			continue;
		}

		AppendFormat(buffer, "{}: {} - {} Flags: {:#x} ", i, itm->ItemResRef, itm->Usages, itm->Flags);
		AppendFormat(buffer, "Wt: {} x {}Lb\n", (itm->Usages[0] && itm->MaxStackAmount) ? itm->Usages[0] : 1, itm->Weight);
	}

	AppendFormat(buffer, "Equipped: {}       EquippedHeader: {}\n", Equipped, EquippedHeader);
	AppendFormat(buffer, "Total weight: {}\n", Weight);
	if (print) Log(LogLevel::Debug, "Inventory", "{}", buffer);
	return buffer;
}







//this function will also check disabled slots (if that feature will be imped)
bool Inventory::IsSlotBlocked(int slot) const
{
	if (slot < SLOT_MELEE) return false;
	if (slot > LAST_MELEE) return false;
	int otherslot;
	if (IWD2) {
		otherslot = slot + 1;
	} else {
		otherslot = SLOT_LEFT;
	}
	return !IsSlotEmpty(otherslot);
}

inline HCStrings Inventory::CanUseShieldSlot(int slot, bool ranged) const
{
	if (IWD2) {
		// make sure the main hand does not contain a 2h weapon
		const CREItem* mainItem = GetSlotItem(slot - 1);
		if (mainItem && mainItem->Flags & IE_INV_ITEM_TWOHANDED) {
			return HCStrings::TwohandedUsed;
		}
	}

	const CREItem* item = GetSlotItem(slot);
	if (!item) return HCStrings::count;

	if (item->Flags & IE_INV_ITEM_TWOHANDED) {
		return HCStrings::TwohandedUsed;
	} else if (item->Flags & IE_INV_ITEM_NOT_OFFHAND) {
		return HCStrings::TwohandedUsed;
	} else if (ranged) {
		return HCStrings::NoRangedOffhand;
	}
	return HCStrings::count;
}

HCStrings Inventory::WhyCantEquip(int slot, int twohanded, bool ranged) const
{
	// check only for hand slots
	if (IWD2) {
		if (slot < SLOT_MELEE || slot > LAST_MELEE + 1) { // up to last adjacent shield slot
			return HCStrings::count;
		}
	} else if ((slot < SLOT_MELEE || slot > LAST_MELEE) && slot != SLOT_LEFT) {
		return HCStrings::count;
	}

	//magic items have the highest priority
	if (MagicSlotEquipped()) {
		//magic weapon is in use
		return HCStrings::MagicWeapon;
	}

	//can't equip in shield slot if a weapon slot is twohanded or ranged
	for (int i = SLOT_MELEE; i <= LAST_MELEE; i = i + 2) {
		//see GetShieldSlot
		int otherslot;
		if (IWD2) {
			otherslot = i + 1;
		} else {
			otherslot = SLOT_LEFT;
		}
		if (slot != otherslot) continue;

		HCStrings shieldSlotUsable = CanUseShieldSlot(otherslot, ranged);
		if (shieldSlotUsable != HCStrings::count) {
			return shieldSlotUsable;
		}
	}

	if (twohanded) {
		if (IWD2) {
			if (slot >= SLOT_MELEE && slot <= LAST_MELEE + 1 && (slot - SLOT_MELEE) & 1) {
				return HCStrings::NotInOffhand;
			}
		} else if (slot == SLOT_LEFT) {
			return HCStrings::NotInOffhand;
		}
		if (IsSlotBlocked(slot)) {
			//cannot equip two handed while shield slot is in use?
			return HCStrings::OffhandUsed;
		}
	}
	return HCStrings::count;
}


#define ITM_STEALING (IE_INV_ITEM_UNSTEALABLE | IE_INV_ITEM_MOVABLE | IE_INV_ITEM_EQUIPPED) //0x442


int Inventory::MergeItems(int slot, CREItem* item)
{
	CREItem* slotitem = Slots[slot];
	if (slotitem->MaxStackAmount && ItemsAreCompatible(slotitem, item)) {
		//calculate with the max movable stock
		int chunk = item->Usages[0];
		if (slotitem->Usages[0] + chunk > slotitem->MaxStackAmount) {
			chunk = slotitem->MaxStackAmount - slotitem->Usages[0];
		}
		if (chunk <= 0) {
			return ASI_FAILED;
		}

		slotitem->Flags |= IE_INV_ITEM_ACQUIRED;
		slotitem->Usages[0] = (ieWord) (slotitem->Usages[0] + chunk);
		item->Usages[0] = (ieWord) (item->Usages[0] - chunk);
		if (Owner) EquipItem(slot);
		CalculateWeight();
		if (item->Usages[0] == 0) {
			delete item;
			return ASI_SUCCESS;
		}
		return ASI_PARTIAL;
	}
	return ASI_FAILED;
}



void Inventory::ResolveItemExpiry(const ieDword hour) const
{
	for (CREItem* itm : Slots) {
		if (itm) itm->ResolveExpiry(hour);
	}
}

void Inventory::CheckExpiry(ieDword hour)
{
	size_t maxSlot = Slots.size();
	for (size_t i = 0; i < maxSlot; i++) {
		const CREItem* itm = Slots[i];
		if (!itm) continue;
		// the 255 is added when loading the item; it discriminates between relative day and absolute hour (useless) durations
		if (itm->Expired == 0 || itm->Expired > hour + 255) continue;
		// time's up
		BreakItemSlot(i);
	}
}

}
