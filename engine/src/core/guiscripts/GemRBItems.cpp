// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB plugins/GUIScript/GUIScript.cpp: the item, slot, container and dragging calls
// the inventory scripts use, with the static helpers they share (item_use.2da checks,
// item sounds, unequipping).
#include "GUIScripts.h"

#include "Audio.h"
#include "CharAnimations.h"
#include "Container.h"
#include "TileMap.h"
#include "DisplayMessage.h"
#include "EffectQueue.h"
#include "Game.h"
#include "GameControl.h"
#include "GameData.h"
#include "Interface.h"
#include "Inventory.h"
#include "Item.h"
#include "Label.h"
#include "Log.h"
#include "Map.h"
#include "Spell.h"
#include "Store.h"
#include "ie_feats.h"
#include "PalettedImageMgr.h"
#include "SClassID.h"
#include "script/GSUtils.h"
#include "script/GameScript.h"
#include "ie_stats.h"

#include <stdexcept>

namespace ie::gs {

#define IS_DROP 0
#define IS_GET  1

enum class CRI {
	Remove = 0,
	Equip = 1,
	Swap = 2,
	RemoveForSwap = 3,
};

struct UsedItemType {
	ResRef itemname;
	ieVariable username; //death variable
	std::vector<ieStrRef> feedback;
	int flags;
	ieStrRef GetFeedback() const { return feedback[RAND<size_t>(0, feedback.size() - 1)]; }
};

enum ITMActions {
	CAN_DRINK = 1, // potions
	CAN_READ = 2, // scrolls
	CAN_STUFF = 4, // containers
	CAN_SELECT = 8, // items with more abilities
};

static std::vector<UsedItemType> UsedItems;
static EffectRef fx_learn_spell_ref = { "Spell:Learn", -1 };

static void ReadUsedItems()
{
	AutoTable table = core->gamedata->LoadTable("item_use", true);
	if (table) {
		TableMgr::index_t UsedItemsCount = table->GetRowCount();
		UsedItems.resize(UsedItemsCount);
		for (TableMgr::index_t i = 0; i < UsedItemsCount; i++) {
			UsedItems[i].itemname = table->GetRowName(i);
			UsedItems[i].username = table->QueryField(i, 0);
			if (IsStar(UsedItems[i].username)) {
				UsedItems[i].username.Reset();
			}
			// this is an strref, potentially more than one
			auto refs = Explode<std::string_view, std::string>(table->QueryField(i, 1));
			for (const auto& ref : refs) {
				ieStrRef complaint = static_cast<ieStrRef>(strtounsigned<ieDword>(ref.c_str()));
				UsedItems[i].feedback.push_back(complaint);
			}
			//1 - named actor cannot remove it
			//2 - anyone else cannot equip it
			//4 - can only swap it for something else
			//8 - (pst) can only be equipped in eye slots
			//16 - (pst) can only be equipped in ear slots
			UsedItems[i].flags = table->QueryFieldSigned<int>(i, 2);
		}
	}
}

static void OverrideSound(const ResRef& itemRef, ResRef& soundRef, ieDword col)
{
	const Item* item = core->gamedata->GetItem(itemRef);
	if (!item) return;

	ResRef candidate;
	if (col == IS_DROP) {
		candidate = item->ReplacementItem;
	} else { // IS_GET
		candidate = item->DescriptionIcon;
	}

	if (core->HasFeature(GFFlags::HAS_PICK_SOUND) && !candidate.IsEmpty()) {
		soundRef = candidate;
	} else {
		core->gamedata->GetItemSound(soundRef, item->ItemType, item->AnimationType, col);
	}
	core->gamedata->FreeItem(item, itemRef, false);
}

static void DragItem(CREItem* si)
{
	if (!si) {
		return;
	}
	const Item* item = core->gamedata->GetItem(si->ItemResRef);
	if (!item) {
		return;
	}
	core->DragItem(si, item->ItemIcon);
	core->gamedata->FreeItem(item, si->ItemResRef, false);
}

static int CheckRemoveItem(const Actor* actor, const CREItem* si, CRI action)
{
	///check if item is undroppable because the actor likes it
	if (UsedItems.empty()) {
		ReadUsedItems();
	}

	for (const auto& usedItem : UsedItems) {
		if (usedItem.itemname.IsEmpty() || usedItem.itemname != si->ItemResRef) {
			continue;
		}
		//true if names don't match
		int nomatch = usedItem.username[0] && usedItem.username != actor->GetScriptName();

		switch (action) {
			//the named actor cannot remove it
			case CRI::Remove:
				if (usedItem.flags & 1) {
					if (nomatch) continue;
				} else
					continue;
				break;
			//the named actor can equip it
			case CRI::Equip:
				if (usedItem.flags & 2) {
					if (!nomatch) continue;
				} else
					continue;
				break;
			//the named actor can swap it
			case CRI::Swap:
				if (usedItem.flags & 4) {
					if (!nomatch) continue;
				} else
					continue;
				break;
			//the named actor cannot remove it except when initiating a swap (used for plain inventory slots)
			// and make sure not to treat earrings improperly
			case CRI::RemoveForSwap:
				if (!(usedItem.flags & 1) || usedItem.flags & 4) {
					continue;
				}
				break;
			default:
				break;
		}

		displaymsg->DisplayString(usedItem.GetFeedback(), GUIColors::WHITE, STRING_FLAGS::SOUND);
		return 1;
	}
	return 0;
}

static bool CheckEyeEarMatch(CREItem* NewItem, int Slot)
{
	if (UsedItems.empty()) {
		ReadUsedItems();
	}

	for (const auto& usedItem : UsedItems) {
		if (!usedItem.itemname.IsEmpty() && usedItem.itemname != NewItem->ItemResRef) {
			continue;
		}

		//8 - (pst) can only be equipped in eye slots
		//16 - (pst) can only be equipped in ear slots
		if (usedItem.flags & 8) {
			return Slot == 1; // eye/left ear/helmet
		} else if (usedItem.flags & 16) {
			return Slot == 7; //right ear/caleidoscope
		}

		return true;
	}
	return true;
}

static CREItem* TryToUnequip(Actor* actor, unsigned int Slot, unsigned int Count)
{
	//we should use getslotitem, because
	//getitem would remove the item from the inventory!
	CREItem* si = actor->inventory.GetSlotItem(Slot);
	if (!si) return nullptr;

	//it is always possible to put these items into the inventory
	// however in pst, we need to ensure immovable swappables are swappable
	bool isdragging = core->GetDraggedItem() != nullptr;
	if (core->QuerySlotType(Slot) & SLOT_INVENTORY) {
		if (CheckRemoveItem(actor, si, CRI::RemoveForSwap)) {
			return nullptr;
		}
	} else {
		if (CheckRemoveItem(actor, si, isdragging ? CRI::Swap : CRI::Remove)) {
			return nullptr;
		}
	}
	if (!actor->inventory.UnEquipItem(Slot, false)) {
		// Item is currently undroppable/cursed
		if (si->Flags & IE_INV_ITEM_CURSED) {
			displaymsg->DisplayConstantString(HCStrings::Cursed, GUIColors::WHITE);
		} else {
			displaymsg->DisplayConstantString(HCStrings::CantDropItem, GUIColors::WHITE);
		}
		return nullptr;
	}
	si = actor->inventory.RemoveItem(Slot, Count);
	return si;
}

static Actor* ActorByID(int globalID)
{
	ie::Game* game = core->GetGame();
	if (!game) throw std::runtime_error("No game loaded!");
	Actor* actor = globalID > 1000 ? game->GetActorByGlobalID(globalID) : game->FindPC(globalID);
	if (!actor) throw std::runtime_error("Actor not found!");
	return actor;
}

namespace GemRB {

// GemRB_GetSlotType(-1)["Count"]
int GetSlotTypeCount()
{
	return int(core->GetInventorySize());
}

// GemRB_GetSlotType
SlotTypeInfo GetSlotType(int idx, int PartyID)
{
	const Actor* actor = nullptr;
	if (PartyID) {
		ie::Game* game = core->GetGame();
		if (!game) throw std::runtime_error("No game loaded!");
		actor = game->FindPC(PartyID);
	}

	SlotTypeInfo info;
	int tmp = core->QuerySlot(idx);
	if (core->QuerySlotEffects(idx) == SLOT_EFFECT_ALIAS) {
		tmp = idx;
	}

	info.Slot = tmp;
	info.Type = (int) core->QuerySlotType(tmp);
	info.ID = (int) core->QuerySlotID(tmp);
	info.Tip = ieStrRef(core->QuerySlottip(tmp));
	info.Flags = (int) core->QuerySlotFlags(tmp);
	info.ResRef = core->QuerySlotResRef(tmp);
	//see if the actor shouldn't have some slots displayed
	if (actor && actor->PCStats) {
		int weaponSlot = Inventory::GetWeaponSlot();
		if (tmp >= weaponSlot && tmp <= weaponSlot + 3 && actor->GetQuickSlot(tmp - weaponSlot) == 0xffff) {
			info.ResRef.Reset();
		}
	}
	info.Effects = core->QuerySlotEffects(tmp);
	return info;
}

// GemRB_GetContainer
ContainerInfo GetContainer(int PartyID, bool autoselect)
{
	ie::Game* game = core->GetGame();
	if (!game) throw std::runtime_error("No game loaded!");
	const Actor* actor = PartyID ? game->FindPC(PartyID) : core->GetFirstSelectedPC(false);
	if (!actor) throw std::runtime_error("Actor not found!");
	const Container* container = nullptr;
	if (autoselect) { //autoselect works only with piles
		Map* map = actor->GetCurrentArea();
		if (!map) throw std::runtime_error("No current area!");
		//GetContainer should create an empty container
		container = map->GetPile(actor->Pos);
	} else {
		container = core->GetCurrentContainer();
	}
	if (!container) throw std::runtime_error("No current container!");
	return { container->containerType, int(container->inventory.GetSlotCount()) };
}

// GemRB_GetContainerItem
std::optional<ContainerItem> GetContainerItem(int globalID, int index)
{
	const Container* container;
	if (globalID) {
		const Actor* actor = ActorByID(globalID);
		Map* map = actor->GetCurrentArea();
		if (!map) throw std::runtime_error("No current area!");
		container = map->GetPile(actor->Pos);
	} else {
		container = core->GetCurrentContainer();
	}
	if (!container) throw std::runtime_error("No current container!");
	if (index >= int(container->inventory.GetSlotCount())) {
		return std::nullopt;
	}

	const CREItem* ci = container->inventory.GetSlotItem(index);
	ContainerItem out;
	out.ItemResRef = ci->ItemResRef;
	out.Usages = { ci->Usages[0], ci->Usages[1], ci->Usages[2] };
	out.Flags = ci->Flags;

	const Item* item = core->gamedata->GetItem(ci->ItemResRef, true);
	if (!item) {
		Log(LogLevel::Message, "GUIScript", "Cannot find container ({}) item {}!", container->GetScriptName(), ci->ItemResRef);
		return std::nullopt;
	}

	bool identified = ci->Flags & IE_INV_ITEM_IDENTIFIED;
	out.ItemName = item->GetItemName(identified);
	out.ItemDesc = item->GetItemDesc(identified);
	core->gamedata->FreeItem(item, ci->ItemResRef, false);
	return out;
}

// GemRB_GetItem
std::optional<ItemInfo> GetItem(const ResRef& resref)
{
	const Item* item = core->gamedata->GetItem(resref, true);
	if (!item) {
		Log(LogLevel::Message, "GUIScript", "Cannot get item {}!", resref);
		return std::nullopt;
	}

	ItemInfo info;
	info.ItemName = item->GetItemName(false);
	info.ItemNameIdentified = item->GetItemName(true);
	info.ItemDesc = item->GetItemDesc(false);
	info.ItemDescIdentified = item->GetItemDesc(true);
	info.ItemIcon = item->ItemIcon;
	info.DescIcon = item->DescriptionIcon;
	info.BrokenItem = item->ReplacementItem;
	info.MaxStackAmount = item->MaxStackAmount;
	info.Dialog = item->Dialog;
	info.DialogName = item->DialogName;
	info.Price = item->Price;
	info.Type = item->ItemType;
	info.AnimationType = std::string(item->AnimationType.begin(), item->AnimationType.end()).c_str();
	info.Exclusion = item->ItemExcl;
	info.LoreToID = item->LoreToID;
	info.Enchantment = item->Enchantment;
	info.MaxCharge = 0;
	info.UsabilityBitmask = item->UsabilityBitmask;
	info.KitUsability = item->KitUsability;

	size_t ehc = item->extHeaders.size();
	for (size_t i = 0; i < ehc; ++i) {
		const ITMExtHeader* eh = &item->extHeaders[i];
		info.Tooltips.push_back(eh->Tooltip);
		info.Locations.push_back(eh->Location);
		info.MaxCharge = eh->Charges;
	}

	int function = 0;

	if (core->CheckItemType(item, SLOT_POTION)) {
		function |= ITMActions::CAN_DRINK;
	}
	if (core->CheckItemType(item, SLOT_SCROLL)) {
		//determining if this is a copyable scroll
		if (ehc < 2) {
			goto not_a_scroll;
		}
		{
			const ITMExtHeader* eh = &item->extHeaders[1];
			if (eh->features.size() < 1) {
				goto not_a_scroll;
			}
			const Effect* f = eh->features[0].get();

			//normally the learn spell opcode is 147
			EffectQueue::ResolveEffect(fx_learn_spell_ref);
			if (f->Opcode != (ieDword) fx_learn_spell_ref.opcode) {
				goto not_a_scroll;
			}
			//maybe further checks for school exclusion?
			//no, those were done by CanUseItemType
			function |= ITMActions::CAN_READ;
			info.Spell = f->Resource;
		}
	} else if (ehc > 1) {
		function |= ITMActions::CAN_SELECT;
	}
not_a_scroll:
	if (core->CheckItemType(item, SLOT_BAG) && core->gamedata->Exists(resref, IE_STO_CLASS_ID)) {
		//allow the open container flag only if there is
		//a store file (this fixes pst eye items, which
		//got the same item type as bags)
		//while this isn't required anymore, as bag itemtypes are customisable
		//we still better check for the existence of the store, or we
		//get a crash somewhere.
		function |= ITMActions::CAN_STUFF;
	}
	info.Function = function;
	core->gamedata->FreeItem(item, resref, false);
	return info;
}

// GemRB_DragItem
void DragItem(int globalID, int Slot, const ResRef& icon, int Count, int Type)
{
	ResRef Sound;
	// FIXME
	// we should Drop the Dragged item in place of the current item
	// but only if the current item is draggable, tough!
	if (core->GetDraggedItem()) {
		return;
	}

	ie::Game* game = core->GetGame();
	Actor* actor = ActorByID(globalID);

	CREItem* si;
	if (Type) {
		Map* map = actor->GetCurrentArea();
		if (!map) throw std::runtime_error("No current area!");
		Container* cc = map->GetPile(actor->Pos);
		if (!cc) throw std::runtime_error("No current container!");
		si = cc->RemoveItem(Slot, Count);
	} else {
		if ((unsigned int) Slot > core->GetInventorySize()) {
			throw std::runtime_error("Invalid slot");
		}
		si = TryToUnequip(actor, core->QuerySlot(Slot), Count);
		actor->RefreshEffects();
		actor->ReinitQuickSlots();
		core->SetEventFlag(EF_SELECTION);
	}
	if (!si) {
		return;
	}

	OverrideSound(si->ItemResRef, Sound, IS_GET);
	if (!Sound.IsEmpty()) {
		core->GetAudioPlayback().Play(Sound, AudioPreset::ScreenAction, SFXChannel::GUI);
	}

	//if res is positive, it is gold!
	int res = core->CanMoveItem(si);
	if (res > 0) {
		game->AddGold(res);
		delete si;
		return;
	}

	core->DragItem(si, icon);
}

// GemRB_DropDraggedItem
int DropDraggedItem(int globalID, int Slot)
{
	ResRef Sound;
	// FIXME
	if (!core->GetDraggedItem()) {
		return -1; // Py_RETURN_NONE
	}

	Label* l = core->GetMessageLabel();
	if (l) {
		// clear the temporary contents, not the whole MSGWIN history
		l->SetText(u"");
	}

	ie::Game* game = core->GetGame();
	Actor* actor = GetActor(globalID);

	if (Slot == -2) {
		Map* map = actor->GetCurrentArea();
		if (!map) throw std::runtime_error("No current area!");
		Container* cc = map->GetPile(actor->Pos);
		if (!cc) throw std::runtime_error("No current container!");
		CREItem* si = core->GetDraggedItem()->item;
		int res = cc->AddItem(si);
		OverrideSound(si->ItemResRef, Sound, IS_DROP);
		if (!Sound.IsEmpty()) {
			core->GetAudioPlayback().Play(Sound, AudioPreset::ScreenAction, SFXChannel::GUI);
		}
		if (res == ASI_SUCCESS) {
			// Whole amount was placed
			core->ReleaseDraggedItem();
		}
		return res;
	}

	int Slottype, Effect;
	switch (Slot) {
		case -1:
			//anything but inventory
			Slottype = ~SLOT_INVENTORY;
			Effect = 1;
			break;
		case -3:
			//only inventory
			Slottype = -1;
			Effect = 0;
			break;
		default:
			Slot = core->QuerySlot(Slot);
			Slottype = core->QuerySlotType(Slot);
			Effect = core->QuerySlotEffects(Slot);
	}

	// too far away?
	unsigned int maxPassingDistance = core->gamedata->GetMiscRule("MAX_DRAGGING_DISTANCE");
	const Actor* current = game->FindPC(game->GetSelectedPCSingle());
	if (current && current != actor &&
	    (actor->GetCurrentArea() != current->GetCurrentArea() ||
	     SquaredPersonalDistance(actor, current) > maxPassingDistance * maxPassingDistance)) {
		displaymsg->DisplayConstantString(HCStrings::TooFarAway, GUIColors::WHITE);
		return ASI_FAILED;
	}

	CREItem* slotitem = core->GetDraggedItem()->item;
	const Item* item = core->gamedata->GetItem(slotitem->ItemResRef);
	if (!item) {
		return ASI_FAILED;
	}
	bool ranged = item->GetWeaponHeader(true) != nullptr;

	// can't equip item because of similar already equipped
	if (Effect) {
		if (item->ItemExcl & actor->inventory.GetEquipExclusion(Slot)) {
			displaymsg->DisplayConstantString(HCStrings::ItemExclusion, GUIColors::WHITE);
			//freeing the item before returning
			core->gamedata->FreeItem(item, slotitem->ItemResRef, false);
			return ASI_FAILED;
		}
	}

	if ((Slottype != -1) && (Slottype & SLOT_WEAPON)) {
		const CREItem* weapon = actor->inventory.GetUsedWeapon(false, Effect);
		if (weapon && (weapon->Flags & IE_INV_ITEM_CURSED)) {
			displaymsg->DisplayConstantString(HCStrings::Cursed, GUIColors::WHITE);
			core->gamedata->FreeItem(item, slotitem->ItemResRef, false);
			return ASI_FAILED;
		}
	}

	// can't equip item because it is not identified
	if ((Slottype == SLOT_ITEM) && !(slotitem->Flags & IE_INV_ITEM_IDENTIFIED)) {
		const ITMExtHeader* eh = item->GetExtHeader(0);
		if (eh && eh->IDReq) {
			displaymsg->DisplayConstantString(HCStrings::ItemNeedsId, GUIColors::WHITE);
			core->gamedata->FreeItem(item, slotitem->ItemResRef, false);
			return ASI_FAILED;
		}
	}

	//it is always possible to put these items into the inventory
	if (!(Slottype & SLOT_INVENTORY)) {
		if (CheckRemoveItem(actor, slotitem, CRI::Equip)) {
			core->gamedata->FreeItem(item, slotitem->ItemResRef, false);
			return ASI_FAILED;
		}
	}

	//CanUseItemType will check actor's class bits too
	Slottype = core->CanUseItemType(Slottype, item, actor, true) & SLOT_UMD_MASK;
	//resolve the equipping sound, it needs to be resolved before
	OverrideSound(slotitem->ItemResRef, Sound, IS_DROP);

	//freeing the item before returning
	core->gamedata->FreeItem(item, slotitem->ItemResRef, false);
	if (!Slottype) {
		return ASI_FAILED;
	}
	int res = actor->inventory.AddSlotItem(slotitem, Slot, Slottype, ranged);
	if (res) {
		//release it only when fully placed
		if (res == ASI_SUCCESS) {
			core->ReleaseDraggedItem();
		}
		// res == ASI_PARTIAL
		//EquipItem (in AddSlotItem) already called RefreshEffects
		actor->ReinitQuickSlots();
		//couldn't place item there, try swapping (only if slot is explicit)
	} else if (Slot >= 0) {
		//swapping won't cure this
		HCStrings msg = actor->inventory.WhyCantEquip(Slot, slotitem->Flags & IE_INV_ITEM_TWOHANDED, ranged);
		if (msg != HCStrings::count) {
			displaymsg->DisplayConstantString(msg, GUIColors::WHITE);
			return ASI_FAILED;
		}
		// pst: also check TNO earing/eye silliness: both share the same slot type
		if (Slottype == 1 && !CheckEyeEarMatch(slotitem, Slot)) {
			displaymsg->DisplayConstantString(HCStrings::WrongItemType, GUIColors::WHITE);
			return ASI_FAILED;
		}
		CREItem* tmp = TryToUnequip(actor, Slot, 0);
		if (tmp) {
			//this addslotitem MUST succeed because the slot was
			//just emptied (canuseitemtype already confirmed too)
			actor->inventory.AddSlotItem(slotitem, Slot, Slottype);
			core->ReleaseDraggedItem();
			gs::DragItem(tmp);
			// switched items, not returned by normal AddSlotItem
			res = ASI_SWAPPED;
			//EquipItem (in AddSlotItem) already called RefreshEffects
			actor->RefreshEffects();
			actor->ReinitQuickSlots();
			core->SetEventFlag(EF_SELECTION);
		} else {
			res = ASI_FAILED;
		}
	} else {
		displaymsg->DisplayConstantString(HCStrings::InventoryFull, GUIColors::WHITE);
	}

	if (!Sound.IsEmpty()) {
		core->GetAudioPlayback().Play(Sound, AudioPreset::ScreenAction, SFXChannel::GUI);
	}
	return res;
}

// GemRB_IsDraggingItem
bool IsDraggingItem()
{
	return core->GetDraggedItem() != nullptr;
}

// GemRB_CanUseItemType
int CanUseItemType(int SlotType, const ResRef& ItemName, int globalID, bool Equipped)
{
	if (ItemName.IsEmpty()) {
		return 0;
	}
	const Item* item = core->gamedata->GetItem(ItemName, true);
	if (!item) {
		Log(LogLevel::Message, "GUIScript", "Cannot find item {} to check!", ItemName);
		return 0;
	}
	const Actor* actor = globalID ? ActorByID(globalID) : nullptr;
	int ret = core->CanUseItemType(SlotType, item, actor, false, Equipped);
	core->gamedata->FreeItem(item, ItemName, false);
	return ret;
}

// GemRB_GetEquippedAmmunition
int GetEquippedAmmunition(int globalID)
{
	const Actor* actor = GetActor(globalID);
	int ret = actor->inventory.GetEquippedSlot();
	int effect = core->QuerySlotEffects(ret);
	if (effect == SLOT_EFFECT_MISSILE) {
		return int(core->FindSlot(ret));
	}
	return -1;
}

// GemRB_GetMaxEncumbrance
int GetMaxEncumbrance(int globalID)
{
	return GetActor(globalID)->GetMaxEncumbrance();
}

// GemRB_GameGetPartyGold
int GameGetPartyGold()
{
	ie::Game* game = core->GetGame();
	if (!game) throw std::runtime_error("No game loaded!");
	return int(game->PartyGold);
}

// GemRB_LeaveContainer
void LeaveContainer()
{
	core->CloseCurrentContainer();
}

// GemRB_ChangeContainerItem
void ChangeContainerItem(int globalID, int Slot, int action)
{
	ie::Game* game = core->GetGame();
	if (!game) throw std::runtime_error("No game loaded!");

	Container* container;
	Actor* actor = nullptr;

	if (globalID) {
		if (globalID > 1000) {
			actor = game->GetActorByGlobalID(globalID);
		} else {
			actor = game->FindPC(globalID);
		}
		if (!actor) throw std::runtime_error("Actor not found!");
		const Map* map = actor->GetCurrentArea();
		if (!map) throw std::runtime_error("No current area!");
		container = map->TMap->GetContainer(actor->Pos, IE_CONTAINER_PILE);
	} else {
		actor = core->GetFirstSelectedPC(false);
		container = core->GetCurrentContainer();
	}
	if (!actor) throw std::runtime_error("Actor not found!");
	if (!container) throw std::runtime_error("No current container!");

	ResRef Sound;
	CREItem* si;
	int res;

	if (action) { //get stuff from container
		if (Slot < 0 || Slot >= int(container->inventory.GetSlotCount())) {
			throw std::runtime_error("Invalid Container slot!");
		}

		si = container->inventory.GetSlotItem(Slot);
		res = core->CanMoveItem(si);
		if (!res) { //cannot move
			Log(LogLevel::Message, "GUIScript", "Cannot move item, it is undroppable!");
			return;
		}

		// check for full inventory up front to prevent unnecessary shuffling of container
		// items; note that shuffling will still occur when picking up stacked items where
		// not the entire stack fits
		if (res == -1) { // not gold
			if (actor->inventory.FindCandidateSlot(SLOT_INVENTORY, 0, si->ItemResRef) == -1) {
				return;
			}
		}

		//this will update the container
		si = container->RemoveItem(Slot, 0);
		if (!si) {
			Log(LogLevel::Warning, "GUIScript", "Cannot move item, there is something weird!");
			return;
		}
		OverrideSound(si->ItemResRef, Sound, IS_DROP);
		if (res != -1) { //it is gold!
			game->PartyGold += res;
			delete si;
		} else {
			res = actor->inventory.AddSlotItem(si, SLOT_ONLYINVENTORY);
			if (res != ASI_SUCCESS) { //putting it back
				container->AddItem(si);
			}
		}
	} else { //put stuff in container, simple!
		res = core->CanMoveItem(actor->inventory.GetSlotItem(core->QuerySlot(Slot)));
		if (!res) { //cannot move
			Log(LogLevel::Message, "GUIScript", "Cannot move item, it is undroppable!");
			return;
		}

		si = actor->inventory.RemoveItem(core->QuerySlot(Slot));
		if (!si) {
			Log(LogLevel::Warning, "GUIScript", "Cannot move item, there is something weird!");
			return;
		}
		OverrideSound(si->ItemResRef, Sound, IS_GET);
		actor->ReinitQuickSlots();

		if (res != -1) { //it is gold!
			game->PartyGold += res;
			delete si;
		} else {
			container->AddItem(si);
		}
	}

	if (!Sound.IsEmpty()) {
		core->GetAudioPlayback().Play(Sound, AudioPreset::ScreenAction, SFXChannel::GUI);
	}
}

// GemRB_EvaluateString
bool EvaluateString(const char* String, bool quiet)
{
	ie::Game* game = core->GetGame();
	if (!game) throw std::runtime_error("No game loaded!");
	if (GameScript::EvaluateString(game->GetCurrentArea(), String)) {
		if (!quiet) Log(LogLevel::Debug, "GUIScript", "{} returned True", String);
		return true;
	}
	if (!quiet) Log(LogLevel::Debug, "GUIScript", "{} returned False", String);
	return false;
}

// GemRB_SetGlobal
void SetGlobal(const char* Variable, const char* ctx, int Value)
{
	Scriptable* Sender = nullptr;
	ie::Game* game = core->GetGame();
	if (!game) throw std::runtime_error("No game loaded!");

	ResRef context(ctx);
	if (context == "MYAREA" || context == "LOCALS") {
		GameControl* gc = core->GetGameControl();
		if (!gc) throw std::runtime_error("Can't find GameControl!");
		Sender = (Scriptable*) gc->GetLastActor();
		if (!Sender) {
			Sender = (Scriptable*) game->GetCurrentArea();
		}
		if (!Sender) {
			Log(LogLevel::Error, "GUIScript", "No Sender!");
			return;
		}
	} // else GLOBAL, area name or KAPUTZ

	SetVariable(Sender, StringParam(Variable), Value, context);
}

}

namespace GUIClasses {

// GemRB_Button_SetPLT: colors maps a color stat (IE_METAL_COLOR...) to its value
void SetPLT(Button* btn, const ResRef& resRef, const std::map<unsigned int, int>& colors, int type)
{
	if (!btn) throw std::runtime_error("SetPLT: no button");

	//empty image
	if (resRef.IsEmpty() || IsStar(resRef)) {
		btn->SetPicture(nullptr);
		return;
	}

	// the 8th doesn't have a stat, so it will always be 0 (not -1 just to maintain parity with previous code)
	ieDword col[8] { ieDword(-1), ieDword(-1), ieDword(-1), ieDword(-1), ieDword(-1), ieDword(-1), ieDword(-1), 0 };
	unsigned int keys[8] { IE_METAL_COLOR, IE_MINOR_COLOR, IE_MAJOR_COLOR, IE_SKIN_COLOR, IE_LEATHER_COLOR, IE_ARMOR_COLOR, IE_HAIR_COLOR };
	for (int i = 0; i < 8; ++i) {
		auto it = colors.find(keys[i]);
		if (it != colors.end()) {
			col[i] = ieDword(it->second);
		}
	}

	Holder<Sprite2D> Picture;
	Holder<Sprite2D> Picture2;

	// NOTE: it seems nobody actually wants to use external palettes!
	// the only users with external plts are in bg2, but they don't match the bam:
	//   lvl9 shapeshift targets: troll, golem, fire elemental, illithid, wolfwere
	// 1pp deliberately breaks palettes for the bam to be used (so the original did support)
	// ... but also not all are identical and we'd be missing half-orcs
	// so we need to prefer PLTs to BAMs, but avoid bad ones
	ResourceHolder<PalettedImageMgr> im = core->gamedata->GetResourceHolder<PalettedImageMgr>(resRef, true, IE_PLT_CLASS_ID);
	if (!im) {
		// the PLT doesn't exist or is bad, so try BAM
		Picture = GetPaperdollImage(resRef, col[0] == 0xFFFFFFFF ? 0 : col, Picture2, (unsigned int) type);
		if (!Picture) {
			Log(LogLevel::Error, "Button_SetPLT", "Paperdoll picture is null ({})", resRef);
			return;
		}
	} else {
		// use PLT
		Picture = im->GetSprite2D(type, col);
		if (!Picture) {
			Log(LogLevel::Error, "Button_SetPLT", "Picture is null ({})", resRef);
		}
	}

	if (type == 0)
		btn->ClearPictureList();
	btn->StackPicture(Picture);
	if (Picture2) {
		btn->SetFlags(IE_GUI_BUTTON_BG1_PAPERDOLL, BitOp::OR);
		btn->StackPicture(Picture2);
	} else if (type == 0) {
		btn->SetFlags(IE_GUI_BUTTON_BG1_PAPERDOLL, BitOp::NAND);
	}
}

}

}

