// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB Interface.cpp and GameData.cpp: the pieces the effect opcodes (FXOpcodes) call (summoning,
// EFF files, 2DA lists, stat bonus tables)
#include "Interface.h"
#include "Tables.h"
#include "Actor.h"
#include "ie_stats.h"
#include "ie_types.h"
#include "DisplayMessage.h"
#include "EffectMgr.h"
#include "EffectQueue.h"
#include "Game.h"
#include "GameData.h"
#include "Map.h"
#include "ScriptedAnimation.h"
#include "TableMgr.h"
#include "RNG.h"
#include "script/GameScript.h"

namespace ie {

Actor* Interface::SummonCreature(const ResRef& resource, const ResRef& animRes, Scriptable* Owner, const Actor* target, const Point& position, int eamod, int level, std::unique_ptr<Effect> fx, bool sexmod)
{
	static EffectRef fx_summon_disable_ref = { "AvatarRemovalModifier", -1 };
	//maximum number of monsters summoned
	int cnt = 10;
	Actor* ab = nullptr;
	const Actor* summoner = nullptr;

	Map* map;
	if (target) {
		map = target->GetCurrentArea();
	} else if (Owner) {
		map = Owner->GetCurrentArea();
	} else {
		map = game->GetCurrentArea();
	}
	if (!map) {
		return nullptr;
	}

	summoner = Scriptable::As<Actor>(Owner);

	while (cnt--) {
		Actor* tmp = gamedata->GetCreature(resource);
		if (!tmp) {
			ab = nullptr;
			break;
		}

		//if summoner is an actor, filter out opponent summons
		//this is done by clearing the filter when appropriate
		//non actors and neutrals can summon as much as they want
		ieDword flag = GA_NO_DEAD | GA_NO_ALLY | GA_NO_ENEMY;

		if (summoner) {
			tmp->objects.LastSummoner = Owner->GetGlobalID();
			ieDword ea = summoner->GetStat(IE_EA);
			if (ea <= EA_GOODCUTOFF) {
				flag &= ~GA_NO_ALLY;
			} else if (ea >= EA_EVILCUTOFF) {
				flag &= ~GA_NO_ENEMY;
			}
		}

		// mark the summon, but only if they don't have a special sex already
		if (sexmod && tmp->BaseStats[IE_SEX] < SEX_EXTRA && tmp->BaseStats[IE_SEX] != SEX_ILLUSION) {
			tmp->SetBase(IE_SEX, SEX_SUMMON);
		}

		// only allow up to the summoning limit of new summoned creatures
		// the summoned creatures have a special IE_SEX
		// but also only limit the party, so spore colonies can reproduce more
		ieDword sex = tmp->GetStat(IE_SEX);
		int limit = gamedata->GetSummoningLimit(sex);
		if (limit && sexmod && map->CountSummons(flag, sex) >= limit && summoner && summoner->InParty) {
			//summoning limit reached
			displaymsg->DisplayConstantString(HCStrings::SummoningLimit, GUIColors::WHITE);
			delete tmp;
			break;
		}

		ab = tmp;
		//Always use Base stats for the recently summoned creature

		bool enemyally = true;
		if (summoner && (eamod == EAM_SOURCEALLY || eamod == EAM_SOURCEENEMY)) {
			enemyally = summoner->GetStat(IE_EA) > EA_GOODCUTOFF;
		} else if (target) {
			enemyally = target->GetBase(IE_EA) > EA_GOODCUTOFF;
		}

		switch (eamod) {
			case EAM_SOURCEALLY:
			case EAM_ALLY:
				if (enemyally) {
					ab->SetBase(IE_EA, EA_ENEMY); //is this the summoned EA?
				} else {
					ab->SetBase(IE_EA, EA_CONTROLLED); //is this the summoned EA?
				}
				break;
			case EAM_SOURCEENEMY:
			case EAM_ENEMY:
				if (enemyally) {
					ab->SetBase(IE_EA, EA_CONTROLLED); //is this the summoned EA?
				} else {
					ab->SetBase(IE_EA, EA_ENEMY); //is this the summoned EA?
				}
				break;
			case EAM_NEUTRAL:
				ab->SetBase(IE_EA, EA_NEUTRAL);
				break;
			default:
				break;
		}

		map->AddActor(ab, true);
		ab->SetPosition(position, true, Size(), ab->circleSize);
		ab->RefreshEffects();

		// guessing, since this trigger was unused in the originals — likely duplicating LastSummoner
		if (Owner) {
			Owner->AddTrigger(TriggerEntry(trigger_summoned, ab->GetGlobalID()));
		}

		auto vvc = gamedata->GetScriptedAnimation(animRes, false);
		if (vvc) {
			// This is the final position of the summoned creature
			// not the original target point
			vvc->SetPos(ab->Pos);
			// force vvc to play only once
			vvc->PlayOnce();
			ieDword newDuration = vvc->GetSequenceDuration(Time.defaultTicksPerSec) * 9 / 10 + core->GetGame()->GameTime;
			map->AddVVCell(std::move(vvc));

			// set up the summon disable effect
			auto newfx = EffectQueue::CreateEffect(fx_summon_disable_ref, 0, 1, FX_DURATION_ABSOLUTE);
			if (newfx) {
				newfx->Duration = newDuration;
				ApplyEffect(std::move(newfx), ab, ab);
			}
		}

		//remove the xp value of friendly summons
		if (ab->BaseStats[IE_EA] < EA_GOODCUTOFF) {
			ab->SetBase(IE_XPVALUE, 0);
		}
		if (fx) {
			ApplyEffect(std::make_unique<Effect>(*fx), ab, Owner);
		}

		//this check should happen after the fact
		// FIXME: shouldn't this be IE_XPVALUE, the CR? IE_XP holds the actual xp gained, only useful for pcs
		level -= ab->GetBase(IE_XP);
		if (level < 0 || ab->GetBase(IE_XP) == 0) {
			break;
		}
	}

	return ab;
}

std::unique_ptr<Effect> Interface::GetEffect(const ResRef& resname, int level, const Point& p)
{
	//Don't free this reference, it is cached!
	auto effect = gamedata->GetEffect(resname);
	if (!effect) {
		return nullptr;
	}
	if (level != -1) {
		if (!level) {
			level = 1;
		}
		effect->Power = level;
	}
	effect->Pos = p;
	return effect;
}

void Interface::GetResRefFrom2DA(const ResRef& resref, ResRef& resource1, ResRef& resource2, ResRef& resource3) const
{
	resource1.Reset();
	resource2.Reset();
	resource3.Reset();

	AutoTable tab = gamedata->LoadTable(resref);
	if (tab) {
		TableMgr::index_t cols = tab->GetColumnCount();
		TableMgr::index_t row = RAND<TableMgr::index_t>(0, tab->GetRowCount() - 1);
		resource1 = tab->QueryField(row, 0);
		if (cols > 1) {
			resource2 = tab->QueryField(row, 1);
		}
		if (cols > 2) {
			resource3 = tab->QueryField(row, 2);
		}
	}
}

std::vector<ieDword> Interface::GetListFrom2DAInternal(const ResRef& resref) const
{
	std::vector<ieDword> ret;

	AutoTable tab = gamedata->LoadTable(resref);
	if (tab) {
		ret.resize(tab->GetRowCount());
		for (size_t i = 0; i < ret.size(); ++i) {
			ret.at(i) = tab->QueryFieldUnsigned<ieDword>(i, 0);
		}
	}

	return ret;
}

const std::vector<ieDword>* Interface::GetListFrom2DA(const ResRef& tablename)
{
	auto listptr = lists.Get(tablename.c_str());
	if (listptr == nullptr) {
		listptr = &lists.Set(tablename.c_str(), GetListFrom2DAInternal(tablename));
	}

	return listptr;
}

int Interface::ResolveStatBonus(const Actor* actor, const ResRef& tableName, ieDword flags, int value)
{
	AutoTable mtm = gamedata->LoadTable(tableName, true);
	if (!mtm) {
		return 0;
	}
	TableMgr::index_t count = mtm->GetRowCount();
	if (count < 1) {
		return 0;
	}
	int ret = 0;
	// tables for additive modifiers of bonus type
	for (TableMgr::index_t i = 0; i < count; i++) {
		ResRef subTableName = mtm->GetRowName(i);
		int checkcol = mtm->QueryFieldSigned<int>(i, 1);
		unsigned int readcol = mtm->QueryFieldUnsigned<unsigned int>(i, 2);
		int stat = TranslateStat(mtm->QueryField(i, 0));
		if (!(flags & 1)) {
			value = actor->GetSafeStat(stat);
		}
		auto tm = gamedata->LoadTable(subTableName);
		if (!tm) continue;

		TableMgr::index_t row;
		if (checkcol == -1) {
			// use the row names
			row = tm->GetRowIndex(std::to_string(value));
		} else {
			// use the checkcol column (default of 0)
			row = tm->FindTableValue(checkcol, value, 0);
		}
		if (row != TableMgr::npos) {
			ret += tm->QueryFieldSigned<int>(row, readcol);
		}
	}
	return ret;
}

std::unique_ptr<Effect> GameData::GetEffect(const ResRef& resname)
{
	auto effect = EffectCache.find(resname);
	if (effect != EffectCache.end()) {
		return std::make_unique<Effect>(*effect->second);
	}
	DataStream* str = GetResourceStream(resname, IE_EFF_CLASS_ID);
	PluginHolder<EffectMgr> em = MakePluginHolder<EffectMgr>(IE_EFF_CLASS_ID);
	if (!em) {
		delete str;
		return nullptr;
	}
	if (!em->Open(str)) {
		return nullptr;
	}

	auto newEffect = em->GetEffect();
	if (newEffect == nullptr) {
		return nullptr;
	}

	auto effectCopy = std::make_unique<Effect>(*newEffect);
	EffectCache[resname] = std::move(newEffect);
	return effectCopy;
}

}
