// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "EffectQueue.h"

#include "ie_stats.h"
#include "strrefs.h"

#include "Effect.h"
#include "Game.h"
#include "GameData.h"
#include "Interface.h"
#include "Map.h"
#include "Region.h"

#include "script/GSUtils.h" // for DiffCore
#include "script/GameScript.h" // only for ID_Allegiance
#include "Actor.h"

namespace ie {

static std::vector<EffectDesc> effectnames;





static EffectRef fx_unsummon_creature_ref = { "UnsummonCreature", -1 };
static EffectRef fx_ac_vs_creature_type_ref = { "ACVsCreatureType", -1 };
static EffectRef fx_spell_focus_ref = { "SpellFocus", -1 };
static EffectRef fx_spell_resistance_ref = { "SpellResistance", -1 };
static EffectRef fx_protection_from_display_string_ref = { "Protection:String", -1 };
static EffectRef fx_activate_spell_sequencer_ref = { "Sequencer:Activate", -1 };

// immunity effects (setters of IE_IMMUNITY)
static EffectRef fx_level_immunity_ref = { "Protection:SpellLevel", -1 };
static EffectRef fx_opcode_immunity_ref = { "Protection:Opcode", -1 }; //bg2
static EffectRef fx_opcode_immunity2_ref = { "Protection:Opcode2", -1 }; //iwd
static EffectRef fx_spell_immunity_ref = { "Protection:Spell", -1 }; //bg2
static EffectRef fx_spell_immunity2_ref = { "Protection:Spell2", -1 }; //iwd
static EffectRef fx_school_immunity_ref = { "Protection:School", -1 };
static EffectRef fx_secondary_type_immunity_ref = { "Protection:SecondaryType", -1 };
static EffectRef fx_projectile_immunity_ref = { "Protection:Projectile", -1 };

//decrementing immunity effects
static EffectRef fx_level_immunity_dec_ref = { "Protection:SpellLevelDec", -1 };
static EffectRef fx_spell_immunity_dec_ref = { "Protection:SpellDec", -1 };
static EffectRef fx_school_immunity_dec_ref = { "Protection:SchoolDec", -1 };
static EffectRef fx_secondary_type_immunity_dec_ref = { "Protection:SecondaryTypeDec", -1 };

//bounce effects
static EffectRef fx_projectile_bounce_ref = { "Bounce:Projectile", -1 };
static EffectRef fx_level_bounce_ref = { "Bounce:SpellLevel", -1 };
//static EffectRef fx_opcode_bounce_ref = { "Bounce:Opcode", -1 };
static EffectRef fx_spell_bounce_ref = { "Bounce:Spell", -1 };
static EffectRef fx_school_bounce_ref = { "Bounce:School", -1 };
static EffectRef fx_secondary_type_bounce_ref = { "Bounce:SecondaryType", -1 };

//decrementing bounce effects
static EffectRef fx_level_bounce_dec_ref = { "Bounce:SpellLevelDec", -1 };
static EffectRef fx_spell_bounce_dec_ref = { "Bounce:SpellDec", -1 };
static EffectRef fx_school_bounce_dec_ref = { "Bounce:SchoolDec", -1 };
static EffectRef fx_secondary_type_bounce_dec_ref = { "Bounce:SecondaryTypeDec", -1 };

//spelltrap (multiple decrementing immunity)
static EffectRef fx_spelltrap = { "SpellTrap", -1 };

//weapon immunity
static EffectRef fx_weapon_immunity_ref = { "Protection:Weapons", -1 };

bool EffectQueue::match_ids(const Actor* target, int table, ieDword value)
{
	if (value == 0) {
		return true;
	}

	int a, stat;

	switch (table) {
		case 0:
			stat = IE_FACTION;
			break;
		case 1:
			stat = IE_TEAM;
			break;
		case 2: //EA
			return GameScript::ID_Allegiance(target, value);
		case 3: //GENERAL
			//this is a hack to support dead only projectiles in PST
			//if it interferes with something feel free to remove
			if (value == GEN_DEAD && target->GetStat(IE_STATE_ID) & STATE_DEAD) {
				return true;
			}
			stat = IE_GENERAL;
			break;
		case 4: //RACE
			stat = IE_RACE;
			break;
		case 5: //CLASS
			stat = IE_CLASS;
			break;
		case 6: //SPECIFIC
			stat = IE_SPECIFIC;
			break;
		case 7: //GENDER
			stat = IE_SEX;
			break;
		case 8: //ALIGNMENT
			stat = target->GetStat(IE_ALIGNMENT);
			a = value & 15;
			if (a && a != (stat & 15)) {
				return false;
			}
			a = value & 0xf0;
			if (a && a != (stat & 0xf0)) {
				return false;
			}
			return true;
		case 9:
			stat = target->GetClassMask();
			if (value & stat) return true;
			return false;
		default:
			return false;
	}

	if (stat == IE_CLASS) {
		return target->GetActiveClass() == value;
	}
	return target->GetStat(stat) == value;
}

/*
static const bool fx_instant[MAX_TIMING_MODE]={true,true,true,false,false,false,false,false,true,true,true,true};

static inline bool IsInstant(ieByte timingmode)
{
	if( timingmode>=MAX_TIMING_MODE) return false;
	return fx_instant[timingmode];
}*/

static const bool fx_equipped[MAX_TIMING_MODE] = { false, false, true, false, false, true, false, false, true, false, false, false };

static inline bool IsEquipped(ieWord timingmode)
{
	if (timingmode >= MAX_TIMING_MODE) return false;
	return fx_equipped[timingmode];
}

static const bool fx_relative[MAX_TIMING_MODE] = { true, false, false, true, true, true, false, false, false, false, true, false };

static inline bool NeedPrepare(ieWord timingmode)
{
	if (timingmode >= MAX_TIMING_MODE) return false;
	return fx_relative[timingmode];
}

enum class TimingType {
	Invalid = -1,
	Permanent,
	Delayed,
	Duration
};

static const TimingType fx_prepared[MAX_TIMING_MODE] = { TimingType::Duration, TimingType::Permanent, TimingType::Permanent, // 0-2
							 TimingType::Delayed, TimingType::Delayed, TimingType::Delayed, TimingType::Delayed, TimingType::Delayed, // 3-7
							 TimingType::Permanent, TimingType::Permanent, TimingType::Duration, TimingType::Permanent }; // 8-11

static inline TimingType DelayType(ieWord timingmode)
{
	if (timingmode >= MAX_TIMING_MODE) return TimingType::Invalid;
	return fx_prepared[timingmode];
}

//which effects are removable
static const bool fx_removable[MAX_TIMING_MODE] = { true, true, false, true, true, false, true, true, false, false, true, true };

static inline bool IsRemovable(ieWord timingmode)
{
	if (timingmode >= MAX_TIMING_MODE) return true;
	return fx_removable[timingmode];
}

//change the timing method after the effect triggered
static const ieByte fx_triggered[MAX_TIMING_MODE] = { FX_DURATION_JUST_EXPIRED, FX_DURATION_INSTANT_PERMANENT, //0,1
						      FX_DURATION_INSTANT_WHILE_EQUIPPED, FX_DURATION_INSTANT_LIMITED, //2,3
						      FX_DURATION_INSTANT_PERMANENT, FX_DURATION_PERMANENT_UNSAVED, //4,5
						      FX_DURATION_INSTANT_LIMITED, FX_DURATION_JUST_EXPIRED, FX_DURATION_PERMANENT_UNSAVED, //6,8
						      FX_DURATION_INSTANT_PERMANENT_AFTER_BONUSES, FX_DURATION_JUST_EXPIRED, //9,10
						      FX_DURATION_JUST_EXPIRED }; //11

static inline ieByte TriggeredEffect(ieByte timingmode)
{
	if (timingmode >= MAX_TIMING_MODE) return false;
	return fx_triggered[timingmode];
}

std::unique_ptr<Effect> EffectQueue::CreateEffect(ieDword opcode, ieDword param1, ieDword param2, ieWord timing)
{
	if (opcode == 0xffffffff) {
		return nullptr;
	}
	auto fx = std::make_unique<Effect>();

	fx->Target = FX_TARGET_SELF;
	fx->Opcode = opcode;
	fx->ProbabilityRangeMax = 100;
	fx->Parameter1 = param1;
	fx->Parameter2 = param2;
	fx->TimingMode = timing;
	fx->Pos.Invalidate();
	return fx;
}

//return the count of effects with matching parameters
//useful for effects where there is no separate stat to see
ieDword EffectQueue::CountEffects(EffectRef& effectReference, ieDword param1, ieDword param2, const ResRef& resource, const ResRef& source) const
{
	if (effectReference.Name[0]) {
		Globals::ResolveEffectRef(effectReference);
		if (effectReference.opcode < 0) {
			return 0;
		}
	}
	return CountEffects(effectReference.opcode, param1, param2, resource, source);
}

//Change the location of an existing effect
//this is used when some external code needs to adjust the effect's location
//used when the gui sets the effect's final target
void EffectQueue::ModifyEffectPoint(EffectRef& effectReference, ieDword x, ieDword y)
{
	Globals::ResolveEffectRef(effectReference);
	if (effectReference.opcode < 0) {
		return;
	}
	ModifyEffectPoint(effectReference.opcode, x, y);
}

void EffectQueue::ModifyAllEffectSources(const Point& source)
{
	for (auto& fx : effects) {
		fx.Source = source;
	}
}

std::unique_ptr<Effect> EffectQueue::CreateEffect(EffectRef& effectReference, ieDword param1, ieDword param2, ieWord timing)
{
	Globals::ResolveEffectRef(effectReference);
	if (effectReference.opcode < 0) {
		return nullptr;
	}
	return CreateEffect(effectReference.opcode, param1, param2, timing);
}

//create a new effect with most of the characteristics of the old effect
//only opcode and parameters are changed
//This is used mostly inside effects, when an effect needs to spawn
//other effects with the same coordinates, source, duration, etc.
std::unique_ptr<Effect> EffectQueue::CreateEffectCopy(const Effect* oldfx, ieDword opcode, ieDword param1, ieDword param2)
{
	if (opcode == 0xffffffff) {
		return nullptr;
	}
	auto fx = std::make_unique<Effect>(*oldfx);
	fx->Opcode = opcode;
	fx->Parameter1 = param1;
	fx->Parameter2 = param2;
	return fx;
}

std::unique_ptr<Effect> EffectQueue::CreateEffectCopy(const Effect* oldfx, EffectRef& effectReference, ieDword param1, ieDword param2)
{
	Globals::ResolveEffectRef(effectReference);
	if (effectReference.opcode < 0) {
		return nullptr;
	}
	return CreateEffectCopy(oldfx, effectReference.opcode, param1, param2);
}

std::unique_ptr<Effect> EffectQueue::CreateUnsummonEffect(const Effect* fx)
{
	if ((fx->TimingMode & 0xff) != FX_DURATION_INSTANT_LIMITED) {
		return nullptr;
	}

	auto newfx = CreateEffectCopy(fx, fx_unsummon_creature_ref, 0, 0);
	newfx->TimingMode = FX_DURATION_DELAY_PERMANENT;
	newfx->Target = FX_TARGET_PRESET;
	newfx->Resource = newfx->Resource3.IsEmpty() ? "SPGFLSH1" : newfx->Resource3;
	if (fx->TimingMode == FX_DURATION_ABSOLUTE) {
		// unprepare duration
		newfx->Duration = (newfx->Duration - core->GetGame()->GameTime) / core->Time.defaultTicksPerSec;
	}
	return newfx;
}

void EffectQueue::AddEffect(std::unique_ptr<Effect> fx, bool insert)
{
	if (insert) {
		effects.push_front(*fx);
	} else {
		effects.push_back(*fx);
	}
}

//This method can remove an effect described by a pointer to it, or
//an exact matching effect
bool EffectQueue::RemoveEffect(const Effect* fx)
{
	for (auto f = effects.begin(); f != effects.end(); ++f) {
		if (*fx == *f) {
			effects.erase(f);
			return true;
		}
	}
	return false;
}

//this is where we reapply all effects when loading a saved game
//The effects are already in the fxqueue of the target
//... but some require reinitialisation
void EffectQueue::ApplyAllEffects(Actor* target)
{
	const auto& Opcodes = Globals::Get().Opcodes;

	for (auto& fx : effects) {
		if (Opcodes[fx.Opcode].Flags & EFFECT_REINIT_ON_LOAD) {
			// pretend to be the first application (FirstApply==1)
			ApplyEffect(target, &fx, 1);
		} else {
			ApplyEffect(target, &fx, 0);
		}
	}
}

void EffectQueue::Cleanup()
{
	for (auto f = effects.begin(); f != effects.end();) {
		if (f->TimingMode == FX_DURATION_JUST_EXPIRED) {
			f = effects.erase(f);
		} else {
			++f;
		}
	}
}



//resisted effect based on level
static inline bool CheckLevel(const Actor* target, Effect* fx)
{
	const auto& Opcodes = Globals::Get().Opcodes;
	//skip non level based effects
	//check if an effect has no level based resistance, but instead the dice sizes/count
	//adjusts Parameter1 (like a damage causing effect)
	if (Opcodes[fx->Opcode].Flags & EFFECT_DICED) {
		//add the caster level to the dice count
		if (fx->IsVariable) {
			fx->DiceThrown += fx->CasterLevel;
		}
		fx->Parameter1 = DICE_ROLL((signed) fx->Parameter1);
		//this is a hack for PST style diced effects
		if (core->HasFeature(GFFlags::SAVE_FOR_HALF)) {
			if (!fx->Resource.IsEmpty() && !fx->Resource.BeginsWith("NEG")) {
				fx->IsSaveForHalfDamage = 1;
			}
		} else if ((fx->Parameter2 & 3) == 3) {
			fx->IsSaveForHalfDamage = 1;
		}
		return false;
	}
	//there is no level based resistance, but Parameter1 cannot be precalculated
	//these effects use the Dice fields in a special way
	// also makes no sense to attempt resistance checks on actorless effects (eg. fx_tint_screen hit this due to bad targeting set)
	if (Opcodes[fx->Opcode].Flags & (EFFECT_NO_LEVEL_CHECK | EFFECT_NO_ACTOR)) {
		return false;
	}

	if (!target || fx->Target == FX_TARGET_SELF) {
		return false;
	}

	ieDword level = target->GetXPLevel(true);
	//return true if resisted
	if ((signed) fx->MinAffectedLevel > 0 && (signed) level < (signed) fx->MinAffectedLevel) {
		return true;
	}

	if ((signed) fx->MaxAffectedLevel > 0 && (signed) level > (signed) fx->MaxAffectedLevel) {
		return true;
	}
	return false;
}

// roll for the effect probability, there is a high and a low threshold, the d100
//roll should hit in the middle
static inline bool CheckProbability(const Effect* fx)
{
	//random value is 0-99
	if (fx->RandomValue < fx->ProbabilityRangeMin || fx->RandomValue > fx->ProbabilityRangeMax) {
		return false;
	}
	return true;
}


//this is for whole spell immunity/bounce
static bool DecreaseEffect(Effect* fx)
{
	if (fx->Parameter1) {
		fx->Parameter1--;
		return true;
	}
	return false;
}





// this function is called two different ways
// when FirstApply is set, then the effect isn't stuck on the target
// this happens when a new effect comes in contact with the target.
// if the effect returns FX_DURATION_JUST_EXPIRED then it won't stick
// when first_apply is unset, the effect is already on the target
// this happens on load time too!
// returns FX_NOT_APPLIED if the process shouldn't be calling applyeffect anymore
// returns FX_ABORT if the whole spell this effect is in should be aborted
// it will disable all future effects of same source (only on first apply)


// looks for opcode with param2

#define MATCH_OPCODE() \
	if (fx.Opcode != opcode) { \
		continue; \
	}

// useful for: remove projectile type
#define MATCH_PROJECTILE() \
	if (fx.Projectile != projectile) { \
		continue; \
	}

static const bool fx_live[MAX_TIMING_MODE] = { true, true, true, false, false, false, false, false, true, true, true, false };
static inline bool IsLive(ieByte timingmode)
{
	if (timingmode >= MAX_TIMING_MODE) return false;
	return fx_live[timingmode];
}

#define MATCH_LIVE_FX() \
	if (!IsLive(fx.TimingMode)) { \
		continue; \
	}
#define MATCH_PARAM1() \
	if (fx.Parameter1 != param1) { \
		continue; \
	}
#define MATCH_PARAM2() \
	if (fx.Parameter2 != param2) { \
		continue; \
	}

//call this from an applied effect, after it returns, these effects
//will be killed along with it
void EffectQueue::RemoveAllEffects(ieDword opcode)
{
	for (auto& fx : effects) {
		MATCH_OPCODE()
		MATCH_LIVE_FX()

		fx.TimingMode = FX_DURATION_JUST_EXPIRED;
	}
}



//removes all equipping effects that match slotcode
bool EffectQueue::RemoveEquippingEffects(size_t slotCode)
{
	bool removed = false;
	for (auto& fx : effects) {
		if (!IsEquipped(fx.TimingMode)) continue;
		if (slotCode != 0xffffffff && fx.InventorySlot != (ieDwordSigned) slotCode) continue;

		fx.TimingMode = FX_DURATION_JUST_EXPIRED;
		RemoveBonusMemorizations(fx);
		removed = true;
	}
	return removed;
}

//removes all effects that match projectile
void EffectQueue::RemoveAllEffectsWithProjectile(ieDword projectile)
{
	for (auto& fx : effects) {
		MATCH_PROJECTILE()

		fx.TimingMode = FX_DURATION_JUST_EXPIRED;
	}
}


//remove effects belonging to a given spell, but only if they match timing method x
void EffectQueue::RemoveAllEffects(const ResRef& removed, ieByte timing)
{
	for (auto& fx : effects) {
		// if a sane timing mode is passed, use it as-is
		if (timing < MAX_TIMING_MODE) {
			if (fx.TimingMode != timing) continue;
		} else {
			// use timing as a mode parameter
			int mode = timing - MAX_TIMING_MODE;
			// equipping effects only
			// IsEquipped excludes too many to match ee's opcode 321
			if (mode == 1 && fx.TimingMode != FX_DURATION_INSTANT_WHILE_EQUIPPED) {
				continue;
			}

			// "timed" effects only
			if (mode == 2 && (fx.TimingMode == FX_DURATION_INSTANT_WHILE_EQUIPPED || fx.TimingMode == FX_DURATION_INSTANT_PERMANENT_AFTER_BONUSES)) {
				continue;
			}
			// mode 0 or anything else means remove all effects that match
		}

		if (removed != fx.SourceRef) {
			continue;
		}
		fx.TimingMode = FX_DURATION_JUST_EXPIRED;
	}
}

//this will modify effect reference
void EffectQueue::RemoveAllEffects(EffectRef& effectReference)
{
	Globals::ResolveEffectRef(effectReference);
	if (effectReference.opcode < 0) {
		return;
	}
	RemoveAllEffects(effectReference.opcode);
}

//Removes all effects with a matching resource field
void EffectQueue::RemoveAllEffectsWithResource(ieDword opcode, const ResRef& resource)
{
	for (auto& fx : effects) {
		MATCH_OPCODE()
		MATCH_LIVE_FX()
		if (fx.Resource != resource) {
			continue;
		}

		fx.TimingMode = FX_DURATION_JUST_EXPIRED;
	}
}

//this will modify effect reference
void EffectQueue::RemoveAllEffectsWithResource(EffectRef& effectReference, const ResRef& resource)
{
	Globals::ResolveEffectRef(effectReference);
	RemoveAllEffectsWithResource(effectReference.opcode, resource);
}

//This method could be used to remove stat modifiers that would lower a stat
//(works only if a higher stat means good for the target)
void EffectQueue::RemoveAllDetrimentalEffects(ieDword opcode, ieDword current)
{
	for (auto& fx : effects) {
		MATCH_OPCODE()
		MATCH_LIVE_FX()

		switch (fx.Parameter2) {
			case 0:
			case 3:
				if ((signed) fx.Parameter1 >= 0) continue;
				break;
			case 1:
			case 4:
				if ((signed) fx.Parameter1 >= (signed) current) continue;
				break;
			case 2:
			case 5:
				if ((signed) fx.Parameter1 >= 100) continue;
				break;
			default:
				break;
		}
		fx.TimingMode = FX_DURATION_JUST_EXPIRED;
	}
}

//this will modify effect reference
void EffectQueue::RemoveAllDetrimentalEffects(EffectRef& effectReference, ieDword current)
{
	Globals::ResolveEffectRef(effectReference);
	RemoveAllDetrimentalEffects(effectReference.opcode, current);
}

//Removes all effects with a matching param2
//param2 is usually an effect's subclass (quality) while param1 is more like quantity.
//So opcode+param2 usually pinpoints an effect better when not all effects of a given
//opcode need to be removed (see removal of portrait icon)
void EffectQueue::RemoveAllEffectsWithParam(ieDword opcode, ieDword param, bool param1)
{
	for (auto& fx : effects) {
		MATCH_OPCODE()
		MATCH_LIVE_FX()
		if (param1) {
			if (fx.Parameter1 != param) continue;
		} else {
			if (fx.Parameter2 != param) continue;
		}

		fx.TimingMode = FX_DURATION_JUST_EXPIRED;
	}
}

//this will modify effect reference
void EffectQueue::RemoveAllEffectsWithParam(EffectRef& effectReference, ieDword param2)
{
	Globals::ResolveEffectRef(effectReference);
	RemoveAllEffectsWithParam(effectReference.opcode, param2);
}

void EffectQueue::RemoveAllEffectsWithParam1(EffectRef& effectReference, ieDword param1)
{
	Globals::ResolveEffectRef(effectReference);
	RemoveAllEffectsWithParam(effectReference.opcode, param1, true);
}

//Removes all effects with a matching resource field
void EffectQueue::RemoveAllEffectsWithParamAndResource(ieDword opcode, ieDword param2, const ResRef& resource)
{
	for (auto& fx : effects) {
		MATCH_OPCODE()
		MATCH_LIVE_FX()
		MATCH_PARAM2()

		if (!resource.IsEmpty() && fx.Resource != resource) continue;

		fx.TimingMode = FX_DURATION_JUST_EXPIRED;
	}
}

//this will modify effect reference
void EffectQueue::RemoveAllEffectsWithParamAndResource(EffectRef& effectReference, ieDword param2, const ResRef& resource)
{
	Globals::ResolveEffectRef(effectReference);
	RemoveAllEffectsWithParamAndResource(effectReference.opcode, param2, resource);
}

//this function is called by FakeEffectExpiryCheck
//probably also called by rest
void EffectQueue::RemoveExpiredEffects(ieDword futuretime)
{
	ieDword GameTime = core->GetGame()->GameTime;
	// prevent overflows, since we pass the max futuretime for guaranteed expiry
	if (GameTime + futuretime < GameTime) {
		GameTime = 0xffffffff;
	} else {
		GameTime += futuretime;
	}

	for (auto& fx : effects) {
		//FIXME: how this method handles delayed effects???
		//it should remove them as well, i think
		if (DelayType(fx.TimingMode) != TimingType::Permanent && fx.Duration <= GameTime) {
			fx.TimingMode = FX_DURATION_JUST_EXPIRED;
		}
	}
}

//this effect will expire all effects that are not truly permanent
//which i call permanent after death (iesdp calls it permanent after bonuses)
void EffectQueue::RemoveAllNonPermanentEffects()
{
	for (auto& fx : effects) {
		if (IsRemovable(fx.TimingMode)) {
			fx.TimingMode = FX_DURATION_JUST_EXPIRED;
		}
	}
}


void EffectQueue::DispelEffects(const Effect* dispeller, ieDword level)
{
	for (auto& fx : effects) {
		if (&fx == dispeller) continue;

		// this should also ignore all equipping effects
		if (!(fx.Resistance & FX_CAN_DISPEL)) {
			continue;
		}

		if (!RollDispelChance(fx.CasterLevel, level)) continue;
		// finally dispel
		fx.TimingMode = FX_DURATION_JUST_EXPIRED;
	}
}

bool EffectQueue::RollDispelChance(ieDword casterLevel, ieDword level)
{
	// 50% base chance of success; always at least 1% chance of failure or success
	// positive level diff modifies the base chance by 5%, negative by -10%
	int diff = level - casterLevel;
	if (diff > 0) {
		diff *= 5;
	} else if (diff < 0) {
		diff *= 10;
	}
	diff += 50;

	int roll = core->Roll(1, 100, 0);
	if (roll == 1) return false;
	if (roll == 100 || roll < diff) return true;
	return false;
}

const Effect* EffectQueue::HasOpcode(ieDword opcode) const
{
	for (const auto& fx : effects) {
		MATCH_OPCODE()
		MATCH_LIVE_FX()

		return &fx;
	}
	return nullptr;
}

const Effect* EffectQueue::HasEffect(EffectRef& effectReference) const
{
	Globals::ResolveEffectRef(effectReference);
	if (effectReference.opcode < 0) {
		return nullptr;
	}
	return HasOpcode(effectReference.opcode);
}

Effect* EffectQueue::HasOpcode(ieDword opcode)
{
	for (auto& fx : effects) {
		MATCH_OPCODE()
		MATCH_LIVE_FX()

		return &fx;
	}
	return nullptr;
}

Effect* EffectQueue::HasEffect(EffectRef& effectReference)
{
	Globals::ResolveEffectRef(effectReference);
	if (effectReference.opcode < 0) {
		return nullptr;
	}
	return HasOpcode(effectReference.opcode);
}

const Effect* EffectQueue::HasOpcodeWithParam(ieDword opcode, ieDword param2) const
{
	for (auto& fx : effects) {
		MATCH_OPCODE()
		MATCH_LIVE_FX()
		MATCH_PARAM2()

		return &fx;
	}
	return nullptr;
}

//this will modify effect reference
const Effect* EffectQueue::HasEffectWithParam(EffectRef& effectReference, ieDword param2) const
{
	Globals::ResolveEffectRef(effectReference);
	if (effectReference.opcode < 0) {
		return nullptr;
	}
	return HasOpcodeWithParam(effectReference.opcode, param2);
}

//looks for opcode with pairs of parameters (useful for protection against creature, extra damage or extra thac0 against creature)
//generally an IDS targeting

const Effect* EffectQueue::HasOpcodeWithParamPair(ieDword opcode, ieDword param1, ieDword param2) const
{
	for (auto& fx : effects) {
		MATCH_OPCODE()
		MATCH_LIVE_FX()
		MATCH_PARAM2()
		//0 is always accepted as first parameter
		if (param1) {
			MATCH_PARAM1()
		}

		return &fx;
	}
	return nullptr;
}

//this will modify effect reference
const Effect* EffectQueue::HasEffectWithParamPair(EffectRef& effectReference, ieDword param1, ieDword param2) const
{
	Globals::ResolveEffectRef(effectReference);
	if (effectReference.opcode < 0) {
		return nullptr;
	}
	return HasOpcodeWithParamPair(effectReference.opcode, param1, param2);
}

//decreases all eligible effects at once!  returns false if all spent already
bool EffectQueue::DecreaseParam1OfEffect(ieDword opcode, ieDword amount)
{
	bool found = false;
	for (auto& fx : effects) {
		MATCH_OPCODE()
		MATCH_LIVE_FX()
		ieDword& amount_left = fx.Parameter1;
		if (amount_left > amount) {
			amount_left -= amount;
			found = true;
		} else if (amount_left > 0) {
			amount_left = 0;
			found = true;
		}
	}
	return found;
}

bool EffectQueue::DecreaseParam1OfEffect(EffectRef& effectReference, ieDword amount)
{
	Globals::ResolveEffectRef(effectReference);
	if (effectReference.opcode < 0) {
		return false;
	}
	return DecreaseParam1OfEffect(effectReference.opcode, amount);
}

//this is only used for Cloak of Warding Overlay in PST
//returns the damage amount NOT soaked
int EffectQueue::DecreaseParam3OfEffect(ieDword opcode, ieDword amount, ieDword param2)
{
	for (auto& fx : effects) {
		MATCH_OPCODE()
		MATCH_LIVE_FX()
		MATCH_PARAM2()
		ieDword value = fx.Parameter3;
		if (value > amount) {
			value -= amount;
			amount = 0;
		} else {
			amount -= value;
			value = 0;
		}
		fx.Parameter3 = value;
		if (value) {
			return 0;
		}
	}
	return amount;
}

//this is only used for Cloak of Warding Overlay in PST
//returns the damage amount NOT soaked
int EffectQueue::DecreaseParam3OfEffect(EffectRef& effectReference, ieDword amount, ieDword param2)
{
	Globals::ResolveEffectRef(effectReference);
	if (effectReference.opcode < 0) {
		return amount;
	}
	return DecreaseParam3OfEffect(effectReference.opcode, amount, param2);
}

//this function does IDS targeting for effects (extra damage/thac0 against creature)
//faction/team may be useful for grouping creatures differently, without messing with existing general/specific values
static const int ids_stats[9] = { IE_FACTION, IE_TEAM, IE_EA, IE_GENERAL, IE_RACE, IE_CLASS, IE_SPECIFIC, IE_SEX, IE_ALIGNMENT };

//0,1 and 9 are only in GemRB
int EffectQueue::BonusAgainstCreature(ieDword opcode, const Actor* actor) const
{
	ieDword sum = 0;
	for (const auto& fx : effects) {
		MATCH_OPCODE()
		MATCH_LIVE_FX()
		if (fx.Parameter1) {
			ieDword param1;
			ieDword ids = fx.Parameter2;
			switch (ids) {
				case 0:
				case 1:
				case 2:
				case 3:
				case 4:
				case 6:
				case 7:
				case 8:
					param1 = actor->GetStat(ids_stats[ids]);
					MATCH_PARAM1()
					break;
				case 5:
					param1 = actor->GetActiveClass();
					MATCH_PARAM1()
					break;
				case 9:
					//pseudo stat/classmask
					param1 = actor->GetClassMask() & fx.Parameter1;
					if (!param1) continue;
					break;
				default:
					break;
			}
		}
		ieDword val = fx.Parameter3;
		//we are really lucky with this, most of these boni are using +2 (including fiendslayer feat)
		//it would be much more inconvenient if we had to use v2 effect files
		if (!val) val = 2;
		sum += val;
	}
	return static_cast<int>(sum);
}

int EffectQueue::BonusAgainstCreature(EffectRef& effectReference, const Actor* actor) const
{
	Globals::ResolveEffectRef(effectReference);
	if (effectReference.opcode < 0) {
		return 0;
	}
	return BonusAgainstCreature(effectReference.opcode, actor);
}

int EffectQueue::BonusForParam2(ieDword opcode, ieDword param2) const
{
	int sum = 0;
	for (const auto& fx : effects) {
		MATCH_OPCODE()
		MATCH_LIVE_FX()
		MATCH_PARAM2()
		sum += fx.Parameter1;
	}
	return sum;
}

int EffectQueue::BonusForParam2(EffectRef& effectReference, ieDword param2) const
{
	Globals::ResolveEffectRef(effectReference);
	if (effectReference.opcode < 0) {
		return 0;
	}
	return BonusForParam2(effectReference.opcode, param2);
}

int EffectQueue::MaxParam1(ieDword opcode, bool positive) const
{
	int max = 0;
	ieDwordSigned param1 = 0;
	for (const auto& fx : effects) {
		MATCH_OPCODE()
		MATCH_LIVE_FX()

		param1 = signed(fx.Parameter1);
		if ((positive && param1 > max) || (!positive && param1 < max)) {
			max = param1;
		}
	}
	return max;
}

int EffectQueue::MaxParam1(EffectRef& effectReference, bool positive) const
{
	Globals::ResolveEffectRef(effectReference);
	if (effectReference.opcode < 0) {
		return 0;
	}
	return MaxParam1(effectReference.opcode, positive);
}

bool EffectQueue::WeaponImmunity(ieDword opcode, int enchantment, ieDword weapontype) const
{
	for (const auto& fx : effects) {
		MATCH_OPCODE()
		MATCH_LIVE_FX()

		int magic = (int) fx.Parameter1;
		ieDword mask = fx.Parameter3;
		ieDword value = fx.Parameter4;
		if (magic == 0 && enchantment) {
			continue;
		} else if (magic > 0 && enchantment > magic) {
			continue;
		}

		if ((weapontype & mask) != value) {
			continue;
		}
		return true;
	}
	return false;
}

bool EffectQueue::WeaponImmunity(int enchantment, ieDword weapontype) const
{
	Globals::ResolveEffectRef(fx_weapon_immunity_ref);
	if (fx_weapon_immunity_ref.opcode < 0) {
		return false;
	}
	return WeaponImmunity(fx_weapon_immunity_ref.opcode, enchantment, weapontype);
}


// figure out how much damage reduction applies for a given weapon enchantment and damage type
int EffectQueue::SumDamageReduction(EffectRef& effectReference, ieDword weaponEnchantment, int& total) const
{
	Globals::ResolveEffectRef(effectReference);
	ieDword opcode = effectReference.opcode;
	int remaining = 0;
	int count = 0;

	for (const auto& fx : effects) {
		MATCH_OPCODE()
		MATCH_LIVE_FX()

		count++;
		// add up if the effect has enough enchantment (or ignores it)
		if (!fx.Parameter2 || fx.Parameter2 > weaponEnchantment) {
			remaining += fx.Parameter1;
		}
		total += fx.Parameter1;
	}
	if (count) {
		return remaining;
	} else {
		return -1;
	}
}

//useful for immunity vs spell, can't use item, etc.
const Effect* EffectQueue::HasOpcodeWithResource(ieDword opcode, const ResRef& resource) const
{
	for (auto& fx : effects) {
		MATCH_OPCODE()
		MATCH_LIVE_FX()
		if (fx.Resource != resource) continue;

		return &fx;
	}
	return nullptr;
}

const Effect* EffectQueue::HasEffectWithResource(EffectRef& effectReference, const ResRef& resource) const
{
	Globals::ResolveEffectRef(effectReference);
	return HasOpcodeWithResource(effectReference.opcode, resource);
}

// for tobex bounce triggers
const Effect* EffectQueue::HasEffectWithPower(EffectRef& effectReference, ieDword power) const
{
	Globals::ResolveEffectRef(effectReference);
	return HasOpcodeWithPower(effectReference.opcode, power);
}

const Effect* EffectQueue::HasOpcodeWithPower(ieDword opcode, ieDword power) const
{
	for (const auto& fx : effects) {
		MATCH_OPCODE()
		MATCH_LIVE_FX()
		// NOTE: matching greater or equals!
		if (fx.Power < power) continue;

		return &fx;
	}
	return nullptr;
}

//returns the first effect with source 'Removed'
const Effect* EffectQueue::HasSource(const ResRef& removed) const
{
	for (const auto& fx : effects) {
		MATCH_LIVE_FX()
		if (removed != fx.SourceRef) {
			continue;
		}

		return &fx;
	}
	return nullptr;
}

//used in contingency/sequencer code (cannot have the same contingency twice)
const Effect* EffectQueue::HasOpcodeWithSource(ieDword opcode, const ResRef& removed, const Effect* sourceFx) const
{
	for (auto& fx : effects) {
		MATCH_OPCODE()
		MATCH_LIVE_FX()
		if (removed != fx.SourceRef) {
			continue;
		}
		if (sourceFx && sourceFx == &fx) {
			continue;
		}

		return &fx;
	}
	return nullptr;
}

const Effect* EffectQueue::HasEffectWithSource(EffectRef& effectReference, const ResRef& resource) const
{
	Globals::ResolveEffectRef(effectReference);
	return HasOpcodeWithSource(effectReference.opcode, resource);
}

bool EffectQueue::HasAnyDispellableEffect() const
{
	for (const Effect& fx : effects) {
		if (fx.Resistance & FX_CAN_DISPEL) {
			return true;
		}
	}
	return false;
}

std::string EffectQueue::dump(bool print) const
{
	std::string buffer("EFFECT QUEUE:\n");
	int i = 0;
	const auto& Opcodes = Globals::Get().Opcodes;
	for (const Effect& fx : effects) {
		if (fx.Opcode >= Globals::MAX_EFFECTS) {
			Log(LogLevel::Error, "EffectQueue", "Encountered opcode off the charts: {}! Report this immediately!", fx.Opcode);
			return buffer;
		}
		const auto& opcodeName = Opcodes[fx.Opcode].Name ? Opcodes[fx.Opcode].Name : "unknown opcode";
		AppendFormat(buffer, " {:2d}: 0x{:02x}: {} ({}, {}) S:{}\n", i++, fx.Opcode, opcodeName, fx.Parameter1, fx.Parameter2, fx.SourceRef);
	}
	if (print) Log(LogLevel::Debug, "EffectQueue", "{}", buffer);
	return buffer;
}


//iterate through saved effects
const Effect* EffectQueue::GetNextSavedEffect(queue_t::const_iterator& f) const
{
	ieDword gameTime = core->GetGame()->GameTime;
	while (f != effects.end()) {
		const Effect& effect = *f;
		f++;
		if (effect.Persistent(gameTime)) {
			return &effect;
		}
	}
	return nullptr;
}

const Effect* EffectQueue::GetNextEffect(queue_t::const_iterator& f) const
{
	if (f != effects.end()) return &(*f++);
	return nullptr;
}

Effect* EffectQueue::GetNextEffect(queue_t::iterator& f)
{
	if (f != effects.end()) return &(*f++);
	return nullptr;
}

ieDword EffectQueue::CountEffects(ieDword opcode, ieDword param1, ieDword param2, const ResRef& resource, const ResRef& source) const
{
	ieDword cnt = 0;

	for (const auto& fx : effects) {
		if (opcode != 0xffffffff)
			MATCH_OPCODE()
		if (param1 != 0xffffffff)
			MATCH_PARAM1()
		if (param2 != 0xffffffff)
			MATCH_PARAM2()
		if (!resource.IsEmpty() && fx.Resource != resource) continue;
		if (!source.IsEmpty() && fx.SourceRef != source) continue;
		cnt++;
	}
	return cnt;
}

unsigned int EffectQueue::GetEffectOrder(EffectRef& effectReference, const Effect* fx2) const
{
	ieDword cnt = 1;
	ieDword opcode = ResolveEffect(effectReference);

	for (const auto& fx : effects) {
		MATCH_OPCODE()
		MATCH_LIVE_FX()
		if (&fx == fx2) break;
		cnt++;
	}
	return cnt;
}

void EffectQueue::ModifyEffectPoint(ieDword opcode, ieDword x, ieDword y)
{
	for (auto& fx : effects) {
		MATCH_OPCODE()
		fx.Pos = Point(x, y);
		fx.Parameter3 = 0;
		return;
	}
}

//count effects that get saved
ieDword EffectQueue::GetSavedEffectsCount() const
{
	ieDword cnt = 0;
	ieDword gameTime = core->GetGame()->GameTime;

	for (const auto& fx : effects) {
		if (fx.Persistent(gameTime)) cnt++;
	}
	return cnt;
}

int EffectQueue::ResolveEffect(EffectRef& effectReference)
{
	Globals::ResolveEffectRef(effectReference);
	return effectReference.opcode;
}

// this check goes for the whole effect block, not individual effects
// But it takes the first effect of the block for the common fields


void EffectQueue::AffectAllInRange(const Map* map, const Point& pos, int idstype, int idsvalue,
				   unsigned int range, const Actor* except)
{
	int cnt = map->GetActorCount(true);
	while (cnt--) {
		Actor* actor = map->GetActor(cnt, true);
		if (except == actor) {
			continue;
		}
		//distance
		if (!WithinRange(actor, pos, range)) {
			continue;
		}
		//ids targeting
		if (!match_ids(actor, idstype, idsvalue)) {
			continue;
		}
		//line of sight
		if (!map->IsVisibleLOS(actor->SMPos, SearchmapPoint(pos))) {
			continue;
		}
		AddAllEffects(actor, actor->Pos);
	}
}

bool EffectQueue::OverrideTarget(const Effect* fx)
{
	if (!fx) return false;

	const auto& Opcodes = Globals::Get().Opcodes;
	return (Opcodes[fx->Opcode].Flags & EFFECT_PRESET_TARGET);
}


bool EffectQueue::IsTamingOpcode(ieDword opcode)
{
	const auto& opcodes = Globals::Get().Opcodes;
	return opcodes[opcode].Flags & EFFECT_TAMING;
}

// iwd got a weird targeting system
// the opcode parameters are:
//   * param1 - optional value used only rarely
//   * param2 - a specific condition mostly based on target's stats
//     this is partly superior, partly inferior to the bioware ids targeting:
//       * superior because it can handle other stats and conditions
//       * inferior because it is not so readily moddable
//   * stat is usually a stat, but for special conditions it is a
//     function code (>=0x100).
//     If value is -1, then GemRB will use Param1, otherwise it is
//     compared to the target's stat using the relation function.
// The relation function is exactly the same as the extended
// diffmode for gemrb. (Thus scripts can use the very same relation
// functions).
// The hardcoded conditions are simulated via the IWDIDSEntry
// structure.


}
