// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

// This class represents the .itm (item) files of the engine
// Items are all the weapons, armor, carriable quest objects, etc.

#include "Item.h"

#include "Interface.h"

#include "Actor.h"

namespace ie {

ieStrRef Item::GetItemName(bool identified) const
{
	if (identified) {
		if (static_cast<int>(ItemNameIdentified) >= 0) return ItemNameIdentified;
		return ItemName;
	}
	if (static_cast<int>(ItemName) >= 0) {
		return ItemName;
	}
	return ItemNameIdentified;
}

ieStrRef Item::GetItemDesc(bool identified) const
{
	if (identified) {
		if (static_cast<int>(ItemDescIdentified) >= 0) return ItemDescIdentified;
		return ItemDesc;
	}
	if (static_cast<int>(ItemDesc) >= 0) {
		return ItemDesc;
	}
	return ItemDescIdentified;
}


/** returns the average damage this weapon would cause */
// there might not be any target, so we can't consider also AltDiceThrown ...
int Item::GetDamagePotential(bool ranged, const ITMExtHeader*& header) const
{
	header = GetWeaponHeader(ranged);
	if (header) {
		return header->DiceThrown * (header->DiceSides + 1) / 2 + header->DamageBonus;
	}
	return -1;
}

int Item::GetWeaponHeaderNumber(bool ranged) const
{
	for (size_t ehc = 0; ehc < extHeaders.size(); ehc++) {
		const ITMExtHeader* extHeader = &extHeaders[ehc];
		if (extHeader->Location != ITEM_LOC_WEAPON) {
			continue;
		}
		unsigned char AType = extHeader->AttackType;
		if (ranged) {
			if ((AType != ITEM_AT_PROJECTILE) && (AType != ITEM_AT_BOW)) {
				continue;
			}
		} else {
			if (AType != ITEM_AT_MELEE) {
				continue;
			}
		}
		return int(ehc);
	}
	return 0xffff; //invalid extheader number
}

int Item::GetEquipmentHeaderNumber(int cnt) const
{
	for (size_t ehc = 0; ehc < extHeaders.size(); ehc++) {
		const ITMExtHeader* extHeader = &extHeaders[ehc];
		if (extHeader->Location != ITEM_LOC_EQUIPMENT) {
			continue;
		}
		if (extHeader->AttackType != ITEM_AT_MAGIC) {
			continue;
		}

		if (cnt) {
			cnt--;
			continue;
		}
		return int(ehc);
	}
	return 0xffff; //invalid extheader number
}

const ITMExtHeader* Item::GetWeaponHeader(bool ranged) const
{
	//start from the beginning
	return GetExtHeader(GetWeaponHeaderNumber(ranged));
}

// returns the requested extended header
// -1 will return melee weapon header, -2 the ranged one
const ITMExtHeader* Item::GetExtHeader(int which) const
{
	if (which < 0) return GetWeaponHeader(which == -2);

	if (static_cast<int>(extHeaders.size()) <= which) {
		return nullptr;
	}
	return &extHeaders[which];
}

int Item::UseCharge(std::array<ieWord, CHARGE_COUNTERS>& charges, int header, bool expend) const
{
	const ITMExtHeader* ieh = GetExtHeader(header);
	if (!ieh) return 0;
	int type = ieh->ChargeDepletion;

	int ccount;
	if (header >= CHARGE_COUNTERS || header < 0 || MaxStackAmount) {
		header = 0;
	}
	ccount = charges[header];

	//if the item started from 0 charges, then it isn't depleting
	if (ieh->Charges == 0) {
		return CHG_NONE;
	}
	if (expend) {
		charges[header] = --ccount;
	}

	if (ccount > 0) {
		return CHG_NONE;
	}
	if (type == CHG_NONE) {
		charges[header] = 0;
	}
	return type;
}



unsigned int Item::GetCastingDistance(int idx) const
{
	const ITMExtHeader* seh = GetExtHeader(idx);
	if (!seh) {
		Log(LogLevel::Error, "Item", "Cannot retrieve item header!!! required header: {}, maximum: {}",
		    idx, (int) extHeaders.size());
		return 0;
	}
	return (unsigned int) seh->Range;
}



}
