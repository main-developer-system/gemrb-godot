// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScript.cpp's spellbook and effect calls used by the spell book screens:
// GetKnownSpell(sCount), GetMemorizedSpell(sCount), MemorizeSpell, UnmemorizeSpell,
// RemoveSpell, ApplyEffect, CountEffects, DispelEffect, GetEffects and GetSpellCastOn.
#include "GUIScripts.h"

#include "EffectQueue.h"
#include "Game.h"
#include "GameData.h"
#include "Interface.h"
#include "Spell.h"
#include "Spellbook.h"
#include "script/GSUtils.h"

#include <stdexcept>

namespace ie::gs::GemRB {

static EffectRef work_ref;

ResRef GetKnownSpell(int globalID, int spellType, int level, int index)
{
	auto ks = GetActor(globalID)->spellbook.GetKnownSpell(spellType, level, index);
	if (!ks) throw std::runtime_error("Spell not found!");
	return ks->SpellResRef;
}

int GetKnownSpellsCount(int globalID, int spellType, int level)
{
	const Actor* actor = GetActor(globalID);
	if (level < 0) {
		int tmp = 0;
		for (int i = 0; i < 9; i++) {
			tmp += actor->spellbook.GetKnownSpellsCount(spellType, i);
		}
		return tmp;
	}
	return actor->spellbook.GetKnownSpellsCount(spellType, level);
}

MemorizedSpell GetMemorizedSpell(int globalID, int spellType, int level, int index)
{
	const CREMemorizedSpell* ms = GetActor(globalID)->spellbook.GetMemorizedSpell(spellType, level, index);
	if (!ms) throw std::runtime_error("Spell not found!");
	return { ms->SpellResRef, int(ms->Flags) };
}

int GetMemorizedSpellsCount(int globalID, int spellType, int level, bool castable)
{
	Actor* actor = GetActor(globalID);
	if (level < 0) {
		if (castable) {
			return actor->spellbook.GetSpellInfoSize(spellType);
		}
		return actor->spellbook.GetMemorizedSpellsCount(spellType, false);
	}
	return actor->spellbook.GetMemorizedSpellsCount(spellType, level, castable);
}

bool MemorizeSpell(int globalID, int spellType, int level, int index, bool enabled)
{
	Actor* actor = GetActor(globalID);
	auto ks = actor->spellbook.GetKnownSpell(spellType, level, index);
	if (!ks) throw std::runtime_error("Spell not found!");

	// auto-refresh innates (memorisation defaults to depleted)
	if (core->HasFeature(GFFlags::HAS_SPELLLIST)) {
		if (spellType == IE_IWD2_SPELL_INNATE) enabled = true;
	} else {
		if (spellType == IE_SPELL_TYPE_INNATE) enabled = true;
	}
	return actor->spellbook.MemorizeSpell(std::move(ks), enabled);
}

bool UnmemorizeSpell(int globalID, int spellType, int level, int index, uint8_t onlyDepleted)
{
	Actor* actor = GetActor(globalID);
	const CREMemorizedSpell* ms = actor->spellbook.GetMemorizedSpell(spellType, level, index);
	if (!ms) throw std::runtime_error("Spell not found!\n");
	if (onlyDepleted) {
		return actor->spellbook.UnmemorizeSpell(ms->SpellResRef, false, onlyDepleted);
	}
	return actor->spellbook.UnmemorizeSpell(ms);
}

bool RemoveSpell(int globalID, const ResRef& spellRef)
{
	Actor* actor = GetActor(globalID);
	const bool ret = actor->spellbook.KnowSpell(spellRef);
	actor->spellbook.RemoveSpell(spellRef);
	return ret;
}

bool RemoveSpell(int globalID, int spellType, int level, int index)
{
	Actor* actor = GetActor(globalID);
	auto ks = actor->spellbook.GetKnownSpell(spellType, level, index);
	if (!ks) throw std::runtime_error("Spell not known!");
	return actor->spellbook.RemoveSpell(ks.get());
}

void ApplyEffect(int globalID, const char* opcodeName, int param1, int param2, const ResRef& resref1, const ResRef& resref2, const ResRef& resref3, const ResRef& source, ieWord timing)
{
	Actor* actor = GetActor(globalID);
	work_ref.Name = opcodeName;
	work_ref.opcode = -1;
	auto fx = EffectQueue::CreateEffect(work_ref, param1, param2, timing);
	if (!fx) {
		//invalid effect name didn't resolve to opcode
		throw std::runtime_error("Invalid effect name!\n");
	}
	fx->Resource = resref1;
	fx->Resource2 = resref2;
	fx->Resource3 = resref3;
	fx->SourceRef = source;
	// fx->SourceType is probably useless here, so we leave it unset
	//This is a hack...
	fx->Parameter3 = 1;

	core->ApplyEffect(std::move(fx), actor, actor);
}

int CountEffects(int globalID, const char* opcodeName, int param1, int param2, const ResRef& resref, const ResRef& sourceRef)
{
	const Actor* actor = GetActor(globalID);
	work_ref.Name = opcodeName;
	work_ref.opcode = -1;
	return int(actor->fxqueue.CountEffects(work_ref, ieDword(param1), ieDword(param2), resref, sourceRef));
}

void DispelEffect(int globalID, const char* effectName, int param2)
{
	Actor* actor = GetActor(globalID);
	work_ref.Name = effectName;
	work_ref.opcode = -1;
	actor->fxqueue.RemoveAllEffectsWithParam(work_ref, ieDword(param2));
}

std::vector<EffectInfo> GetEffects(int globalID, const char* opcodeName)
{
	Actor* actor = GetActor(globalID);
	work_ref.Name = opcodeName;
	work_ref.opcode = -1;
	if (EffectQueue::ResolveEffect(work_ref) < 0) {
		throw std::runtime_error("Invalid effect name provided!");
	}

	std::vector<EffectInfo> effects;
	const size_t count = actor->fxqueue.CountEffects(work_ref, -1, -1);
	if (!count) return effects;

	auto GetSpellIcon = [](const ResRef& spellRef) {
		const Spell* spl = core->gamedata->GetSpell(spellRef, true);
		if (!spl) return ResRef {};
		ResRef icon = spl->SpellbookIcon;
		core->gamedata->FreeSpell(spl, spellRef, false);
		return icon;
	};

	auto f = actor->fxqueue.GetFirstEffect();
	Effect* fx = actor->fxqueue.GetNextEffect(f);
	while (fx) {
		if (fx->Opcode != static_cast<ieDword>(work_ref.opcode)) {
			fx = actor->fxqueue.GetNextEffect(f);
			continue;
		}
		EffectInfo info;
		info.Param1 = fx->Parameter1;
		info.Param2 = fx->Parameter2;
		info.Resource1 = fx->Resource;
		info.Resource2 = fx->Resource2;
		info.Resource3 = fx->Resource3;
		info.Spell1Icon = GetSpellIcon(fx->Resource);
		info.Spell2Icon = GetSpellIcon(fx->Resource2);
		info.Spell3Icon = GetSpellIcon(fx->Resource3);
		effects.push_back(info);
		fx = actor->fxqueue.GetNextEffect(f);
	}
	return effects;
}

ResRef GetSpellCastOn(int globalID)
{
	const Actor* actor = GetActor(globalID);
	ResRef splName;
	ResolveSpellName(splName, actor->objects.LastSpellOnMe);
	return splName;
}

}
