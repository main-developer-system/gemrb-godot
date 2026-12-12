// SPDX-License-Identifier: GPL-2.0-or-later
// CRE / CHR files: GemRB plugins/CREImporter (GetActor + GetActorBG, the inventory,
// spellbook and effect blocks), producing the raw creature record an Actor is
// built from. Game logic that GemRB runs while importing (random item tables,
// item sanitizing, equipping effects, spellbook slot bonuses) belongs to the
// Actor/Inventory layer and is applied there.
#pragma once

#include "Common.h"
#include "DataStream.h"
#include "ResRef.h"
#include "ie_stats.h"

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace ie {

class GameData;

#define MAX_STATS 256
#define SCR_OVERRIDE  0
#define SCR_AREA      1
#define SCR_SPECIFICS 2
#define SCR_RESERVED  3
#define SCR_CLASS     4
#define SCR_RACE      5
#define SCR_GENERAL   6
#define SCR_DEFAULT   7
#define MAX_SCRIPTS   8
#define VERBAL_COUNT  100

enum class CREVersion { V1_0, V1_1, V1_2, V2_2, V9_0, GemRB };

struct CREItem {
	ResRef ItemResRef;
	uint16_t Expired = 0;
	uint16_t Usages[3] = { 0, 0, 0 };
	uint32_t Flags = 0;
};
struct CREKnownSpell { ResRef SpellResRef; uint16_t Level = 0, Type = 0; };
struct CREMemorizedSpell { ResRef SpellResRef; uint32_t Flags = 0; };
struct CRESpellMemorization {
	uint16_t Level = 0, Number = 0, Number2 = 0, Type = 0;
	std::vector<CREKnownSpell> knownSpells;
	std::vector<CREMemorizedSpell> memorizedSpells;
};

struct CreData {
	CREVersion version = CREVersion::V1_0;
	bool isCharacter = false;
	std::string chrName; // CHR header name
	uint32_t LongStrRef = 0xffffffff, ShortStrRef = 0xffffffff;
	std::array<uint32_t, MAX_STATS> BaseStats {};
	int16_t naturalAC = 0;  // GemRB act->AC.SetNatural
	int8_t toHitBase = 0;   // GemRB act->ToHit.SetBase
	std::array<uint8_t, 7> pstBG1colors {};
	ResRef SmallPortrait, LargePortrait;
	std::array<uint32_t, VERBAL_COUNT> StrRefs {};
	ResRef Scripts[MAX_SCRIPTS];
	ResRef Dialog;
	std::string ScriptName;
	uint16_t saveGlobalID = 0, savelocalID = 0;
	uint8_t ignoredGender = 0;
	// inventory: slots[i] is the item in CRE slot i (fist slot not saved), or -1
	std::vector<int> slots;
	std::vector<CREItem> items;
	int16_t equippedSlot = 0;
	uint16_t equippedHeader = 0;
	std::vector<CRESpellMemorization> spellbook;
	// effects as stored: V1 (48 bytes) or, when effectVersion2, EFF V2.0 bodies (264 bytes)
	bool effectVersion2 = false;
	std::vector<std::vector<uint8_t>> effects;
};

class CreFile {
public:
	// GemRB CREImporter::Import + GetActor. Only the BG/BG2 layouts (V1.0/V1.1) are
	// read for now; PST, IWD, IWD2 and GemRB's own layout come with stage 14.
	bool Open(DataStream& str, GameData& gd, CreData& out);

private:
	void GetActorBG(DataStream& s, CreData& a);
	void SetupColor(GameData& gd, uint32_t& stat);
	uint32_t KnownSpellsOffset = 0, KnownSpellsCount = 0, SpellMemorizationOffset = 0, SpellMemorizationCount = 0,
		 MemorizedSpellsOffset = 0, MemorizedSpellsCount = 0, ItemSlotsOffset = 0, ItemsOffset = 0, ItemsCount = 0,
		 EffectsOffset = 0, EffectsCount = 0, CREOffset = 0;
	uint8_t TotSCEFF = 0;
};

} // namespace ie
