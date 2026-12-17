// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// The GemRB.* calls about actors, the party, the game and the game control
// (plugins/GUIScript/GUIScript.cpp), for the C++ GUI scripts. Each keeps the body of the
// binding it replaces; a Python RuntimeError is a thrown std::runtime_error, which the
// script engine reports, as GemRB prints the Python exception.
#include "GUIScripts.h"

#include "Audio.h"
#include "AudioSettings.h"
#include "DisplayMessage.h"
#include "Game.h"
#include "GameControl.h"
#include "GameData.h"
#include "script/GameScript.h"
#include "Interface.h"
#include "Inventory.h"
#include "Item.h"
#include "Log.h"
#include "Map.h"
#include "SClassID.h"
#include "Spell.h"
#include "Spellbook.h"
#include "Variables.h"
#include "ie_stats.h"

#include <algorithm>
#include <stdexcept>

namespace ie::gs::GemRB {

static ie::Game* GetGame()
{
	ie::Game* game = core->GetGame();
	if (!game) throw std::runtime_error("No game loaded!");
	return game;
}

static GameControl* GetGameControl()
{
	GameControl* gc = core->GetGameControl();
	if (!gc) throw std::runtime_error("Can't find GameControl!");
	return gc;
}

// GET_ACTOR_GLOBAL
Actor* GetActor(int globalID)
{
	ie::Game* game = GetGame();
	Actor* actor = globalID > 1000 ? game->GetActorByGlobalID(globalID) : game->FindPC(globalID);
	if (!actor) throw std::runtime_error("Actor not found!");
	return actor;
}

// GemRB_SetToken
void SetToken(const char* name, const String& value)
{
	core->GetTokenDictionary()[ieVariable(name)] = value;
}

// GemRB_GetString
String GetString(ieStrRef strref, int flags)
{
	return core->GetString(strref, STRING_FLAGS(flags));
}

// GemRB_GetSprite with a name: a BAM frame (palette-shifted when pal is given), else an image
Holder<Sprite2D> GetSprite(const ResRef& name, int palidx, int cycle, int frame)
{
	Holder<Sprite2D> spr;
	auto af = core->gamedata->GetFactoryResourceAs<const AnimationFactory>(name, IE_BAM_CLASS_ID, true);
	if (af) {
		spr = af->GetFrame(AnimationFactory::index_t(frame), static_cast<unsigned char>(cycle));
	}
	if (!spr) {
		spr = core->gamedata->GetAnySprite(name, -1, 0);
	}
	if (!spr) return nullptr;
	if (palidx >= 0) {
		spr = spr->copy();
		auto pal = spr->GetPalette();
		if (!pal) throw std::runtime_error("GetSprite: no palette");
		Holder<Palette> newpal = MakeHolder<Palette>(*pal);
		const auto& pal16 = core->GetPalette16(static_cast<uint8_t>(palidx));
		newpal->CopyColors(4, &pal16[0], &pal16[12]);
		spr->SetPalette(newpal);
	}
	return spr;
}

// GemRB_GetGameTime
ieDword GetGameTime()
{
	return GetGame()->GameTime / core->Time.defaultTicksPerSec;
}

// GemRB_GamePause
bool GamePause(int pause, int quiet)
{
	GameControl* gc = GetGameControl();
	int ret;
	//this will trigger when pause is not 0 or 1
	switch (PauseState(pause)) {
		case PauseState::Toggle:
			ret = int(core->TogglePause());
			break;
		case PauseState::Off:
		case PauseState::On:
			core->SetPause(PauseState(pause), quiet);
			// fall through
		default:
			ret = gc->GetDialogueFlags() & DF_FREEZE_SCRIPTS;
	}
	return ret;
}

// GemRB_DisplayString
void DisplayString(ieStrRef strref, const Color& color, int globalID)
{
	if (globalID) {
		Actor* actor = GetActor(globalID);
		displaymsg->DisplayStringName(strref, color, actor, STRING_FLAGS::SOUND);
	} else {
		displaymsg->DisplayString(strref, color, STRING_FLAGS::SOUND);
	}
}

// GemRB_PlaySound with a resource name
void PlaySound(const char* sound, const char* channelName)
{
	SFXChannel channel = SFXChannel::GUI;
	if (channelName) {
		channel = AudioSettings::GetChannelByName(StringView { channelName });
	}
	auto config = core->GetAudioSettings().ConfigPresetScreenAction(channel);
	core->GetAudioPlayback().Play(std::string_view(sound), config);
}

// GemRB_ExecuteString
void ExecuteString(const char* action, int slot)
{
	ie::Game* game = GetGame();
	GameControl* gc = GetGameControl();
	Map* map = game->GetCurrentArea();
	if (!map) throw std::runtime_error("No current area!");
	Scriptable* scriptable = nullptr;
	if (slot != 0) {
		scriptable = slot > 1000 ? game->GetActorByGlobalID(slot) : game->FindPC(slot);
		if (!scriptable) throw std::runtime_error("Actor not found!");
	} else {
		scriptable = gc->GetHoverObject();
		if (!scriptable) scriptable = map;
	}
	GameScript::ExecuteString(scriptable, action);
}

// GemRB_GetPartySize
int GetPartySize()
{
	return GetGame()->GetPartySize(false);
}

// GUIScript.cpp: stats above this are PCStats ExtraSettings
#define EXTRASETTINGS 0x1000

static bool StatIsASkill(unsigned int StatID)
{
	// traps, lore, stealth, lockpicking, pickpocket
	if (StatID >= IE_LORE && StatID <= IE_PICKPOCKET) return true;

	// alchemy, animals, bluff, concentration, diplomacy, intimidate, search, spellcraft, magicdevice
	// NOTE: change if you want to use IE_PROFICIENCYCLUB or IE_EXTRAPROFICIENCY2 etc., as they use the same values
	if (StatID >= IE_ALCHEMY && StatID <= IE_MAGICDEVICE) return true;

	// Hide, Wilderness_Lore
	if (StatID == IE_HIDEINSHADOWS || StatID == IE_TRACKING) return true;

	return false;
}

// GetCreatureStat
static int64_t GetCreatureStat(const Actor* actor, unsigned int StatID, int Mod)
{
	//this is a hack, if more PCStats fields are needed, improve it
	if (StatID & EXTRASETTINGS) {
		const auto& ps = actor->PCStats;
		if (!ps) throw std::runtime_error("Creature does not have the PCStats struct!");
		StatID &= 15;
		return ps->ExtraSettings[StatID];
	}
	if (Mod) {
		if (core->HasFeature(GFFlags::RULES_3ED) && StatIsASkill(StatID)) {
			return actor->GetSkill(StatID);
		}
		return actor->GetStat(StatID);
	}
	return actor->GetBase(StatID);
}

// GemRB_GetPlayerStat (the "?" for hidden hit points is HasVisibleHP)
int GetPlayerStat(int globalID, unsigned int stat, bool base)
{
	const Actor* actor = GetActor(globalID);
	int64_t value = GetCreatureStat(actor, stat, !base);
	if (value > 0x8000'0000) { // just above INT32_MAX, e.g. wild mages
		return static_cast<int32_t>(value);
	}
	return static_cast<int>(value);
}

bool HasVisibleHP(int globalID)
{
	return GetActor(globalID)->HasVisibleHP();
}

// GemRB_GetPlayerLevel
int GetPlayerLevel(int globalID, int classis)
{
	return int(GetActor(globalID)->GetClassLevel(classis));
}

// GemRB_GetPlayerName
String GetPlayerName(int globalID, int which)
{
	const Actor* actor = GetActor(globalID);
	switch (which) {
		case 0:
			return actor->GetShortName();
		case 1:
			return actor->GetLongName();
		case 2:
			return StringFromUtf8(actor->GetScriptName().c_str());
		default:
			return actor->GetDefaultName();
	}
}

// GemRB_GetPlayerStates
std::string GetPlayerStates(int globalID)
{
	const Actor* actor = GetActor(globalID);
	if (!actor->PCStats) throw std::runtime_error("Creature does not have the PCStats struct!");
	return actor->PCStats->GetStateString();
}

// GemRB_GetPlayerPortrait(pc, which)["Sprite"]
Holder<Sprite2D> GetPlayerPortrait(int partyID, int which)
{
	const Actor* actor = GetGame()->FindPC(partyID);
	return actor ? actor->CopyPortrait(which) : nullptr;
}

// GemRB_GetPlayerActionRow
ActionButtonRow GetPlayerActionRow(int globalID)
{
	ActionButtonRow row;
	GetActor(globalID)->GetActionButtonRow(row);
	return row;
}

// GemRB_GetPCStats: the quick slot part the action bar reads
std::optional<PCStatsInfo> GetPCStats(int partyID)
{
	const Actor* actor = GetGame()->FindPC(partyID);
	if (!actor || !actor->PCStats) return std::nullopt;
	const auto& ps = actor->PCStats;
	PCStatsInfo info;
	for (int i = 0; i < MAX_QSLOTS; i++) {
		info.QuickSpells[i] = ps->QuickSpells[i];
		info.QuickSpellsBookType[i] = ps->QuickSpellBookType[i];
	}
	for (int i = 0; i < MAX_QUICKITEMSLOT; i++) {
		info.QuickItemSlots[i] = ps->QuickItemSlots[i];
		info.QuickItemHeaders[i] = ps->QuickItemHeaders[i];
	}
	for (int i = 0; i < MAX_QUICKWEAPONSLOT; i++) {
		info.QuickWeaponSlots[i] = ps->QuickWeaponSlots[i];
		info.QuickWeaponHeaders[i] = ps->QuickWeaponHeaders[i];
	}
	info.BestKilledName = ps->BestKilledName;
	info.BestKilledXP = ps->BestKilledXP;
	info.AwayTime = ps->AwayTime;
	info.JoinDate = ps->JoinDate;
	info.KillsChapterXP = ps->KillsChapterXP;
	info.KillsChapterCount = ps->KillsChapterCount;
	info.KillsTotalXP = ps->KillsTotalXP;
	info.KillsTotalCount = ps->KillsTotalCount;

	static auto GetFav = [](const auto& favs) {
		auto fav = std::max_element(favs.begin(), favs.end(), [](const auto& lhs, const auto& rhs) {
			return lhs.second < rhs.second;
		});
		return fav->first;
	};

	ResRef favorite = GetFav(ps->FavouriteSpells);
	const Spell* favspell = core->gamedata->GetSpell(favorite);
	if (favspell) {
		info.FavouriteSpell = favspell->SpellName;
		core->gamedata->FreeSpell(favspell, favorite, false);
	}

	favorite = GetFav(ps->FavouriteWeapons);
	const Item* favweap = core->gamedata->GetItem(favorite);
	if (favweap) {
		info.FavouriteWeapon = favweap->GetItemName(true);
		core->gamedata->FreeItem(favweap, favorite, false);
	}
	return info;
}

// GemRB_GetCombatDetails
std::optional<CombatDetails> GetCombatDetails(int globalID, int leftorright)
{
	Actor* actor = GetActor(globalID);

	leftorright = leftorright & 1;
	const WeaponInfo& wi = actor->weaponInfo[leftorright && actor->IsDualWielding()];
	const ITMExtHeader* hittingheader = wi.extHeader; // same header, except for ranged weapons it is the ammo header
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
	CombatDetails d;
	d.Slot = wi.slot;
	d.Flags = int(wi.wflags);
	d.Enchantment = wi.enchantment;
	d.Range = int(wi.range);
	d.Proficiency = int(wi.prof);
	d.DamageBonus = DamageBonus;
	d.Speed = speed;
	d.CriticalBonus = CriticalBonus;
	d.Style = style;
	d.APR = int(actor->GetNumberOfAttacks());
	d.CriticalMultiplier = wi.critmulti;
	d.CriticalRange = wi.critrange;
	d.ProfDmgBon = wi.profdmgbon;
	d.LauncherDmgBon = wi.launcherDmgBonus;
	d.WeaponStrBonus = actor->WeaponDamageBonus(wi);
	d.HitHeaderNumDice = hittingheader->DiceThrown;
	d.HitHeaderDiceSides = hittingheader->DiceSides;
	d.HitHeaderDiceBonus = hittingheader->DamageBonus;

	d.AC.Total = actor->AC.GetTotal();
	d.AC.Natural = actor->AC.GetNatural();
	d.AC.Armor = actor->AC.GetArmorBonus();
	d.AC.Shield = actor->AC.GetShieldBonus();
	d.AC.Deflection = actor->AC.GetDeflectionBonus();
	d.AC.Generic = actor->AC.GetGenericBonus();
	d.AC.Dexterity = actor->AC.GetDexterityBonus();
	d.AC.Wisdom = actor->AC.GetWisdomBonus();

	d.ToHitStats.Total = actor->ToHit.GetTotal();
	d.ToHitStats.Base = actor->ToHit.GetBase();
	d.ToHitStats.Armor = actor->ToHit.GetArmorBonus();
	d.ToHitStats.Shield = actor->ToHit.GetShieldBonus();
	d.ToHitStats.Proficiency = actor->ToHit.GetProficiencyBonus();
	d.ToHitStats.Generic = actor->ToHit.GetGenericBonus() + actor->ToHit.GetFxBonus();
	d.ToHitStats.Ability = actor->ToHit.GetAbilityBonus();
	d.ToHitStats.Weapon = actor->ToHit.GetWeaponBonus();

	if (!wi.item) {
		Log(LogLevel::Warning, "Actor", "{} has a missing or invalid weapon item equipped!", MBStringFromString(actor->GetName()));
	}
	// the DamageOpcodes tuple (Item::GetDamageOpcodesDetails) is read only by the iwd2 and
	// pst record sheets; it comes with them
	return d;
}

// GemRB_IsDualWielding
bool IsDualWielding(int globalID)
{
	return GetActor(globalID)->IsDualWielding() != 0;
}

// GemRB_GetPlayerScript: class script is the custom slot for player scripts
std::optional<ResRef> GetPlayerScript(int globalID, int index)
{
	if (index < 0) index = SCR_CLASS;
	ResRef scr = GetActor(globalID)->GetScript(index);
	if (scr.IsEmpty()) {
		return std::nullopt;
	}
	return scr;
}

// GemRB_GetMemorizableSpellsCount: this isn't in the actor's spellbook, handles Wisdom
int GetMemorizableSpellsCount(int globalID, int spellType, int level, bool bonus)
{
	return GetActor(globalID)->spellbook.GetMemorizableSpellsCount((ieSpellType) spellType, level, bonus);
}

// GemRB_GetPlayerString
ieStrRef GetPlayerString(int globalID, unsigned int index)
{
	const Actor* actor = GetActor(globalID);
	if (index >= unsigned(Verbal::count)) {
		throw std::runtime_error("String reference is too high!");
	}
	return actor->StrRefs[Verbal(index)];
}

// GemRB_GetInventoryInfo
InventoryInfo GetInventoryInfo(int globalID)
{
	Actor* actor = GetActor(globalID);
	InventoryInfo info;
	int magicSlot = Inventory::GetMagicSlot();
	if (!actor->inventory.IsSlotEmpty(magicSlot)) {
		info.MagicSlot = magicSlot;
	}
	info.FistSlot = Inventory::GetFistSlot();
	info.WeaponSlot = Inventory::GetWeaponSlot();
	info.UsedSlot = actor->inventory.GetEquippedSlot();
	std::vector<ItemExtHeader> itemData;
	info.HasEquippedAbilities = actor->inventory.GetEquipmentInfo(itemData, 0, 0);
	return info;
}

// GemRB_GetSlotItem (globalID 0 is the dragged item)
std::optional<SlotItem> GetSlotItem(int globalID, int idx, bool translated)
{
	const CREItem* si = nullptr;
	int header = -1;
	int launcherSlot = 0;
	if (globalID == 0) {
		si = core->GetDraggedItem() ? core->GetDraggedItem()->item : nullptr;
	} else {
		Actor* actor = GetActor(globalID);
		auto slot = translated ? idx : int(core->QuerySlot(idx));
		if (actor->PCStats) header = actor->PCStats->GetHeaderForSlot(slot);
		si = actor->inventory.GetSlotItem(slot);
		launcherSlot = actor->inventory.FindSlotRangedWeapon(slot);
		if (launcherSlot == Inventory::GetFistSlot()) {
			launcherSlot = 0;
		}
	}
	if (!si) return std::nullopt;
	SlotItem item;
	item.ItemResRef = si->ItemResRef;
	item.Usages = { si->Usages[0], si->Usages[1], si->Usages[2] };
	item.Flags = si->Flags;
	item.Header = header;
	item.Slot = idx;
	item.LauncherSlot = launcherSlot;
	return item;
}

// GemRB_GetEquippedQuickSlot
int GetEquippedQuickSlot(int globalID, bool noTrans)
{
	const Actor* actor = GetActor(globalID);
	int ret = actor->inventory.GetEquippedSlot();
	if (!actor->PCStats) {
		return int(core->FindSlot(ret));
	}
	for (int i = 0; i < 4; i++) {
		if (ret == actor->PCStats->QuickWeaponSlots[i]) {
			if (noTrans) return i;
			ret = i + Inventory::GetWeaponSlot();
			break;
		}
	}
	return int(core->FindSlot(ret));
}

// GemRB_SetEquippedQuickSlot
void SetEquippedQuickSlot(int globalID, int slot, int ability)
{
	Actor* actor = GetActor(globalID);
	int dummy;
	const CREItem* item = actor->inventory.GetUsedWeapon(false, dummy);
	if (item && (item->Flags & IE_INV_ITEM_CURSED)) {
		displaymsg->DisplayConstantString(HCStrings::Cursed, GUIColors::WHITE);
		return;
	}

	// for iwd2 we also need to take care of the paired slot
	// otherwise we'll happily draw a bow and a shield in the same hand
	bool reequip = false;
	if (core->HasFeature(GFFlags::HAS_WEAPON_SETS) && actor->PCStats) {
		// unequip the old one, reequip the new one, if any
		reequip = true;
		int shieldSlot = actor->inventory.GetShieldSlot();
		if (!actor->inventory.IsSlotEmpty(shieldSlot)) {
			if (actor->inventory.UnEquipItem(shieldSlot, false)) {
				actor->SetUsedShield({}, IE_ANI_WEAPON_INVALID);
			}
		}
	}

	HCStrings ret = actor->SetEquippedQuickSlot(slot, ability);
	if (ret == HCStrings::count) {
		// set up the (new) offhand slot again
		if (reequip) {
			int shieldSlot = actor->inventory.GetShieldSlot();
			if (shieldSlot != -1) actor->inventory.EquipItem(shieldSlot);
		}
	} else {
		// error occurred
		displaymsg->DisplayConstantString(ret, GUIColors::WHITE);
	}
}

// GemRB_GetModalState
int GetModalState(int globalID)
{
	return int(UnderType(GetActor(globalID)->Modal.State));
}

// GemRB_SetModalState
void SetModalState(int globalID, int state, const ResRef& spell)
{
	Actor* actor = GetActor(globalID);
	actor->SetModal(Modal(state), false);
	actor->SetModalSpell(Modal(state), spell);
	if (actor->ModalSpellSkillCheck()) {
		actor->ApplyModal(actor->Modal.Spell); // force immediate effect
	}
}

// len(GemRB_GetSpelldata)
size_t GetSpelldataCount(int globalID, int type)
{
	return size_t(GetActor(globalID)->spellbook.GetSpellInfoSize(type));
}

// GemRB_SpellCast
void SpellCast(int globalID, int type, unsigned int spell, const char* resRef)
{
	Actor* actor = GetActor(globalID);

	//don't cast anything, just reinit the spell list
	if (type == -1) {
		actor->spellbook.ClearSpellInfo();
		return;
	}

	SpellExtHeader spelldata {};
	std::vector<ResRef> data;
	if (type == -3) {
		data.push_back(ResRef(resRef));
		actor->spellbook.SetCustomSpellInfo(data, ResRef(), 0);
		actor->spellbook.GetSpellInfo(spelldata, 255, 0);
	} else if (type == -2) {
		//resolve quick spell slot
		if (!actor->PCStats) {
			//no quick slots for this actor, is this an error?
			return;
		}
		actor->spellbook.FindSpellInfo(spelldata, actor->PCStats->QuickSpells[spell], actor->PCStats->QuickSpellBookType[spell]);
		if (spelldata.Target == TARGET_INVALID) {
			// empty quickspell slot, don't complain
			return;
		}
	} else {
		ieDword ActionLevel = core->GetDictionary().Get("ActionLevel", 0);
		if (ActionLevel == 5) { // UAW_ALLMAGE
			// get the right spell, since the lookup below only checks the memorized list
			actor->spellbook.SetCustomSpellInfo(data, ResRef(), type);
		}
		actor->spellbook.GetSpellInfo(spelldata, type, spell);
	}

	Log(LogLevel::Message, "GUIScript", "Cast spell: {}", spelldata.spellName);
	Log(LogLevel::Message, "GUIScript", "Slot: {}", spelldata.slot);
	Log(LogLevel::Message, "GUIScript", "Type: {} ({} vs {})", spelldata.type, 1 << spelldata.type, type);
	Log(LogLevel::Message, "GUIScript", "Spellname: {}", MBStringFromString(core->GetString(spelldata.strref)));
	Log(LogLevel::Message, "GUIScript", "Target: {}", spelldata.Target);
	Log(LogLevel::Message, "GUIScript", "Range: {}", spelldata.Range);
	if (type > 0 && !((1 << spelldata.type) & type)) {
		throw std::runtime_error("Wrong type of spell!");
	}

	GameControl* gc = GetGameControl();
	switch (spelldata.Target) {
		case TARGET_SELF:
			gc->SetupCasting(spelldata.spellName, spelldata.type, spelldata.level, spelldata.slot, GA_NO_DEAD, spelldata.TargetNumber);
			gc->TryToCast(actor, actor);
			break;
		case TARGET_NONE:
			//reset the cursor
			gc->ResetTargetMode();
			//this is always instant casting without spending the spell
			core->ApplySpell(spelldata.spellName, actor, actor, 0);
			break;
		case TARGET_AREA:
			gc->SetupCasting(spelldata.spellName, spelldata.type, spelldata.level, spelldata.slot, GA_POINT | GA_NO_DEAD, spelldata.TargetNumber);
			break;
		case TARGET_CREA:
			gc->SetupCasting(spelldata.spellName, spelldata.type, spelldata.level, spelldata.slot, GA_NO_DEAD, spelldata.TargetNumber);
			break;
		case TARGET_DEAD:
			gc->SetupCasting(spelldata.spellName, spelldata.type, spelldata.level, spelldata.slot, 0, spelldata.TargetNumber);
			break;
		case TARGET_INV:
			//bring up inventory in the end???
			//break;
		default:
			Log(LogLevel::Error, "GUIScript", "Unhandled target type: {}", spelldata.Target);
			break;
	}
}

// GemRB_UseItem
void UseItem(int globalID, int slot, int header, int forcetarget)
{
	GameControl* gc = GetGameControl();
	Actor* actor = GetActor(globalID);

	std::vector<ItemExtHeader> itemData(1);
	ItemExtHeader itemdata;
	int flags = 0;
	switch (slot) {
		case -1:
			//some equipment
			actor->inventory.GetEquipmentInfo(itemData, header, 1);
			itemdata = itemData[0];
			break;
		case -2:
			//quickslot
			actor->GetItemSlotInfo(&itemdata, header, -1);
			if (!itemdata.Charges) {
				Log(LogLevel::Message, "GUIScript", "QuickItem has no charges.");
				return;
			}
			break;
		default:
			//any normal slot
			actor->GetItemSlotInfo(&itemdata, int(core->QuerySlot(slot)), header);
			flags = UI_SILENT;
			break;
	}

	if (forcetarget == -1) {
		forcetarget = itemdata.Target;
	}

	//is there any better check for a non existent item?
	if (itemdata.itemName.IsEmpty()) {
		Log(LogLevel::Warning, "GUIScript", "Empty slot used?");
		return;
	}

	/// remove this after projectile is done
	Log(LogLevel::Message, "GUIScript", "Use item: {}", itemdata.itemName);
	Log(LogLevel::Message, "GUIScript", "Extended header: {}", itemdata.headerindex);
	Log(LogLevel::Message, "GUIScript", "Attacktype: {}", itemdata.AttackType);
	Log(LogLevel::Message, "GUIScript", "Range: {}", itemdata.Range);
	Log(LogLevel::Message, "GUIScript", "Target: {}", forcetarget);
	Log(LogLevel::Message, "GUIScript", "Projectile: {}", itemdata.ProjectileAnimation);
	int count = 1;
	switch (forcetarget) {
		case TARGET_SELF:
			if (core->HasFeature(GFFlags::TEAM_MOVEMENT)) count += 1000; // pst inventory workaround to avoid another parameter
			gc->SetupItemUse(itemdata.slot, itemdata.headerindex, GA_NO_DEAD, count);
			gc->TryToCast(actor, actor);
			break;
		case TARGET_NONE:
			gc->ResetTargetMode();
			actor->UseItem(itemdata.slot, static_cast<int>(itemdata.headerindex), nullptr, flags);
			break;
		case TARGET_AREA:
			gc->SetupItemUse(itemdata.slot, itemdata.headerindex, GA_POINT | GA_NO_DEAD, itemdata.TargetNumber);
			break;
		case TARGET_CREA:
			gc->SetupItemUse(itemdata.slot, itemdata.headerindex, GA_NO_DEAD, itemdata.TargetNumber);
			break;
		case TARGET_DEAD:
			gc->SetupItemUse(itemdata.slot, itemdata.headerindex, 0, itemdata.TargetNumber);
			break;
		default:
			Log(LogLevel::Error, "GUIScript", "Unhandled target type!");
			break;
	}
}

// GemRB_ClearActions
void ClearActions(int globalID)
{
	Actor* actor = GetActor(globalID);
	if (actor->GetInternalFlag() & IF_NOINT) {
		Log(LogLevel::Message, "GuiScript", "Cannot break action!");
		return;
	}
	// The movement state, not path emptiness: an actor awaiting a path holds none yet and would
	// otherwise look idle here. See Scriptable::InMove.
	if (!actor->HasMovementInProgress() && !actor->Modal.State && !actor->objects.LastTarget && actor->objects.LastTargetPos.IsInvalid() && !actor->objects.LastSpellTarget) {
		Log(LogLevel::Message, "GuiScript", "No breakable action!");
		return;
	}
	actor->Stop(); //stop pending action involved walking
	actor->SetModal(Modal::None); // stop modal actions
}

// GemRB_GetSelectedSize
int GetSelectedSize()
{
	return int(GetGame()->selected.size());
}

// GemRB_GetSelectedActors
std::vector<ieDword> GetSelectedActors()
{
	std::vector<ieDword> ids;
	for (const Actor* actor : GetGame()->selected) {
		ids.push_back(actor->GetGlobalID());
	}
	return ids;
}

// GemRB_GameGetFirstSelectedActor
int GameGetFirstSelectedActor()
{
	const Actor* actor = core->GetFirstSelectedActor();
	if (!actor) return 0;
	return actor->InParty ? int(actor->InParty) : int(actor->GetGlobalID());
}

// GemRB_GameGetFirstSelectedPC
int GameGetFirstSelectedPC()
{
	const Actor* actor = core->GetFirstSelectedPC(false);
	return actor ? int(actor->InParty) : 0;
}

// GemRB_GameGetSelectedPCSingle
int GameGetSelectedPCSingle()
{
	return GetGame()->GetSelectedPCSingle();
}

// GemRB_GameIsPCSelected
bool GameIsPCSelected(int partyID)
{
	const Actor* actor = GetGame()->FindPC(partyID);
	return actor && actor->IsSelected();
}

// GemRB_GameSelectPC
void GameSelectPC(int partyID, bool select, unsigned int flags)
{
	ie::Game* game = GetGame();
	Actor* actor = nullptr;
	if (partyID > 0) {
		actor = game->FindPC(partyID);
		if (!actor) return;
	}
	game->SelectActor(actor, select, flags);
}

// GemRB_GameSelectPCSingle
bool GameSelectPCSingle(int index)
{
	return GetGame()->SelectPCSingle(index);
}

// GemRB_ActOnPC
void ActOnPC(int partyID)
{
	Actor* actor = GetGame()->FindPC(partyID);
	if (!actor) return;
	if (GameControl* gc = core->GetGameControl()) {
		gc->PerformActionOn(actor);
	}
}

// GemRB_GameControlLocateActor
void GameControlLocateActor(int globalID)
{
	GameControl* gc = GetGameControl();
	if (globalID == -1) {
		gc->SetLastActor(nullptr);
		return;
	}
	gc->SetLastActor(GetActor(globalID));
}

// GemRB_GameControlSetTargetMode
void GameControlSetTargetMode(int mode, int types)
{
	GameControl* gc = GetGameControl();
	//target mode is only the low bits (which is a number)
	gc->SetTargetMode(TargetMode(mode & GA_ACTION));
	//target type is all the bits
	gc->targetTypes = (mode & GA_ACTION) | types;
}

// GemRB_GameControlGetTargetMode
int GameControlGetTargetMode()
{
	return int(GetGameControl()->GetTargetMode());
}

// GemRB_GameControlSetScreenFlags
bool GameControlSetScreenFlags(unsigned int flags, BitOp op)
{
	return GetGameControl()->SetScreenFlags(ScreenFlags(flags), op);
}

// GemRB_GameGetFormation
int GameGetFormation(int which)
{
	ie::Game* game = GetGame();
	if (which < 0) {
		return game->WhichFormation; // an index, not actual formation
	}
	if (which > 4) throw std::runtime_error("GameGetFormation: no such formation slot");
	return game->Formations[which];
}

// GemRB_GameSetFormation
void GameSetFormation(int formation, int which)
{
	ie::Game* game = GetGame();
	if (which < 0) {
		game->WhichFormation = ieWord(formation); // an index, not actual formation
		return;
	}
	if (which > 4) throw std::runtime_error("GameSetFormation: no such formation slot");
	game->Formations[which] = ieWord(formation);
}

// GemRB_RunRestScripts
bool RunRestScripts()
{
	bool dreamed = false;
	ie::Game* game = GetGame();
	if (game->TimedEventKept()) {
		return true;
	}

	// check if anyone wants to banter first (bg2)
	static int dreamer = -2;
	if (dreamer == -2) {
		AutoTable pdtable = core->gamedata->LoadTable("pdialog");
		if (!pdtable) throw std::runtime_error("pdialog.2da is missing");
		dreamer = int(pdtable->GetColumnIndex("DREAM_SCRIPT_FILE"));
	}
	if (dreamer < 0) {
		return dreamed;
	}

	AutoTable pdtable = core->gamedata->LoadTable("pdialog");
	if (!pdtable) throw std::runtime_error("pdialog.2da is missing");
	int ii = game->GetPartySize(true); // party size, only alive
	bool bg2expansion = game->Expansion == GAME_TOB;
	while (ii--) {
		Actor* tar = game->GetPC(ii, true);
		const ieVariable& scriptname = tar->GetScriptName();
		if (pdtable->GetRowIndex(scriptname) != Table2DA::npos) {
			ResRef resRef;
			if (bg2expansion) {
				resRef = pdtable->QueryField(scriptname, "25DREAM_SCRIPT_FILE");
			} else {
				resRef = pdtable->QueryField(scriptname, "DREAM_SCRIPT_FILE");
			}
			auto restscript = MakeHolder<GameScript>(resRef, tar, 0, false);
			if (restscript->Update()) {
				// there could be several steps involved, so we can't reliably check tar->Timers.lastRested
				dreamed = true;
			}
		}
	}
	return dreamed;
}

// GemRB_RestParty
RestInfo RestParty(int flags, int dream, int hp)
{
	ie::Game* game = GetGame();
	// check if resting is possible and if not, return the reason, otherwise rest
	RestInfo info;
	ieStrRef err = ieStrRef::INVALID;
	bool cannotRest = !game->CanPartyRest(RestChecks(flags), &err);
	// fall back to the generic: you may not rest at this time
	if (err == ieStrRef::INVALID) {
		if (core->HasFeature(GFFlags::AREA_OVERRIDE)) {
			err = DisplayMessage::GetStringReference(HCStrings::MayNotRest);
		} else {
			err = ieStrRef::NO_REST;
		}
	}
	info.Error = cannotRest;
	if (cannotRest) {
		info.ErrorMsg = err;
	} else {
		// all is well, so do the actual resting
		RestChecks remainingFlags = static_cast<RestChecks>(flags & (RestChecks::Area | RestChecks::NoRepeats));
		info.Cutscene = game->RestParty(remainingFlags, dream, hp);
	}
	return info;
}

// GemRB_SetTimedEvent
void SetTimedEvent(std::function<void()> handler, int rounds, bool keep)
{
	if (ie::Game* game = core->GetGame()) {
		game->SetTimedEvent(EventHandler(std::move(handler)), rounds, keep);
	}
}

}
