// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Scriptable/Actor: the beginning of it. The stats, schedule and bump rules
// that movement needed were ported earlier into Movable and stay there until the full
// Actor port (stage 9) moves them here; this class holds what the script engine reads.
#pragma once

#include "Interface.h"
#include "Movable.h"

#include <string>

namespace ie {

// GemRB Actor.h: stat modifier types (NewBase, effects)
#define MOD_ADDITIVE       0
#define MOD_ABSOLUTE       1
#define MOD_PERCENT        2
#define MOD_MULTIPLICATIVE 3
#define MOD_DIVISIVE       4
#define MOD_MODULUS        5
#define MOD_LOGAND         6
#define MOD_LOGOR          7
#define MOD_BITAND         8
#define MOD_BITOR          9
#define MOD_INVERSE        10


class Actor : public Movable {
public:
	Actor() : Movable(ST_ACTOR) {}

	std::string LongName, ShortName; // from the CRE's strrefs, as UTF-8

	const std::string& GetLongName() const { return LongName; }
	ieDword GetSafeStat(unsigned int stat) const { return GetStat(stat); } // no polymorph yet
	// Actor::OverrideActions: charm, berserk, confusion and feeblemind take over the AI
	bool OverrideActions();
	// Actor::IdleActions: looking around, bored and idle sounds
	void IdleActions(bool nonidle);
	// Actor::ResetAttackProjectile
	void ResetAttackProjectile() {}
	std::string dump() const override;
	// Actor::GetXPLevel: the average of the class levels; until classes are ported
	// (stage 9) the first level stat, which is right for single-classed creatures
	int GetXPLevel(int modified) const;
	// Actor::AC.GetTotal: natural, armour, deflection and the rest come with items and
	// effects (stage 9 and 10); until then the CRE's armour class stat
	int GetTotalAC() const;
	// Actor::BaseStats: the creature's own stats; Modified adds effects (stage 10) on top
	std::array<ieDword, MAX_STATS> BaseStats {};
	ieDword GetBase(unsigned int stat) const { return stat < MAX_STATS ? BaseStats[stat] : 0; }
	// Actor::SetBase / SetBaseNoPCF / SetBaseBit / SetStat. Stat clamping (the stat
	// limit tables) and the post-change functions (death at 0 HP and the like) come
	// with the rules in stage 9; until then the value is stored as given.
	bool SetBase(unsigned int StatIndex, ieDword Value);
	bool SetBaseNoPCF(unsigned int StatIndex, ieDword Value) { return SetBase(StatIndex, Value); }
	bool SetBaseBit(unsigned int StatIndex, ieDword Value, bool setreset);
	bool SetStat(unsigned int StatIndex, ieDword Value, int pcf);
	int NewBase(unsigned int StatIndex, ieDword ModifierValue, ieDword ModifierType);
	bool IsSelected() const { return selected; }
	ieDword TalkCount = 0; // Actor::TalkCount, times the party started a dialog with it
	ieDword InteractCount = 0;
	int LastDamageType = 0;
	int LastDamage = 0;
	// Actor::IsInExtendedParty: the party, familiars and other EA_ allies up to EA_FAMILIAR
	bool IsInExtendedParty() const { return Modified[IE_EA] <= EA_FAMILIAR || InParty > 0; }
	ieDword InTrap = 0;
	ieDword lastExit = 0; // the travel region the actor was sent through (Actor::lastExit)
	// Actor::SetInTrap / CannotPassEntrance
	void SetInTrap(ieDword setreset)
	{
		InTrap = setreset;
		if (setreset) {
			InternalFlags |= IF_INTRAP;
		} else {
			InternalFlags &= ~IF_INTRAP;
		}
	}
	bool CannotPassEntrance(ieDword exitID) const
	{
		if (lastExit != exitID) {
			return true;
		}

		if (InternalFlags & IF_PST_WMAPPING) {
			return true;
		}

		if (InternalFlags & IF_USEEXIT) {
			return false;
		}

		return true;
	}
	// Actor::ShouldModifyMorale
	bool ShouldModifyMorale() const
	{
		// pst ignores it for pcs, treating it more like reputation
		if (core->HasFeature(GFFlags::PST_STATE_FLAGS)) {
			return Modified[IE_EA] != EA_PC;
		}

		// in HoF, everyone else becomes immune to morale failure ("Mental Fortitude" in iwd2)
		if (core->GetGame()->HOFMode) {
			return Modified[IE_EA] == EA_PC && !(Modified[IE_SPECFLAGS] & SPECF_DRIVEN);
		}

		return true;
	}
	bool selected = false;
	ieDword disarmTrap = 0; // the trap this actor is disarming (Actor::disarmTrap)
	ieDword GetDisarmingTrap() const { return disarmTrap; }
	void SetDisarmingTrap(ieDword trapId) { disarmTrap = trapId; } // Selectable::Selected (stage 8)
	// Actor::GetActiveClass: the class, or for an inactive dual-class the old one
	ieDword GetActiveClass() const;
	// the class level getters and the class mask come with the class tables (stage 9)
	int GetClassLevel(const char* which) const;
	ieDword GetClassMask() const;
	int GetFighterLevel() const { return GetClassLevel("Fighter"); }
	int GetMageLevel() const { return GetClassLevel("Mage"); }
	int GetThiefLevel() const { return GetClassLevel("Thief"); }
	int GetBardLevel() const { return GetClassLevel("Bard"); }
	int GetClericLevel() const { return GetClassLevel("Cleric"); }
	int GetDruidLevel() const { return GetClassLevel("Druid"); }
	int GetMonkLevel() const { return GetClassLevel("Monk"); }
	int GetPaladinLevel() const { return GetClassLevel("Paladin"); }
	int GetRangerLevel() const { return GetClassLevel("Ranger"); }
	int GetSorcererLevel() const { return GetClassLevel("Sorcerer"); }
	int GetShamanLevel() const { return GetClassLevel("Shaman"); }
	// Actor::Persistent: party members and game (save) actors are not the area's
	bool Persistent() const { return InParty || (InternalFlags & IF_FROMGAME); }
};

} // namespace ie
