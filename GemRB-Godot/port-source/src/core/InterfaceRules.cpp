// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Interface.cpp, the definitions listed in tools/interface/Rules.txt
// (tools/port_interface_part.py).

#include "Interface.h"

#include "Actor.h"
#include "DisplayMessage.h"
#include "Game.h"
#include "GameData.h"
#include "Inventory.h"
#include "Item.h"
#include "Log.h"
#include "Tables.h"

#include <stdexcept>

namespace ie {

[[noreturn]]
static void ThrowException(const std::string& msg)
{
	FlushLogs();
	throw CIE(msg);
}

struct AbilityTables {
	using AbilityTable = std::vector<ieWordSigned>;

	const int tableSize = 0;
	AbilityTable strmod;
	AbilityTable strmodex;
	AbilityTable intmod;
	AbilityTable dexmod;
	AbilityTable conmod;
	AbilityTable chrmod;
	AbilityTable lorebon;
	AbilityTable wisbon;

	explicit AbilityTables(int MaximumAbility) noexcept
		: tableSize(MaximumAbility + 1),
		  strmod(tableSize * 4),
		  strmodex(101 * 4),
		  intmod(tableSize * 5),
		  dexmod(tableSize * 3),
		  conmod(tableSize * 5),
		  chrmod(tableSize),
		  lorebon(tableSize),
		  wisbon(tableSize)
	{
		if (!ReadAbilityTable("strmod", strmod, 4, tableSize)) {
			Log(LogLevel::Error, "Interface", "unable to read 'strmod' ability table!");
		}

		//3rd ed doesn't have strmodex, but has a maximum of 40
		if (!ReadAbilityTable("strmodex", strmodex, 4, 101) && MaximumAbility <= 25) {
			Log(LogLevel::Error, "Interface", "unable to read 'strmodex' ability table!");
		}

		if (!ReadAbilityTable("intmod", intmod, 5, tableSize)) {
			Log(LogLevel::Error, "Interface", "unable to read 'intmod' ability table!");
		}

		if (!ReadAbilityTable("hpconbon", conmod, 5, tableSize)) {
			Log(LogLevel::Error, "Interface", "unable to read 'hpconbon' ability table!");
		}

		if (!core->HasFeature(GFFlags::RULES_3ED)) {
			//no lorebon in iwd2???
			if (!ReadAbilityTable("lorebon", lorebon, 1, tableSize)) {
				Log(LogLevel::Error, "Interface", "unable to read 'lorebon' ability table!");
			}

			//no dexmod in iwd2???
			if (!ReadAbilityTable("dexmod", dexmod, 3, tableSize)) {
				Log(LogLevel::Error, "Interface", "unable to read 'dexmod' ability table!");
			}
		}
		//this table is a single row (not a single column)
		if (!ReadAbilityTable("chrmodst", chrmod, tableSize, 1)) {
			Log(LogLevel::Error, "Interface", "unable to read 'chrmodst' ability table!");
		}

		if (core->gamedata->Exists("wisxpbon", IE_2DA_CLASS_ID, true)) {
			if (!ReadAbilityTable("wisxpbon", wisbon, 1, tableSize)) {
				Log(LogLevel::Error, "Interface", "unable to read 'wisxpbon' ability table!");
			}
		}
	}

private:
	bool ReadAbilityTable(const ResRef& tablename, AbilityTable& table, int columns, int rows) const
	{
		auto tab = core->gamedata->LoadTable(tablename);
		if (!tab) {
			return false;
		}
		//this is a hack for rows not starting at 0 in some cases
		int fix = 0;
		const char* tmp = tab->GetRowName(0).c_str();
		if (tmp && (tmp[0] != '0')) {
			fix = atoi(tmp);
			for (int i = 0; i < fix; i++) {
				for (int j = 0; j < columns; j++) {
					table[rows * j + i] = tab->QueryFieldSigned<ieWordSigned>(0, j);
				}
			}
		}
		for (int j = 0; j < columns; j++) {
			for (int i = 0; i < rows - fix; i++) {
				table[rows * j + i + fix] = tab->QueryFieldSigned<ieWordSigned>(i, j);
			}
		}
		return true;
	}
};

static std::unique_ptr<AbilityTables> abilityTables;

static const ieWord IDT_FAILURE = 0;

static const ieWord IDT_CRITRANGE = 1;

static const ieWord IDT_CRITMULTI = 2;

static const ieWord IDT_SKILLPENALTY = 3;

bool Interface::ReadGameTimeTable()
{
	auto table = core->gamedata->LoadTable("gametime");
	if (!table) {
		return false;
	}

	// GemRB Interface::Interface: "the originals used double ticks for haste handling".
	// Without it the global timer's fades never move on, and scripts wait for them.
	Time.ticksPerSec = GetDictionary().Get("Maximum Frame Rate", 30) / 2;
	Time.round_sec = table->QueryFieldUnsigned<unsigned int>("ROUND_SECONDS", "DURATION");
	Time.turn_sec = table->QueryFieldUnsigned<unsigned int>("TURN_SECONDS", "DURATION");
	Time.round_size = Time.round_sec * Time.defaultTicksPerSec;
	Time.rounds_per_turn = Time.turn_sec / Time.round_sec;
	Time.attack_round_size = table->QueryFieldUnsigned<unsigned int>("ATTACK_ROUND", "DURATION");
	Time.hour_sec = 300; // move to table if pst turns out to be different
	Time.hour_size = Time.hour_sec * Time.defaultTicksPerSec;
	Time.day_sec = Time.hour_sec * 24; // move to table if pst turns out to be different
	Time.day_size = Time.day_sec * Time.defaultTicksPerSec;
	Time.fade_reset = table->QueryFieldUnsigned<unsigned int>("FADE_RESET", "DURATION");
	Time.fade_default = table->QueryFieldUnsigned<unsigned int>("FADE_DEFAULT", "DURATION");

	return true;
}

bool Interface::ReadDamageTypeTable()
{
	auto tm = core->gamedata->LoadTable("dmginfo");
	if (!tm)
		return false;

	DamageInfoStruct di;
	for (TableMgr::index_t i = 0; i < tm->GetRowCount(); i++) {
		di.strref = DisplayMessage::GetStringReference(HCStrings(tm->QueryFieldUnsigned<uint16_t>(i, 0)));
		di.resist_stat = TranslateStat(tm->QueryField(i, 1));
		di.value = strtounsigned<unsigned int>(tm->QueryField(i, 2).c_str(), nullptr, 16);
		di.iwd_mod_type = tm->QueryFieldSigned<int>(i, 3);
		di.reduction = tm->QueryFieldSigned<int>(i, 4);
		di.chunking = tm->QueryFieldSigned<int>(i, 5);
		DamageInfoMap.emplace(di.value, di);
	}

	return true;
}

Interface::tokens_t& Interface::GetTokenDictionary()
{
	return tokens;
}

int Interface::GetArmorPenalty(unsigned int itemtype) const
{
	if (itemtype >= ItemTypes) {
		return 0;
	}
	if (slotmatrix[itemtype] & SLOT_ARMOUR) return itemtypedata[itemtype][IDT_SKILLPENALTY];
	return 0;
}

int Interface::CheckItemType(const Item* item, int slotType) const
{
	return slotmatrix[item->ItemType] & slotType;
}

void Interface::SetFeedbackLevel(int level)
{
	FeedbackLevel = level;
}

bool Interface::HasFeedback(int type) const
{
	return FeedbackLevel & type;
}

int Interface::GetStrengthBonus(int column, int value, int ex) const
{
	//to hit, damage, open doors, weight allowance
	if (column < 0 || column > 3)
		return -9999;

	value = Clamp(value, 0, MaximumAbility);

	int bonus = 0;
	// only 18 (human max) has the differentiating extension
	if (value == 18 && !HasFeature(GFFlags::RULES_3ED)) {
		ex = Clamp(ex, 0, 100);
		bonus += abilityTables->strmodex[column * 101 + ex];
	}

	return abilityTables->strmod[column * (MaximumAbility + 1) + value] + bonus;
}

//The maze columns are used only in the maze spell, no need to restrict them further
int Interface::GetIntelligenceBonus(int column, int value) const
{
	//learn spell, max spell level, max spell number on level, maze duration dice, maze duration dice size
	if (column < 0 || column > 4) return -9999;

	return abilityTables->intmod[column * (MaximumAbility + 1) + value];
}

int Interface::GetDexterityBonus(int column, int value) const
{
	//no dexmod in iwd2 and only one type of modifier
	if (HasFeature(GFFlags::RULES_3ED)) {
		return value / 2 - 5;
	}

	//reaction, missile, ac
	if (column < 0 || column > 2)
		return -9999;

	return abilityTables->dexmod[column * (MaximumAbility + 1) + value];
}

int Interface::GetConstitutionBonus(int column, int value) const
{
	//no conmod in iwd2 and also no regenation bonus
	if (HasFeature(GFFlags::RULES_3ED)) {
		if (column == STAT_CON_HP_REGEN) {
			return 0;
		}
		return value / 2 - 5;
	}

	//normal, warrior, minimum, regen hp, regen fatigue
	if (column < 0 || column > 4)
		return -9999;

	return abilityTables->conmod[column * (MaximumAbility + 1) + value];
}

int Interface::GetCharismaBonus(int column, int /*value*/) const
{
	// store price reduction
	if (column < 0 || column > (MaximumAbility - 1))
		return -9999;

	return abilityTables->chrmod[column];
}

int Interface::GetLoreBonus(int column, int value) const
{
	//no lorebon in iwd2 - lore is a skill
	if (HasFeature(GFFlags::RULES_3ED)) return 0;

	if (column != 0) return -9999;

	return abilityTables->lorebon[value];
}

int Interface::GetWisdomBonus(int column, int value) const
{
	if (abilityTables->wisbon.empty()) return 0;

	// xp bonus
	if (column != 0) return -9999;

	return abilityTables->wisbon[value];
}

//returns a numeric value associated with a stat name (symbol) from stats.ids
ieDword Interface::TranslateStat(const std::string& statName)
{
	ieDword tmp;
	if (valid_unsignednumber(statName.c_str(), tmp)) {
		return tmp;
	}

	int symbol = LoadSymbol("stats");
	auto sym = GetSymbol(symbol);
	if (!sym) {
		error("Core", "Cannot load statistic name mappings.");
	}
	ieDword stat = sym->GetValue(statName);
	if (stat == (ieDword) ~0) {
		Log(LogLevel::Warning, "Core", "Cannot translate symbol: {}", statName);
	}
	return stat;
}

}

namespace ie {

// Interface::Init: "abilityTables = std::make_unique<AbilityTables>(MaximumAbility);"
void Interface::InitAbilityTables()
{
	abilityTables = std::make_unique<AbilityTables>(MaximumAbility);
}

}
