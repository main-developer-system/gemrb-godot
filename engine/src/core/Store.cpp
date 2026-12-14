// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

//This class represents .sto (store) files of the game.
//Inns, pubs, temples, backpacks are also implemented by stores.

#include "Store.h"

#include "Game.h"
#include "GameData.h"
#include "Interface.h"
#include "Item.h"

#include "script/GameScript.h"

namespace ie {

STOItem::STOItem(const CREItem* item)
{
	CopyCREItem(item);
}


Store::~Store(void)
{
	for (auto item : items) {
		delete item;
	}
	for (auto cure : cures) {
		delete cure;
	}
	for (auto drink : drinks) {
		delete drink;
	}
}


int Store::GetRealStockSize() const
{
	int count = items.size();
	if (!HasTriggers) {
		return count;
	}
	for (const STOItem* item : items) {
		if (!IsItemAvailable(item)) {
			count--;
		}
	}
	return count;
}

bool Store::IsBag() const
{
	return Type == StoreType::BG2Cont || Type == StoreType::IWD2Cont;
}


STOCure* Store::GetCure(unsigned int idx) const
{
	if (idx >= CuresCount) {
		return nullptr;
	}
	return cures[idx];
}

STODrink* Store::GetDrink(unsigned int idx) const
{
	if (idx >= DrinksCount) {
		return nullptr;
	}
	return drinks[idx];
}

//We need this weirdness for PST item lookup
STOItem* Store::GetItem(unsigned int idx, bool usetrigger) const
{
	if (!HasTriggers || !usetrigger) {
		if (idx >= items.size()) {
			return nullptr;
		}
		return items[idx];
	}

	for (STOItem* item : items) {
		if (IsItemAvailable(item)) {
			if (!idx) {
				return item;
			}
			idx--;
		}
	}
	return NULL;
}

unsigned int Store::FindItem(const ResRef& itemname, bool usetrigger) const
{
	unsigned int count = items.size();
	for (unsigned int i = 0; i < count; i++) {
		const STOItem* temp = items[i];
		if (usetrigger) {
			if (!IsItemAvailable(temp)) {
				continue;
			}
		}
		if (itemname == temp->ItemResRef) {
			return i;
		}
	}
	return (unsigned int) -1;
}


unsigned int Store::CountItems(const ResRef& itemRef) const
{
	unsigned int count = 0;
	for (const STOItem* storeItem : items) {
		if (itemRef == storeItem->ItemResRef) {
			count += storeItem->AmountInStock;
		}
	}
	return count;
}




void Store::RemoveItem(const STOItem* itm)
{
	size_t i = items.size();
	while (i--) {
		if (items[i] == itm) {
			items.erase(items.begin() + i);
			break;
		}
	}
}

void Store::RemoveItemByName(const ResRef& itemName, ieDword count)
{
	unsigned int idx = FindItem(itemName, false);
	if (idx == (unsigned int) -1) return;
	STOItem* si = GetItem(idx, false);
	if (count && si->AmountInStock > count) {
		si->AmountInStock -= count;
	} else {
		RemoveItem(si);
	}
}

ieDword Store::GetOwnerID() const
{
	return StoreOwnerID;
}

void Store::SetOwnerID(ieDword owner)
{
	StoreOwnerID = owner;
}

}
