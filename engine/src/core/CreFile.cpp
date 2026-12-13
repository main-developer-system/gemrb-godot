// SPDX-License-Identifier: GPL-2.0-or-later
// Port of GemRB plugins/CREImporter/CREImporter.cpp (BG/BG2 layout).
#include "CreFile.h"

#include "GameData.h"
#include "Log.h"

#include <map>

namespace ie {

namespace {
template<typename T>
T Rd(DataStream& s) { T v {}; s.ReadLE(v); return v; }
ResRef RdRef(DataStream& s) { std::string r; s.ReadFixed(r, 8); while (!r.empty() && r.back() == ' ') r.pop_back(); return ResRef(r); }
std::string RdVar(DataStream& s) { std::string r; s.ReadFixed(r, 32); while (!r.empty() && r.back() == ' ') r.pop_back(); return r; }
}

// GemRB CREImporter::SetupColor: values >= the first randcolr.2da column header are
// random color picks.
void CreFile::SetupColor(GameData& gd, uint32_t& stat)
{
	static Table2DA::index_t RandColor = 1;
	static std::map<uint32_t, std::vector<unsigned char>> randcolors;
	if (RandColor == 0) return;

	Table2DA::index_t RandRows = 0;
	if (randcolors.empty()) {
		auto rndcol = gd.LoadTable(ResRef("randcolr"), true);
		if (rndcol) {
			RandColor = rndcol->GetColumnCount(0);
			RandRows = rndcol->GetRowCount();
		}
		if (RandRows <= 1 || RandColor == 0) {
			RandColor = 0;
			return;
		}
		for (Table2DA::index_t cols = RandColor - 1; cols != 0; cols--) {
			int color = strtosigned<int>(rndcol->QueryField(0, cols).c_str());
			randcolors[uint32_t(color)] = std::vector<unsigned char>(RandRows - 1);
			for (Table2DA::index_t i = 1; i < RandRows; i++) {
				randcolors[uint32_t(color)][i - 1] = strtounsigned<unsigned char>(rndcol->QueryField(i, cols).c_str());
			}
		}
	}
	if (stat < randcolors.begin()->first) return;
	RandRows = Table2DA::index_t(randcolors.begin()->second.size());
	auto colors = randcolors.find(stat);
	if (colors == randcolors.end()) {
		Log(LogLevel::Error, "CREImporter", std::format("Missing random color index in randcolr.2da: {}", stat));
		stat = randcolors.begin()->second[RAND<Table2DA::index_t>(0, RandRows - 1)];
		return;
	}
	stat = colors->second[RAND<uint32_t>(0, RandRows - 1)];
}

bool CreFile::Open(DataStream& s, GameData& gd, CreData& a)
{
	char sig[8] = {};
	s.Read(sig, 8);
	a.isCharacter = false;
	CREOffset = 0;
	if (strncmp(sig, "CHR ", 4) == 0) {
		a.isCharacter = true;
		a.chrName = RdVar(s);
		CREOffset = Rd<uint32_t>(s);
		s.Seek(CREOffset);
		s.Read(sig, 8);
	}
	if (strncmp(sig, "CRE V1.0", 8) == 0) a.version = CREVersion::V1_0;
	else if (strncmp(sig, "CRE V1.2", 8) == 0) a.version = CREVersion::V1_2;
	else if (strncmp(sig, "CRE V2.2", 8) == 0) a.version = CREVersion::V2_2;
	else if (strncmp(sig, "CRE V9.0", 8) == 0) a.version = CREVersion::V9_0;
	else if (strncmp(sig, "CRE V0.0", 8) == 0) a.version = CREVersion::GemRB;
	else {
		Log(LogLevel::Error, "CREImporter", std::string("Not a CRE File or File Version not supported: ") + std::string(sig, 8));
		return false;
	}
	if (a.version != CREVersion::V1_0) {
		Log(LogLevel::Error, "CREImporter", "CRE layout not ported yet (PST/IWD/IWD2/GemRB come with stage 14)");
		return false;
	}

	// GetActor
	a.LongStrRef = Rd<uint32_t>(s);
	a.ShortStrRef = Rd<uint32_t>(s);
	if (a.ShortStrRef == 0xffffffff) a.ShortStrRef = a.LongStrRef;
	// not stored anywhere: Scriptable::VOODOO_VISUAL_RANGE (28; PST 34, stage 14) and
	// VOODOO_DIALOG_RANGE
	a.BaseStats[IE_VISUALRANGE] = 28;
	a.BaseStats[IE_DIALOGRANGE] = 15; // voodooconst.h VOODOO_DIALOG_RANGE
	auto& st = a.BaseStats;
	st[IE_MC_FLAGS] = Rd<uint32_t>(s);
	st[IE_XPVALUE] = Rd<uint32_t>(s);
	st[IE_XP] = Rd<uint32_t>(s);
	st[IE_GOLD] = Rd<uint32_t>(s);
	st[IE_STATE_ID] = Rd<uint32_t>(s);
	int16_t hp = Rd<int16_t>(s);
	st[IE_HITPOINTS] = uint32_t(int32_t(hp));
	if (hp <= 0 && int32_t(st[IE_XPVALUE]) < 0) st[IE_STATE_ID] |= STATE_DEAD;
	st[IE_MAXHITPOINTS] = Rd<uint16_t>(s);
	st[IE_ANIMATION_ID] = Rd<uint32_t>(s);
	s.Read(a.pstBG1colors.data(), 7);
	for (size_t i = 0; i < a.pstBG1colors.size(); i++) {
		uint32_t t = a.pstBG1colors[i];
		SetupColor(gd, t);
		t |= t << 8;
		t |= t << 16;
		st[IE_COLORS + i] = t;
	}
	TotSCEFF = Rd<uint8_t>(s);
	if (TotSCEFF) a.version = CREVersion::V1_1;
	a.SmallPortrait = RdRef(s);
	a.LargePortrait = RdRef(s);
	if (gd.HasFeature("HasEEEffects")) {
		// bg2ee stores M and L but not S; GemRB swaps the last letter to S
		std::string sp = a.SmallPortrait.Str();
		if (!sp.empty() && sp != "none") { sp.back() = 's'; a.SmallPortrait = ResRef(sp); }
	} else {
		if (a.SmallPortrait.IsEmpty()) a.SmallPortrait = ResRef("NONE");
		if (a.LargePortrait.IsEmpty()) a.LargePortrait = ResRef("NONE");
	}

	GetActorBG(s, a);
	const size_t inventorySize = 38;

	// ReadEffects
	a.effectVersion2 = TotSCEFF != 0;
	size_t fxSize = a.effectVersion2 ? 264 : 48;
	s.Seek(EffectsOffset + CREOffset);
	a.effects.resize(EffectsCount);
	for (auto& fx : a.effects) {
		fx.resize(fxSize);
		s.Read(fx.data(), fxSize);
	}

	// ReadInventory (raw: slots + items)
	s.Seek(ItemSlotsOffset + CREOffset);
	std::vector<uint16_t> indices(inventorySize);
	for (auto& idx : indices) idx = Rd<uint16_t>(s);
	a.equippedSlot = Rd<int16_t>(s);
	a.equippedHeader = Rd<uint16_t>(s);
	a.slots.assign(inventorySize, -1);
	a.items.clear();
	for (size_t i = 0; i < inventorySize; ++i) {
		uint16_t index = indices[i];
		if (index == 0xffff) continue;
		if (index >= ItemsCount) {
			Log(LogLevel::Error, "CREImporter", std::format("Invalid item index ({}) in creature!", index));
			continue;
		}
		s.Seek(ItemsOffset + index * 20 + CREOffset);
		CREItem it;
		it.ItemResRef = RdRef(s);
		it.Expired = Rd<uint16_t>(s);
		for (auto& u : it.Usages) u = Rd<uint16_t>(s);
		it.Flags = Rd<uint32_t>(s);
		a.slots[i] = int(a.items.size());
		a.items.push_back(it);
	}

	// ReadSpellbook
	std::vector<CREKnownSpell> known(KnownSpellsCount);
	std::vector<CREMemorizedSpell> memorized(MemorizedSpellsCount);
	std::vector<bool> knownUsed(KnownSpellsCount), memUsed(MemorizedSpellsCount);
	s.Seek(KnownSpellsOffset + CREOffset);
	for (auto& k : known) {
		k.SpellResRef = RdRef(s);
		k.Level = Rd<uint16_t>(s);
		k.Type = Rd<uint16_t>(s);
	}
	s.Seek(MemorizedSpellsOffset + CREOffset);
	for (auto& m : memorized) {
		m.SpellResRef = RdRef(s);
		m.Flags = Rd<uint32_t>(s);
	}
	s.Seek(SpellMemorizationOffset + CREOffset);
	for (uint32_t i = 0; i < SpellMemorizationCount; i++) {
		CRESpellMemorization sm;
		sm.Level = Rd<uint16_t>(s);
		sm.Number = Rd<uint16_t>(s);
		sm.Number2 = Rd<uint16_t>(s);
		sm.Type = Rd<uint16_t>(s);
		uint32_t memIndex = Rd<uint32_t>(s), memCount = Rd<uint32_t>(s);
		size_t here = s.Tell();
		unsigned int j = KnownSpellsCount;
		while (j--) {
			if (knownUsed[j]) continue;
			if (known[j].Type == sm.Type && known[j].Level == sm.Level) {
				sm.knownSpells.push_back(known[j]);
				knownUsed[j] = true;
			}
		}
		for (uint32_t idx = 0; idx < memCount; idx++) {
			uint32_t k = memIndex + idx;
			if (k >= MemorizedSpellsCount) break; // GemRB asserts here
			if (!memUsed[k]) {
				sm.memorizedSpells.push_back(memorized[k]);
				memUsed[k] = true;
				continue;
			}
			Log(LogLevel::Warning, "CREImporter", std::format("Duplicate memorized spell({}) in creature!", k));
		}
		a.spellbook.push_back(std::move(sm));
		s.Seek(here);
	}
	return true;
}

// GemRB CREImporter::GetActorBG
void CreFile::GetActorBG(DataStream& s, CreData& a)
{
	auto& st = a.BaseStats;
	auto u8 = [&](int stat) { st[stat] = Rd<uint8_t>(s); };
	auto s8 = [&](int stat) { st[stat] = uint32_t(int32_t(Rd<int8_t>(s))); };
	auto s16 = [&](int stat) { st[stat] = uint32_t(int32_t(Rd<int16_t>(s))); };
	u8(IE_REPUTATION);
	u8(IE_HIDEINSHADOWS);
	Rd<int16_t>(s); // ArmorClass, the last computed value
	a.naturalAC = Rd<int16_t>(s);
	s16(IE_ACCRUSHINGMOD);
	s16(IE_ACMISSILEMOD);
	s16(IE_ACPIERCINGMOD);
	s16(IE_ACSLASHINGMOD);
	a.toHitBase = Rd<int8_t>(s);
	int16_t tmpWord = int16_t(Rd<int8_t>(s) * 2);
	if (tmpWord > 10) tmpWord -= 11;
	st[IE_NUMBEROFATTACKS] = uint8_t(tmpWord);
	for (int stat : { IE_SAVEVSDEATH, IE_SAVEVSWANDS, IE_SAVEVSPOLY, IE_SAVEVSBREATH, IE_SAVEVSSPELL, IE_RESISTFIRE,
			  IE_RESISTCOLD, IE_RESISTELECTRICITY, IE_RESISTACID, IE_RESISTMAGIC, IE_RESISTMAGICFIRE,
			  IE_RESISTMAGICCOLD, IE_RESISTSLASHING, IE_RESISTCRUSHING, IE_RESISTPIERCING, IE_RESISTMISSILE })
		s8(stat);
	for (int stat : { IE_DETECTILLUSIONS, IE_SETTRAPS, IE_LORE, IE_LOCKPICKING, IE_STEALTH, IE_TRAPS, IE_PICKPOCKET,
			  IE_FATIGUE, IE_INTOXICATION })
		u8(stat);
	s8(IE_LUCK);
	for (int i = 0; i < 21; i++) u8(IE_PROFICIENCYBASTARDSWORD + i);
	u8(IE_TRACKING);
	s.Skip(32);
	for (auto& ref : a.StrRefs) ref = Rd<uint32_t>(s);
	u8(IE_LEVEL);
	u8(IE_LEVEL2);
	u8(IE_LEVEL3);
	a.ignoredGender = Rd<uint8_t>(s);
	for (int stat : { IE_STR, IE_STREXTRA, IE_INT, IE_WIS, IE_DEX, IE_CON, IE_CHR, IE_MORALE, IE_MORALEBREAK,
			  IE_HATEDRACE, IE_MORALERECOVERYTIME })
		u8(stat);
	Rd<int8_t>(s); // MageSpecUpperWorld
	uint32_t kit = Rd<uint32_t>(s);
	st[IE_KIT] = ((kit & 0xffff) << 16) + ((kit & 0xffff0000) >> 16);
	for (int lvl : { SCR_OVERRIDE, SCR_CLASS, SCR_RACE, SCR_GENERAL, SCR_DEFAULT }) a.Scripts[lvl] = RdRef(s);
	for (int stat : { IE_EA, IE_GENERAL, IE_RACE, IE_CLASS, IE_SPECIFIC, IE_SEX }) u8(stat);
	s.Skip(5); // 5x SpecialCase in bg2/ee
	u8(IE_ALIGNMENT);
	a.saveGlobalID = Rd<uint16_t>(s);
	a.savelocalID = Rd<uint16_t>(s);
	a.ScriptName = RdVar(s);

	KnownSpellsOffset = Rd<uint32_t>(s);
	KnownSpellsCount = Rd<uint32_t>(s);
	SpellMemorizationOffset = Rd<uint32_t>(s);
	SpellMemorizationCount = Rd<uint32_t>(s);
	MemorizedSpellsOffset = Rd<uint32_t>(s);
	MemorizedSpellsCount = Rd<uint32_t>(s);
	ItemSlotsOffset = Rd<uint32_t>(s);
	ItemsOffset = Rd<uint32_t>(s);
	ItemsCount = Rd<uint32_t>(s);
	EffectsOffset = Rd<uint32_t>(s);
	EffectsCount = Rd<uint32_t>(s);
	a.Dialog = RdRef(s);
	// GemRB drops a literal NONE (the file doesn't exist) unless used as a library
	if (a.Dialog == ResRef("NONE")) a.Dialog = ResRef();
}

} // namespace ie
