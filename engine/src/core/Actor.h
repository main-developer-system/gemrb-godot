// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Scriptable/Actor: the beginning of it. The stats, schedule and bump rules
// that movement needed were ported earlier into Movable and stay there until the full
// Actor port (stage 9) moves them here; this class holds what the script engine reads.
#pragma once

#include "Movable.h"

#include <string>

namespace ie {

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
};

} // namespace ie