namespace ie::gs::GemRB {

struct SpecialItem {
	ResRef resref;
	ieStrRef value = ieStrRef::INVALID;
};
static std::vector<SpecialItem> SpecialItems;

static void ReadSpecialItems()
{
	AutoTable tab = core->gamedata->LoadTable("itemspec", true);
	if (tab) {
		TableMgr::index_t SpecialItemsCount = tab->GetRowCount();
		SpecialItems.resize(SpecialItemsCount);
		for (TableMgr::index_t i = 0; i < SpecialItemsCount; i++) {
			SpecialItems[i].resref = tab->GetRowName(i);
			//if there are more flags, compose this value into a bitfield
			SpecialItems[i].value = tab->QueryFieldAsStrRef(i, 0);
		}
	}
}

// GemRB_HasSpecialSpell
bool HasSpecialSpell(int globalID, int specialtype, int useup)
{
	Actor* actor = GetActor(globalID);
	core->gamedata->GetSpecialSpell("noop");
	const auto& special_spells = core->gamedata->GetSpecialSpells();
	size_t i = special_spells.size();
	if (i == 0) {
		throw std::runtime_error("Game has no splspec.2da table!");
	}
	bool found = false;
	while (i--) {
		if (specialtype & special_spells[i].flags) {
			if (actor->spellbook.HaveSpell(special_spells[i].resref, useup)) {
				found = true;
				break;
			}
		}
	}
	return found;
}

// GemRB_HasSpecialItem
int HasSpecialItem(int globalID, int itemtype, int useup)
{
	if (SpecialItems.empty()) {
		ReadSpecialItems();
	}
	Actor* actor = GetActor(globalID);
	size_t i = SpecialItems.size();
	int slot = -1;
	while (i--) {
		if (itemtype & ieDword(SpecialItems[i].value)) {
			slot = actor->inventory.FindItem(SpecialItems[i].resref, 0);
			if (slot == -1) continue;
			// check if candidate is good enough — not depleted
			const CREItem* si = actor->inventory.GetSlotItem(slot);
			if (!si->Usages[0]) continue;
			if (useup) {
				break;
			} else {
				return 1;
			}
		}
	}
	if (slot < 0) {
		return 0;
	}
	if (useup) {
		//use the found item's first usage
		useup = actor->UseItem((ieDword) slot, 0, actor, UI_SILENT | UI_FAKE | UI_NOAURA);
	}
	return useup;
}

// GemRB_SetupQuickItemSlot
void SetupQuickItemSlot(int globalID, int qslotID, int slotIn, int headerIndex, bool translation)
{
	Actor* actor = GetActor(globalID);
	ieWord slot = ieWord(slotIn);
	if (translation) {
		slot = static_cast<ieWord>(core->QuerySlot(slot));
	}
	// recache info for potentially changed ammo or weapon ability
	actor->inventory.SetEquipped(static_cast<ieWordSigned>(actor->inventory.GetEquipped()), ieWord(headerIndex)); // reset EquippedHeader
	actor->SetupQuickSlot(qslotID, slot, ieWord(headerIndex));
	actor->inventory.CacheAllWeaponInfo(); // needs to happen after SetupQuickSlot, so QuickWeaponHeaders is updated already
}

// GemRB_LearnSpell
int LearnSpell(int globalID, const ResRef& spell, int flags, int booktype, int level)
{
	Actor* actor = GetActor(globalID);
	if (booktype != -1) booktype = 1 << booktype;
	int ret = actor->LearnSpell(spell, flags, booktype, level); // returns 0 on success
	if (!ret) core->SetEventFlag(EF_ACTION);
	return ret;
}

// GemRB_RemoveItem
bool RemoveItem(int globalID, int Slot, int Count)
{
	Actor* actor = GetActor(globalID);
	Slot = core->QuerySlot(Slot);
	actor->inventory.UnEquipItem(Slot, false);
	CREItem* si = actor->inventory.RemoveItem(Slot, Count);
	if (si) {
		delete si;
		return true;
	}
	return false;
}

// GemRB_PlaySound with a defsound.2da index
void PlayDefaultSound(int index, const char* channelName)
{
	SFXChannel channel = SFXChannel::GUI;
	if (channelName) {
		channel = AudioSettings::GetChannelByName(StringView { channelName });
	}
	core->GetAudioPlayback().PlayDefaultSound(index, channel);
}

// GemRB_ChangeItemFlag
bool ChangeItemFlag(int globalID, int Slot, int Flags, BitOp Mode)
{
	const Actor* actor = GetActor(globalID);
	return actor->inventory.ChangeItemFlag(core->QuerySlot(Slot), Flags, Mode);
}

// GemRB_ValidTarget
bool ValidTarget(int globalID, int flags)
{
	const Actor* actor = GetActor(globalID);
	return actor->ValidTarget(flags, actor);
}

// GemRB_GetAvatarsValue
ResRef GetAvatarsValue(int globalID, int col)
{
	const Actor* actor = GetActor(globalID);
	return ResRef(actor->GetAnims()->GetArmourLevel(col));
}

// GemRB_GetCombatDetails(pc, leftorright)["Style"]; nullopt where the dict is empty
std::optional<int> GetCombatDetailsStyle(int globalID, int leftorright)
{
	Actor* actor = GetActor(globalID);
	leftorright = leftorright & 1;
	int tohit = 20;
	int DamageBonus = 0;
	int CriticalBonus = 0;
	int speed = 0;
	int style = 0;
	if (actor->GetStat(IE_STATE_ID) & STATE_DEAD) {
		// equipment was dropped, just simplify and not report fists
		return std::nullopt;
	}
	if (!actor->GetCombatDetails(tohit, leftorright, DamageBonus, speed, CriticalBonus, style, nullptr)) {
		Log(LogLevel::Error, "GUIScript", "Serious problem in GetCombatDetails: could not find the hitting header!");
		return std::nullopt;
	}
	return style;
}


// ---------------------------------------------------------------- stores
// GemRB GUIScript.cpp: the store calls GUISTORE uses

static Store* rhstore = nullptr;

static Store* CurrentStoreOrThrow()
{
	Store* store = core->GetCurrentStore();
	if (!store) throw std::runtime_error("No current store!");
	return store;
}

// GemRB_EnterStore
void EnterStore(const ResRef& storeRef)
{
	//stores are cached, bags could be opened while in shops
	//so better just switch to the requested store silently
	//the core will be intelligent enough to not do excess work
	core->SetCurrentStore(storeRef, 0);

	core->SetEventFlag(EF_OPENSTORE);
}

// GemRB_LeaveStore
void LeaveStore()
{
	core->CloseCurrentStore();
	core->ResetEventFlag(EF_OPENSTORE);
	core->SetEventFlag(EF_PORTRAIT);
}

// GemRB_LoadRighthandStore
void LoadRighthandStore(const ResRef& storeRef)
{
	Store* newrhstore = core->gamedata->GetStore(storeRef);
	if (rhstore && rhstore != newrhstore) {
		core->gamedata->SaveStore(rhstore);
	}
	rhstore = newrhstore;
}

// GemRB_CloseRighthandStore
void CloseRighthandStore()
{
	core->gamedata->SaveStore(rhstore);
	rhstore = nullptr;
}

constexpr size_t STORE_BUTTON_COUNT = 7;
using StoreButtons = std::array<StoreActionType, STORE_BUTTON_COUNT>;
static EnumArray<StoreType, StoreButtons> storebuttons {
	StoreButtons { //store
		       StoreActionType::BuySell,
		       StoreActionType::Identify | StoreActionType::Optional,
		       StoreActionType::Steal | StoreActionType::Optional,
		       StoreActionType::Donate | StoreActionType::Optional,
		       StoreActionType::Cure | StoreActionType::Optional,
		       StoreActionType::Drink | StoreActionType::Optional,
		       StoreActionType::RoomRent | StoreActionType::Optional },
	StoreButtons { // tavern
		       StoreActionType::Drink,
		       StoreActionType::BuySell | StoreActionType::Optional,
		       StoreActionType::Identify | StoreActionType::Optional,
		       StoreActionType::Steal | StoreActionType::Optional,
		       StoreActionType::Donate | StoreActionType::Optional,
		       StoreActionType::Cure | StoreActionType::Optional,
		       StoreActionType::RoomRent | StoreActionType::Optional },
	StoreButtons { // inn
		       StoreActionType::RoomRent,
		       StoreActionType::BuySell | StoreActionType::Optional,
		       StoreActionType::Drink | StoreActionType::Optional,
		       StoreActionType::Steal | StoreActionType::Optional,
		       StoreActionType::Identify | StoreActionType::Optional,
		       StoreActionType::Donate | StoreActionType::Optional,
		       StoreActionType::Cure | StoreActionType::Optional },
	StoreButtons { // temple
		       StoreActionType::Cure,
		       StoreActionType::Donate | StoreActionType::Optional,
		       StoreActionType::BuySell | StoreActionType::Optional,
		       StoreActionType::Identify | StoreActionType::Optional,
		       StoreActionType::Steal | StoreActionType::Optional,
		       StoreActionType::Drink | StoreActionType::Optional,
		       StoreActionType::RoomRent | StoreActionType::Optional },
	StoreButtons { // iwd container
		       StoreActionType::BuySell,
		       StoreActionType::None, StoreActionType::None, StoreActionType::None, StoreActionType::None, StoreActionType::None, StoreActionType::None },
	StoreButtons { // no need to steal from your own container (original engine had STEAL instead of DRINK)
		       StoreActionType::BuySell,
		       StoreActionType::Identify | StoreActionType::Optional,
		       StoreActionType::Drink | StoreActionType::Optional,
		       StoreActionType::Cure | StoreActionType::Optional,
		       StoreActionType::None, StoreActionType::None, StoreActionType::None },
	StoreButtons { // gemrb specific store type: (temple 2), added steal, removed identify
		       StoreActionType::BuySell,
		       StoreActionType::Steal | StoreActionType::Optional,
		       StoreActionType::Donate | StoreActionType::Optional,
		       StoreActionType::Cure | StoreActionType::Optional,
		       StoreActionType::None, StoreActionType::None, StoreActionType::None }
};

//buy/sell, identify, steal, cure, donate, drink, rent
static const EnumArray<StoreActionType, StoreActionFlags> storeBits { StoreActionFlags::Buy | StoreActionFlags::Sell, StoreActionFlags::ID, StoreActionFlags::Steal,
								      StoreActionFlags::Cure, StoreActionFlags::Donate, StoreActionFlags::Drink, StoreActionFlags::Rent };

// GemRB_GetStore
std::optional<StoreInfo> GetStore(bool rh)
{
	Store* store = rh ? rhstore : core->GetCurrentStore();
	if (!store) {
		return std::nullopt;
	}
	if (store->Type > StoreType::Bag) {
		store->Type = StoreType::Bag;
	}

	StoreInfo info;
	info.StoreType = static_cast<int>(store->Type);
	info.StoreName = store->StoreName;
	info.StoreDrinkCount = int(store->DrinksCount);
	info.StoreCureCount = int(store->CuresCount);
	info.StoreItemCount = store->GetRealStockSize();
	info.StoreCapacity = int(store->Capacity);
	info.StoreOwner = int(store->GetOwnerID());
	for (size_t i = 0; i < 4; i++) {
		ieDword bit = 1 << i;
		if (store->AvailableRooms & bit) {
			info.StoreRoomPrices[i] = int(store->RoomPrices[i]);
		}
	}

	size_t i = 0;
	for (auto bit : storebuttons[store->Type]) {
		if (bool(bit & StoreActionType::Optional)) {
			bit &= ~StoreActionType::Optional;
			//check if the type was disabled
			if (!(store->Flags & storeBits[bit])) {
				continue;
			}
		} else if (bit == StoreActionType::None) {
			continue;
		}
		info.StoreButtons[i++] = int(under_t<StoreActionType>(bit));
	}

	info.StoreFlags = int(under_t<StoreActionFlags>(store->Flags));
	info.TavernRumour = store->RumoursTavern;
	info.TempleRumour = store->RumoursTemple;
	info.IDPrice = int(store->IDPrice);
	info.Lore = int(store->Lore);
	info.Depreciation = int(store->DepreciationRate);
	info.SellMarkup = int(store->SellMarkup);
	info.BuyMarkup = int(store->BuyMarkup);
	info.StealFailure = int(store->StealFailureChance);
	return info;
}

// GemRB_IsValidStoreItem
int IsValidStoreItem(int globalID, int Slot, int type)
{
	const Actor* actor = GetActor(globalID);
	const Store* store = CurrentStoreOrThrow();

	ResRef ItemResRef;
	ieDword Flags;

	if (type) {
		const STOItem* si = nullptr;
		if (type != 2) {
			si = store->GetItem(Slot, true);
		} else if (rhstore) {
			si = rhstore->GetItem(Slot, true);
		}
		if (!si) {
			return 0;
		}
		ItemResRef = si->ItemResRef;
		Flags = si->Flags;
	} else {
		const CREItem* si = actor->inventory.GetSlotItem(core->QuerySlot(Slot));
		if (!si) {
			return 0;
		}
		ItemResRef = si->ItemResRef;
		Flags = si->Flags;
	}
	const Item* item = core->gamedata->GetItem(ItemResRef, true);
	if (!item) {
		Log(LogLevel::Error, "GUIScript", "Invalid resource reference: {}", ItemResRef);
		return 0;
	}

	StoreActionFlags ret = store->AcceptableItemType(item->ItemType, Flags, type == 0 || type == 2);
	if (actor->GetBase(IE_PICKPOCKET) <= 0) {
		ret &= ~StoreActionFlags::Steal;
	}

	//don't allow putting a bag into itself
	if (ItemResRef == store->Name) {
		ret &= ~StoreActionFlags::Sell;
	}
	//this is a hack to report on selected items
	if (Flags & IE_INV_ITEM_SELECTED) {
		ret |= StoreActionFlags::Select;
	}

	//don't allow overstuffing bags
	if (store->Capacity && store->Capacity <= store->GetRealStockSize()) {
		ret = (ret | StoreActionFlags::Capacity) & ~StoreActionFlags::Sell;
	}

	//buying into bags respects bags' limitations
	if (rhstore && type != 0) {
		StoreActionFlags accept = rhstore->AcceptableItemType(item->ItemType, Flags, true);
		if (!(accept & StoreActionFlags::Sell)) {
			ret &= ~StoreActionFlags::Buy;
		}
		//probably won't happen in sane games, but doesn't hurt to check
		if (!(accept & StoreActionFlags::Buy)) {
			ret &= ~StoreActionFlags::Sell;
		}

		if (rhstore->Capacity && rhstore->Capacity <= rhstore->GetRealStockSize()) {
			ret = (ret | StoreActionFlags::Capacity) & ~StoreActionFlags::Buy;
		}
	}

	core->gamedata->FreeItem(item, ItemResRef, false);
	return int(under_t<StoreActionFlags>(ret));
}

// GemRB_FindStoreItem
int FindStoreItem(const ResRef& resref)
{
	const Store* store = CurrentStoreOrThrow();

	int Slot = int(store->FindItem(resref, false));
	if (Slot == -1) {
		return 0;
	}
	const STOItem* si = store->GetItem(Slot, true);
	if (!si) {
		// shouldn't be possible, item vanished
		return 0;
	}

	if (si->InfiniteSupply == -1) {
		// change this if it is ever needed for something else than depreciation calculation
		return 0;
	} else {
		return int(si->AmountInStock);
	}
}

// GemRB_SetPurchasedAmount
void SetPurchasedAmount(int Slot, int tmp, int type)
{
	ieDword amount = (ieDword) tmp;
	const Store* store = type ? rhstore : core->GetCurrentStore();
	if (!store) {
		throw std::runtime_error("No current store!");
	}
	STOItem* si = store->GetItem(Slot, true);
	if (!si) {
		throw std::runtime_error("Store item not found!");
	}

	if (si->InfiniteSupply != -1) {
		if (si->AmountInStock < amount) {
			amount = si->AmountInStock;
		}
	}
	si->PurchasedAmount = static_cast<ieWord>(amount);
	if (amount) {
		si->Flags |= IE_INV_ITEM_SELECTED;
	} else {
		si->Flags &= ~IE_INV_ITEM_SELECTED;
	}
}

// a bunch of duplicated code moved from GemRB_ChangeStoreItem()
static int SellBetweenStores(STOItem* si, StoreActionFlags action, Store* store)
{
	CREItem ci(si);
	ci.Flags &= ~IE_INV_ITEM_SELECTED;
	if (action == StoreActionFlags::Steal) {
		ci.Flags |= IE_INV_ITEM_STOLEN;
	}

	while (si->PurchasedAmount) {
		//store/bag is at full capacity
		if (store->Capacity && (store->Capacity <= store->GetRealStockSize())) {
			Log(LogLevel::Message, "GUIScript", "Store is full.");
			return ASI_FAILED;
		}
		if (si->InfiniteSupply != -1) {
			if (!si->AmountInStock) {
				break;
			}
			si->AmountInStock--;
		}
		si->PurchasedAmount--;
		store->AddItem(&ci);
	}
	return ASI_SUCCESS;
}

static int ChangeSelectedStoreItem(Store* store, int slot, Actor* actor, StoreActionFlags action)
{
	int res = ASI_FAILED;

	switch (action) {
		case StoreActionFlags::Buy:
		case StoreActionFlags::Steal:
			{
				STOItem* si = store->GetItem(slot, true);
				if (!si) {
					throw std::runtime_error("Store item not found!");
				}
				si->Flags ^= IE_INV_ITEM_SELECTED;
				if (si->Flags & IE_INV_ITEM_SELECTED) {
					si->PurchasedAmount = 1;
				} else {
					si->PurchasedAmount = 0;
				}
				res = ASI_SUCCESS;
				break;
			}
		case StoreActionFlags::Sell:
		case StoreActionFlags::ID:
			{
				if (!rhstore) {
					//this is not removeitem, because the item is just marked
					CREItem* si = actor->inventory.GetSlotItem(core->QuerySlot(slot));
					if (!si) {
						throw std::runtime_error("Item not found!");
					}
					si->Flags ^= IE_INV_ITEM_SELECTED;
				} else {
					STOItem* si = rhstore->GetItem(slot, true);
					if (!si) {
						throw std::runtime_error("Bag item not found!");
					}
					si->Flags ^= IE_INV_ITEM_SELECTED;
					if (si->Flags & IE_INV_ITEM_SELECTED) {
						si->PurchasedAmount = 1;
					} else {
						si->PurchasedAmount = 0;
					}
				}
				res = ASI_SUCCESS;
				break;
			}
		default:
			break;
	}
	return res;
}

static int ChangeStoreItem(Store* store, int slot, Actor* actor, StoreActionFlags action)
{
	int res = ASI_FAILED;

	switch (action) {
		case StoreActionFlags::Steal:
		case StoreActionFlags::Buy:
			{
				STOItem* si = store->GetItem(slot, true);
				if (!si) {
					throw std::runtime_error("Store item not found!");
				}
				//always stealing only one item
				if (action == StoreActionFlags::Steal) {
					si->PurchasedAmount = 1;
				}
				if (!rhstore) {
					//the amount of items is stored in si->PurchasedAmount
					//it will adjust AmountInStock/PurchasedAmount
					actor->inventory.AddStoreItem(si, action == StoreActionFlags::Steal ? StoreActionType::Steal : StoreActionType::BuySell);
				} else {
					SellBetweenStores(si, action, rhstore);
				}
				if (si->PurchasedAmount) {
					//was not able to buy it due to lack of space
					res = ASI_FAILED;
					break;
				}
				// save the resref, since the pointer may get freed
				ResRef itemResRef = si->ItemResRef;
				//if no item remained, remove it
				if (si->AmountInStock) {
					si->Flags &= ~IE_INV_ITEM_SELECTED;
				} else {
					store->RemoveItem(si);
					delete si;
				}

				// play the item's inventory sound
				ResRef SoundItem;
				OverrideSound(itemResRef, SoundItem, IS_DROP);
				if (!SoundItem.IsEmpty()) {
					// speech means we'll only play the last sound if multiple items were bought
					core->GetAudioPlayback().PlaySpeech(SoundItem.c_str(), core->GetAudioSettings().ConfigPresetScreenAction(SFXChannel::GUI));
				}
				res = ASI_SUCCESS;
				break;
			}
		case StoreActionFlags::ID:
			{
				if (!rhstore) {
					CREItem* si = actor->inventory.GetSlotItem(core->QuerySlot(slot));
					if (!si) {
						throw std::runtime_error("Item not found!");
					}
					si->Flags |= IE_INV_ITEM_IDENTIFIED;
				} else {
					STOItem* si = rhstore->GetItem(slot, true);
					if (!si) {
						throw std::runtime_error("Bag item not found!");
					}
					si->Flags |= IE_INV_ITEM_IDENTIFIED;
				}
				res = ASI_SUCCESS;
				break;
			}
		case StoreActionFlags::Sell:
			{
				//store/bag is at full capacity
				if (store->Capacity && (store->Capacity <= store->GetRealStockSize())) {
					Log(LogLevel::Message, "GUIScript", "Store is full.");
					res = ASI_FAILED;
					break;
				}

				if (rhstore) {
					STOItem* si = rhstore->GetItem(slot, true);
					if (!si) {
						throw std::runtime_error("Bag item not found!");
					}
					res = SellBetweenStores(si, action, store);

					//if no item remained, remove it
					if (si->AmountInStock) {
						si->Flags &= ~IE_INV_ITEM_SELECTED;
					} else {
						rhstore->RemoveItem(si);
						delete si;
					}
				} else {
					//this is removeitem, because the item leaves our inventory
					CREItem* si = actor->inventory.RemoveItem(core->QuerySlot(slot));
					if (!si) {
						throw std::runtime_error("Item not found!");
					}
					//well, it shouldn't be sold at all, but if it is here
					//it will vanish!!!
					if (!si->Expired && (si->Flags & IE_INV_ITEM_RESELLABLE)) {
						si->Flags &= ~IE_INV_ITEM_SELECTED;
						store->AddItem(si);
					}
					delete si;
					res = ASI_SUCCESS;
				}
				break;
			}
		default:
			break;
	}
	return res;
}

// GemRB_ChangeStoreItem
int ChangeStoreItem(int globalID, int slot, int actint)
{
	Actor* actor = GetActor(globalID);
	Store* store = CurrentStoreOrThrow();

	StoreActionFlags action = static_cast<StoreActionFlags>(actint);
	if (bool(action & StoreActionFlags::Select)) {
		return ChangeSelectedStoreItem(store, slot, actor, action ^ StoreActionFlags::Select);
	}

	return ChangeStoreItem(store, slot, actor, action);
}

// GemRB_GetStoreItem
std::optional<StoreItem> GetStoreItem(int index, bool rh)
{
	const Store* store = rh ? rhstore : core->GetCurrentStore();
	if (!store) {
		throw std::runtime_error("No current store!");
	}
	if (index >= store->GetRealStockSize()) {
		Log(LogLevel::Warning, "GUIScript", "Item is not available???");
		return std::nullopt;
	}

	const STOItem* si = store->GetItem(index, true);
	if (!si) {
		Log(LogLevel::Warning, "GUIScript", "Item is not available???");
		return std::nullopt;
	}

	StoreItem out;
	out.ItemResRef = si->ItemResRef;
	out.Usages = { int(si->Usages[0]), int(si->Usages[1]), int(si->Usages[2]) };
	out.Flags = si->Flags;
	out.Purchased = int(si->PurchasedAmount);

	if (si->InfiniteSupply == -1) {
		out.Amount = -1;
	} else {
		out.Amount = int(si->AmountInStock);
	}

	const Item* item = core->gamedata->GetItem(si->ItemResRef, true);
	if (!item) {
		Log(LogLevel::Warning, "GUIScript", "Item is not available???");
		return std::nullopt;
	}

	int identified = !!(si->Flags & IE_INV_ITEM_IDENTIFIED);
	out.ItemName = item->GetItemName(identified);
	out.ItemDesc = item->GetItemDesc(identified);

	int price = int(item->Price * store->SellMarkup / 100);
	// depreciation is handled on the GUISTORE side

	price *= si->Usages[0];

	//is this correct?
	if (price < 1) {
		price = 1;
	}
	out.Price = price;

	core->gamedata->FreeItem(item, si->ItemResRef, false);
	return out;
}

// GemRB_GetStoreDrink
std::optional<StoreDrink> GetStoreDrink(int index)
{
	const Store* store = CurrentStoreOrThrow();
	if (index >= (int) store->DrinksCount) {
		return std::nullopt;
	}

	const STODrink* drink = store->GetDrink(index);
	return StoreDrink { drink->DrinkName, int(drink->Price), int(drink->Strength) };
}

static ieStrRef GetSpellDesc(const ResRef& CureResRef)
{
	AutoTable tab = core->gamedata->LoadTable("speldesc");
	if (!tab) {
		return ieStrRef::INVALID;
	}
	return tab->QueryFieldAsStrRef(CureResRef, "DESCRIPTION");
}

// GemRB_GetStoreCure
std::optional<StoreCure> GetStoreCure(int index)
{
	const Store* store = CurrentStoreOrThrow();
	if (index >= (int) store->CuresCount) {
		return std::nullopt;
	}
	const STOCure* cure = store->GetCure(index);
	return StoreCure { cure->CureResRef, int(cure->Price), GetSpellDesc(cure->CureResRef) };
}

// GemRB_GetRumour
ieStrRef GetRumour(int percent, const ResRef& rumourRef)
{
	if (RAND(0, 99) >= percent) {
		return ieStrRef(-1);
	}

	return core->GetRumour(rumourRef);
}

// GemRB_StealFailed
void StealFailed()
{
	ie::Game* game = core->GetGame();
	if (!game) throw std::runtime_error("No game loaded!");

	const Store* store = CurrentStoreOrThrow();
	const Map* map = game->GetCurrentArea();
	if (!map) throw std::runtime_error("No current area!");

	Actor* owner = map->GetActorByGlobalID(store->GetOwnerID());
	if (!owner) owner = game->GetActorByGlobalID(store->GetOwnerID());
	if (!owner) {
		Log(LogLevel::Warning, "GUIScript", "No owner found!");
		return;
	}
	const Actor* attacker = game->FindPC(game->GetSelectedPCSingle());
	if (!attacker) {
		Log(LogLevel::Warning, "GUIScript", "No thief found!");
		return;
	}

	// apply the reputation penalty
	int repmod = core->gamedata->GetReputationMod(2);
	if (repmod) {
		game->SetReputation(game->Reputation + repmod);
	}

	//not sure if this is ok
	//owner->LastDisarmFailed = attacker->GetGlobalID();
	if (core->HasFeature(GFFlags::STEAL_IS_ATTACK)) {
		owner->AttackedBy(attacker);
	}
	owner->AddTrigger(TriggerEntry(trigger_stealfailed, attacker->GetGlobalID()));
}

// GemRB_GetSlots
std::vector<int> GetSlots(int globalID, int SlotType, int flag)
{
	const Actor* actor = GetActor(globalID);

	std::vector<int> out;
	int MaxCount = static_cast<int>(core->SlotTypes);
	for (int i = 0; i < MaxCount; i++) {
		int id = core->QuerySlot(i);
		if ((core->QuerySlotType(id) & (ieDword) SlotType) != (ieDword) SlotType) {
			continue;
		}
		const CREItem* slot = actor->inventory.GetSlotItem(id);
		if (flag) {
			if (flag < 0 && slot) continue;
			if (flag > 0 && !slot) continue;
		}
		out.push_back(i);
	}
	return out;
}

// GemRB_GetSpell
std::optional<SpellInfo> GetSpell(const ResRef& resref, bool silent)
{
	if (silent && !core->gamedata->Exists(resref, IE_SPL_CLASS_ID, true)) {
		return std::nullopt;
	}

	const Spell* spell = core->gamedata->GetSpell(resref, silent);
	if (!spell) {
		return std::nullopt;
	}

	SpellInfo info;
	info.SpellType = int(spell->SpellType);
	info.SpellName = spell->SpellName;
	info.SpellDesc = spell->SpellDesc;
	info.SpellbookIcon = spell->SpellbookIcon;
	info.SpellExclusion = int(spell->ExclusionSchool); //this will list school exclusions and alignment
	info.SpellDivine = int(spell->PriestType); //this will tell apart a priest spell from a druid spell
	info.SpellSchool = int(spell->PrimaryType);
	info.SpellSecondary = int(spell->SecondaryType);
	info.SpellLevel = int(spell->SpellLevel);
	info.Completion = spell->CompletionSound;
	info.SpellTargetType = int(spell->GetExtHeader(0)->Target);
	info.SpellLocation = int(spell->GetExtHeader(0)->Location);
	info.HeaderFlags = int(spell->Flags);
	info.NonHostile = !(spell->Flags & SF_HOSTILE) && !spell->ContainsDamageOpcode();
	info.SpellResRef = spell->Name;
	core->gamedata->FreeSpell(spell, resref, false);
	return info;
}

// GemRB_HasFeat
int HasFeat(int globalID, int featindex)
{
	const Actor* actor = GetActor(globalID);
	return actor->GetFeat(static_cast<Feat>(featindex));
}

// GemRB_ApplySpell
void ApplySpell(int globalID, const ResRef& spell, int casterID)
{
	Actor* actor = GetActor(globalID);
	ie::Game* game = core->GetGame();

	Actor* caster = nullptr;
	const Map* map = game->GetCurrentArea();
	if (casterID < 1000) {
		caster = game->FindPC(casterID);
	} else if (map) {
		caster = map->GetActorByGlobalID(casterID);
	}
	if (!caster) caster = game->GetActorByGlobalID(casterID);
	if (!caster) caster = actor;

	core->ApplySpell(spell, actor, caster, 0);
}

// GemRB_Roll
int Roll(int Dice, int Size, int Add)
{
	return core->Roll(Dice, Size, Add);
}

// GemRB_IncreaseReputation
int IncreaseReputation(int Donation)
{
	ie::Game* game = core->GetGame();
	if (!game) throw std::runtime_error("No game loaded!");

	int Limit = core->gamedata->GetReputationMod(8);
	if (Limit > Donation) {
		return 0;
	}
	int Increase = core->gamedata->GetReputationMod(4);
	if (Increase) {
		game->SetReputation(game->Reputation + Increase);
	}
	return Increase;
}

// GemRB_GetAbilityBonus
int GetAbilityBonus(int stat, int column, int value, int ex)
{
	ie::Game* game = core->GetGame();
	if (!game) throw std::runtime_error("No game loaded!");

	const Actor* actor = game->FindPC(game->GetSelectedPCSingle());
	if (!actor) {
		throw std::runtime_error("Actor not found!");
	}

	switch (stat) {
		case IE_STR:
			return core->GetStrengthBonus(column, value, ex);
		case IE_INT:
			return core->GetIntelligenceBonus(column, value);
		case IE_DEX:
			return core->GetDexterityBonus(column, value);
		case IE_CON:
			return core->GetConstitutionBonus(column, value);
		case IE_CHR:
			return core->GetCharismaBonus(column, value);
		case IE_LORE:
			return core->GetLoreBonus(column, value);
		case IE_REPUTATION: //both chr and reputation affect the reaction, but chr is already taken
			return GetReaction(actor, nullptr); // this is used only for display, so the null is fine
		case IE_WIS:
			return core->GetWisdomBonus(column, value);
		default:
			throw std::runtime_error("Invalid ability!");
	}
}

// GemRB_GameGetReputation
int GameGetReputation()
{
	ie::Game* game = core->GetGame();
	if (!game) throw std::runtime_error("No game loaded!");
	return (int) game->Reputation;
}

// GemRB_GameSetPartyGold
void GameSetPartyGold(int Gold, bool flag)
{
	ie::Game* game = core->GetGame();
	if (!game) throw std::runtime_error("No game loaded!");

	if (flag) {
		game->AddGold(Gold);
	} else {
		game->PartyGold = Gold;
	}
}

// GemRB SetCreatureStat
//bit used in SetCreatureStat to access some fields
#define EXTRASETTINGS 0x1000

static int SetCreatureStat(Actor* actor, unsigned int StatID, Actor::stat_t StatValue, bool pcf)
{
	// special AC handling
	if (StatID == IE_ARMORCLASS) {
		actor->AC.SetNatural(StatValue);
		return 1;
	} else if (StatID == IE_TOHIT) {
		actor->ToHit.SetBase(StatValue);
		return 1;
	}
	//this is a hack, if more PCStats fields are needed, improve it
	if (StatID & EXTRASETTINGS) {
		const auto& ps = actor->PCStats;
		if (!ps) {
			return 0;
		}
		StatID &= 15;
		ps->ExtraSettings[StatID] = StatValue;
		actor->ApplyExtraSettings();
		return 1;
	}

	// handle pst's weird visual range
	if (StatID == IE_LEVELFIGHTER && core->HasFeature(GFFlags::PST_STATE_FLAGS) && actor->GetStat(IE_SPECIFIC) == 2) {
		Scriptable::VOODOO_VISUAL_RANGE = (14 + StatValue) * 2;
	}

	if (pcf) {
		actor->SetBase(StatID, StatValue);
	} else {
		actor->SetBaseNoPCF(StatID, StatValue);
	}
	actor->CreateDerivedStats();
	return 1;
}

// GemRB_SetPlayerStat
void SetPlayerStat(int globalID, unsigned int StatID, long StatValue, bool pcf)
{
	Actor* actor = GetActor(globalID);
	//Setting the creature's base stat
	SetCreatureStat(actor, StatID, static_cast<Actor::stat_t>(StatValue), pcf);
}

}
