// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Port of GemRB core/GameScript/Actions.cpp, made by tools/port_script_unit.py; the
// definitions that need classes not ported yet are in deferred/Actions.cpp.txt.
#include "GSUtils.h"

#include "ScriptUnported.h"

#include "../Actor.h"
#include "../Container.h"
#include "../Door.h"
#include "../InfoPoint.h"
#include "../Game.h"
#include "../GameData.h"
#include "../Geometry.h"
#include "../Interface.h"
#include "../Map.h"
#include "../SClassID.h"
#include "../Tables.h"
#include "../TileMap.h"
#include "../ie_stats.h"


namespace ie {

//------------------------------------------------------------
// Action Functions
//-------------------------------------------------------------

void GameScript::SetExtendedNight(Scriptable* Sender, Holder<Action> parameters)
{
	Map* map = Sender->GetCurrentArea();
	if (parameters->int0Parameter) {
		map->AreaType |= AT_EXTENDED_NIGHT;
	} else {
		map->AreaType &= ~AT_EXTENDED_NIGHT;
	}
}

void GameScript::SetAreaRestFlag(Scriptable* Sender, Holder<Action> parameters)
{
	Map* map = Sender->GetCurrentArea();
	//sets the 'can rest other' bit
	if (parameters->int0Parameter) {
		map->AreaType |= AT_CAN_REST_INDOORS;
	} else {
		map->AreaType &= ~AT_CAN_REST_INDOORS;
	}
}

void GameScript::AddAreaFlag(Scriptable* Sender, Holder<Action> parameters)
{
	Map* map = Sender->GetCurrentArea();
	map->AreaFlags |= parameters->int0Parameter;
}

void GameScript::RemoveAreaFlag(Scriptable* Sender, Holder<Action> parameters)
{
	Map* map = Sender->GetCurrentArea();
	map->AreaFlags &= ~parameters->int0Parameter;
}

void GameScript::SetAreaFlags(Scriptable* Sender, Holder<Action> parameters)
{
	Map* map = Sender->GetCurrentArea();
	ieDword value = map->AreaFlags;
	HandleBitMod(value, parameters->int0Parameter, BitOp(parameters->int1Parameter));
	map->AreaFlags = value;
}

void GameScript::AddAreaType(Scriptable* Sender, Holder<Action> parameters)
{
	Map* map = Sender->GetCurrentArea();
	map->AreaType |= MapEnv(parameters->int0Parameter);
}

void GameScript::RemoveAreaType(Scriptable* Sender, Holder<Action> parameters)
{
	Map* map = Sender->GetCurrentArea();
	map->AreaType &= ~MapEnv(parameters->int0Parameter);
}

void GameScript::NoAction(Scriptable* /*Sender*/, Holder<Action> /*parameters*/)
{
	//thats all :)
}

void GameScript::SG(Scriptable* Sender, Holder<Action> parameters)
{
	SetVariable(Sender, parameters->string0Parameter, parameters->int0Parameter, "GLOBAL");
}

void GameScript::SetGlobal(Scriptable* Sender, Holder<Action> parameters)
{
	SetVariable(Sender, parameters->string0Parameter, parameters->int0Parameter);
}

void GameScript::SetGlobalRandom(Scriptable* Sender, Holder<Action> parameters)
{
	// in iwd2 all the calls but one (1, 6) are with 0, 1 — plain rolls would always give a 0
	// while SetGlobalRandomPlus supposedly rolls
	int max = parameters->int1Parameter - parameters->int0Parameter + 1;
	ieDword value = 0;
	if (parameters->int2Parameter) {
		value = core->Roll(parameters->int0Parameter, parameters->int1Parameter, parameters->int2Parameter);
	} else if (max > 0) {
		value = RandomNumValue % max + parameters->int0Parameter; // should be +1 instead?
	}
	SetVariable(Sender, parameters->string0Parameter, value, parameters->resref1Parameter);
}

void GameScript::StartTimer(Scriptable* Sender, Holder<Action> parameters)
{
	Sender->StartTimer(parameters->int0Parameter, parameters->int1Parameter);
}

void GameScript::StartRandomTimer(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword value = core->Roll(1, parameters->int2Parameter - parameters->int1Parameter, parameters->int2Parameter - 1);
	Sender->StartTimer(parameters->int0Parameter, value);
}

void GameScript::SetGlobalTimer(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword mytime;

	mytime = core->GetGame()->GameTime; //gametime (should increase it)
	SetVariable(Sender, parameters->string0Parameter,
		    parameters->int0Parameter * core->Time.defaultTicksPerSec + mytime);
}

void GameScript::SetGlobalTimerRandom(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword mytime;
	int random;

	//This works both ways in the original engine
	if (parameters->int1Parameter > parameters->int0Parameter) {
		random = parameters->int1Parameter - parameters->int0Parameter + 1;
		//random cannot be 0, its minimal value is 1
		random = RandomNumValue % random + parameters->int0Parameter;
	} else {
		random = parameters->int0Parameter - parameters->int1Parameter + 1;
		random = RandomNumValue % random + parameters->int1Parameter;
	}
	mytime = core->GetGame()->GameTime; //gametime (should increase it)
	SetVariable(Sender, parameters->string0Parameter, random * core->Time.defaultTicksPerSec + mytime);
}

void GameScript::SetGlobalTimerOnce(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword mytime = CheckVariable(Sender, parameters->string0Parameter);
	if (mytime != 0) {
		return;
	}
	mytime = core->GetGame()->GameTime; //gametime (should increase it)
	SetVariable(Sender, parameters->string0Parameter,
		    parameters->int0Parameter * core->Time.defaultTicksPerSec + mytime);
}

void GameScript::RealSetGlobalTimer(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword mytime = core->GetGame()->RealTime;

	SetVariable(Sender, parameters->string0Parameter,
		    parameters->int0Parameter * core->Time.defaultTicksPerSec + mytime);
}

// buggy in all engines, even ees, temporarily wiping other IDS
// fields and permanently resetting IE_GENERAL to 0
// Bubb's description:
// These actions add/remove the creature to/from an internal list that keeps track of
// all familiars. Being in this list enables a majority of the engine's special casing
// regarding familiars. The actions exist because changing EA directly doesn't update
// the "familiar" list. The engine adds a creature with EA=3 to the familiar list on
// unmarshal, but not automatically during gameplay.
// We don't need such a list, since we can just check EA.
void GameScript::AddFamiliar(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor || !actor->Persistent()) {
		return;
	}
	actor->SetBase(IE_EA, EA_FAMILIAR);
}

void GameScript::RemoveFamiliar(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	actor->SetBase(IE_EA, EA_NEUTRAL);
}

void GameScript::ChangeEnemyAlly(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* scr = Sender;
	if (parameters->objects[1]) {
		scr = GetScriptableFromObject(Sender, parameters);
	}
	Actor* actor = Scriptable::As<Actor>(scr);
	if (!actor) {
		return;
	}

	actor->SetBase(IE_EA, parameters->int0Parameter);
}

void GameScript::ChangeGeneral(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* scr = Sender;
	if (parameters->objects[1]) {
		scr = GetScriptableFromObject(Sender, parameters);
	}
	Actor* actor = Scriptable::As<Actor>(scr);
	if (!actor) {
		return;
	}

	actor->SetBase(IE_GENERAL, parameters->int0Parameter);
}

void GameScript::ChangeRace(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* scr = Sender;
	if (parameters->objects[1]) {
		scr = GetScriptableFromObject(Sender, parameters);
	}
	Actor* actor = Scriptable::As<Actor>(scr);
	if (!actor) {
		return;
	}

	actor->SetBase(IE_RACE, parameters->int0Parameter);
}

void GameScript::ChangeClass(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* scr = Sender;
	if (parameters->objects[1]) {
		scr = GetScriptableFromObject(Sender, parameters);
	}
	Actor* actor = Scriptable::As<Actor>(scr);
	if (!actor) {
		return;
	}

	actor->SetBase(IE_CLASS, parameters->int0Parameter);
}

void GameScript::SetNamelessClass(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	//same as Protagonist
	Actor* actor = core->GetGame()->GetPC(0, false);
	actor->SetBase(IE_CLASS, parameters->int0Parameter);
	// dump newly incompatible items; perhaps this should go into pcf_class
	actor->inventory.EnforceUsability();
}

void GameScript::SetNamelessDisguise(Scriptable* Sender, Holder<Action> parameters)
{
	SetVariable(Sender, "APPEARANCE", parameters->int0Parameter, "GLOBAL");
	core->SetEventFlag(EF_UPDATEANIM);
}

void GameScript::ChangeSpecifics(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* scr = Sender;
	if (parameters->objects[1]) {
		scr = GetScriptableFromObject(Sender, parameters);
	}
	Actor* actor = Scriptable::As<Actor>(scr);
	if (!actor) {
		return;
	}

	actor->SetBase(IE_SPECIFIC, parameters->int0Parameter);
}



void GameScript::ChangeStat(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* scr = Sender;
	if (parameters->objects[1]) {
		scr = GetScriptableFromObject(Sender, parameters);
	}
	Actor* actor = Scriptable::As<Actor>(scr);
	if (!actor) {
		return;
	}

	ieDword value = parameters->int1Parameter;
	if (parameters->flags & ACF_PRECOMPILED) {
		value = OverrideStatsIDS(value);
	}
	if (parameters->int2Parameter == 1) { // basically statmod.ids entries, but there's only two
		value += actor->GetBase(parameters->int0Parameter);
	}
	actor->SetBase(parameters->int0Parameter, value);
}

// gemrb extension
void GameScript::ChangeStatGlobal(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* scr = Sender;
	if (parameters->objects[1]) {
		scr = GetScriptableFromObject(Sender, parameters);
	}
	Actor* actor = Scriptable::As<Actor>(scr);
	if (!actor) {
		return;
	}
	ieDword value = CheckVariable(Sender, parameters->string0Parameter, parameters->string1Parameter);
	if (parameters->int1Parameter == 1) {
		value += actor->GetBase(parameters->int0Parameter);
	}
	actor->SetBase(parameters->int0Parameter, value);
}

void GameScript::ChangeGender(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* scr = Sender;
	if (parameters->objects[1]) {
		scr = GetScriptableFromObject(Sender, parameters);
	}
	Actor* actor = Scriptable::As<Actor>(scr);
	if (!actor) {
		return;
	}

	actor->SetBase(IE_SEX, parameters->int0Parameter);
}

void GameScript::ChangeAlignment(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* scr = Sender;
	if (parameters->objects[1]) {
		scr = GetScriptableFromObject(Sender, parameters);
	}
	Actor* actor = Scriptable::As<Actor>(scr);
	if (!actor) {
		return;
	}

	actor->SetBase(IE_ALIGNMENT, parameters->int0Parameter);
}

void GameScript::SetFaction(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* scr = Sender;
	if (parameters->objects[1]) {
		scr = GetScriptableFromObject(Sender, parameters);
	}
	Actor* actor = Scriptable::As<Actor>(scr);
	if (!actor) {
		return;
	}

	actor->SetBase(IE_FACTION, parameters->int0Parameter);
}

void GameScript::SetHP(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* scr = Sender;
	if (parameters->objects[1]) {
		scr = GetScriptableFromObject(Sender, parameters);
	}
	Actor* actor = Scriptable::As<Actor>(scr);
	if (!actor) {
		return;
	}

	actor->SetBase(IE_HITPOINTS, parameters->int0Parameter);
}

void GameScript::SetHPPercent(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* scr = Sender;
	if (parameters->objects[1]) {
		scr = GetScriptableFromObject(Sender, parameters);
	}
	Actor* actor = Scriptable::As<Actor>(scr);
	if (!actor) {
		return;
	}

	// 0 - adjust to max hp, 1 - adjust to current
	if (parameters->int1Parameter) {
		actor->NewBase(IE_HITPOINTS, parameters->int0Parameter, MOD_PERCENT);
	} else {
		actor->NewBase(IE_HITPOINTS, actor->GetStat(IE_MAXHITPOINTS) * parameters->int0Parameter / 100, MOD_ABSOLUTE);
	}
}

void GameScript::AddHP(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* scr = Sender;
	if (parameters->objects[1]) {
		scr = GetScriptableFromObject(Sender, parameters);
	}
	Actor* actor = Scriptable::As<Actor>(scr);
	if (!actor) {
		return;
	}

	actor->NewBase(IE_HITPOINTS, parameters->int0Parameter, MOD_ADDITIVE);
}

//this works on an object (pst)
//but can also work on actor itself (gemrb)
void GameScript::SetTeam(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* scr = Sender;
	if (parameters->objects[1]) {
		scr = GetScriptableFromObject(Sender, parameters);
	}
	Actor* actor = Scriptable::As<Actor>(scr);
	if (!actor) {
		return;
	}

	actor->SetBase(IE_TEAM, parameters->int0Parameter);
}

//this works on an object (gemrb)
//or on Myself if object isn't given (iwd2)
void GameScript::SetTeamBit(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* scr = Sender;
	if (parameters->objects[1]) {
		scr = GetScriptableFromObject(Sender, parameters);
	}
	Actor* actor = Scriptable::As<Actor>(scr);
	if (!actor) {
		return;
	}

	if (parameters->int1Parameter) {
		actor->SetBase(IE_TEAM, actor->GetStat(IE_TEAM) | parameters->int0Parameter);
	} else {
		actor->SetBase(IE_TEAM, actor->GetStat(IE_TEAM) & ~parameters->int0Parameter);
	}
}

void GameScript::TriggerActivation(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* ip = Sender;
	StringParam& name = parameters->string0Parameter;

	if (parameters->objects[1]) {
		ip = GetScriptableFromObject(Sender, parameters);
		if (ip) name = parameters->objects[1]->objectName;
	}
	if (!ip || (ip->Type != ST_TRIGGER && ip->Type != ST_TRAVEL && ip->Type != ST_PROXIMITY)) {
		Log(LogLevel::Warning, "Actions", "Script error: No Trigger Named \"{}\"", name);
		parameters->dump();
		return;
	}
	InfoPoint* trigger = static_cast<InfoPoint*>(ip);
	if (parameters->int0Parameter != 0) {
		trigger->Flags &= ~TRAP_DEACTIVATED;
		if (trigger->TrapResets()) {
			trigger->Trapped = 1;
			Sender->AddTrigger(TriggerEntry(trigger_reset, trigger->GetGlobalID()));
		}
	} else {
		trigger->Flags |= TRAP_DEACTIVATED;
	}
}




void GameScript::JumpToPoint(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	actor->SetPosition(parameters->pointParameter, true);

	const Actor* protagonist = core->GetGame()->GetPC(0, false);
	// original: all familiars have JumpToPoint() (to protagonist) inserted at the front of their action queue
	// it didn't check they were in the same area
	// we just do it instantly for simplicity
	if (actor == protagonist) {
		core->GetGame()->MoveFamiliars(actor->AreaName, actor->Pos, -1);
	}
}

void GameScript::JumpToPointInstant(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) {
		return;
	}
	actor->SetPosition(parameters->pointParameter, true);
}

/** instant jump to location saved in stats */
/** default subject is the current actor */
void GameScript::JumpToSavedLocation(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, std::move(parameters));
	if (!tar) {
		tar = Sender;
	}
	Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) {
		return;
	}
	Point p(actor->GetStat(IE_SAVEDXPOS), actor->GetStat(IE_SAVEDYPOS));
	actor->SetPosition(p, true);
	actor->SetOrientation(ClampToOrientation(actor->GetStat(IE_SAVEDFACE)), false);
}


void GameScript::TeleportParty(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	const Game* game = core->GetGame();
	game->MovePCs(parameters->resref0Parameter, parameters->pointParameter, parameters->int0Parameter);
	game->MoveFamiliars(parameters->resref0Parameter, parameters->pointParameter, parameters->int0Parameter);
}

//5 is the ToB value, but it might be useful to have multiple expansions
void GameScript::MoveToExpansion(Scriptable* Sender, Holder<Action> parameters)
{
	Game* game = core->GetGame();

	game->SetExpansion(parameters->int0Parameter);
	Sender->ReleaseCurrentAction();
}




















// StartCutScene("my_nifty_cut_scene") = StartCutSceneEx("my_nifty_cut_scene",FALSE)
void GameScript::StartCutScene(Scriptable* Sender, Holder<Action> parameters)
{
	auto gs = MakeHolder<GameScript>(parameters->resref0Parameter, Sender);
	gs->EvaluateAllBlocks(parameters->int0Parameter);
}

void GameScript::CutSceneID(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	// shouldn't get called
	Log(LogLevel::Debug, "GameScript", "CutSceneID was called by {}!", Sender->GetScriptName());
}

// can the cutscene be skipped by pressing ESC?
// use eg. SetAreaScript("cutskip2",OVERRIDE) to define a "failsafe" script
// to execute when the cutscene is interrupted
void GameScript::SetCutSceneBreakable(Scriptable* /*Sender*/, Holder<Action> /*parameters*/)
{
	Log(LogLevel::Error, "GameScript", "SetCutSceneBreakable is not implemented yet!");
	// TODO: ee, breakable = bool(parameters->int0Parameter)
}

static EffectRef fx_charm_ref = { "State:Charmed", -1 };

void GameScript::Enemy(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}

	actor->fxqueue.RemoveAllEffects(fx_charm_ref);
	actor->SetBase(IE_EA, EA_ENEMY);
}

void GameScript::Ally(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor || actor->GetBase(IE_EA) == EA_FAMILIAR) {
		return;
	}

	actor->fxqueue.RemoveAllEffects(fx_charm_ref);
	actor->SetBase(IE_EA, EA_ALLY);
}

/** GemRB extension: you can replace baldur.bcs */
void GameScript::ChangeAIScript(Scriptable* Sender, Holder<Action> parameters)
{
	if (parameters->int0Parameter >= MAX_SCRIPTS) {
		return;
	}
	//clearing the queue, and checking script level was intentionally removed
	Sender->SetScript(parameters->resref0Parameter, parameters->int0Parameter, false);
}

void GameScript::ForceAIScript(Scriptable* Sender, Holder<Action> parameters)
{
	if (parameters->int0Parameter >= MAX_SCRIPTS) {
		return;
	}
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) {
		return;
	}

	//clearing the queue, and checking script level was intentionally removed
	actor->SetScript(parameters->resref0Parameter, parameters->int0Parameter, false);
}

void GameScript::ResetPlayerAI(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, std::move(parameters));
	Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) return;

	auto partyAI = core->gamedata->LoadTable("partyai", true);
	if (!partyAI) return;
	ResRef defaultAI = partyAI->QueryField(actor->GetScriptName(), "AI_SCRIPT");
	// should we set 0 (SCR_OVERRIDE) instead, now it's the class slot?
	// ees don't use .bs any more, so the false is always good
	actor->SetScript(defaultAI, AI_SCRIPT_LEVEL, false);
}

// basically ChangeAIScript, but anyone can run it and it affects the area instead
void GameScript::SetAreaScript(Scriptable* Sender, Holder<Action> parameters)
{
	Map* map = Sender->GetCurrentArea();
	if (!map) return;
	map->SetScript(parameters->resref0Parameter, parameters->int0Parameter, false);
}

// see sndslot.ids for strref1 meanings
void GameScript::SetPlayerSound(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) {
		return;
	}
	if (parameters->int1Parameter >= 100) {
		Log(LogLevel::Warning, "GameScript", "Invalid index {} in SetPlayerSound.", parameters->int1Parameter);
		return;
	}

	actor->StrRefs[parameters->int1Parameter] = ieStrRef(parameters->int0Parameter);
}



//bg2 - variable
void GameScript::SaveLocation(Scriptable* Sender, Holder<Action> parameters)
{
	if (parameters->variable0Parameter.IsEmpty()) {
		parameters->variable0Parameter = "LOCALSsavedlocation";
	}
	SetPointVariable(Sender, parameters->string0Parameter, parameters->pointParameter);
}

//PST:has parameters, IWD2: no params
void GameScript::SetSavedLocation(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	//iwd2
	if (parameters->pointParameter.IsZero()) {
		actor->SetBase(IE_SAVEDXPOS, actor->Pos.x);
		actor->SetBase(IE_SAVEDYPOS, actor->Pos.y);
		actor->SetBase(IE_SAVEDFACE, actor->GetOrientation());
		return;
	}
	//pst
	actor->SetBase(IE_SAVEDXPOS, parameters->pointParameter.x);
	actor->SetBase(IE_SAVEDYPOS, parameters->pointParameter.y);
	actor->SetBase(IE_SAVEDFACE, parameters->int0Parameter);
}
//IWD2, sets the homepoint int0,int1,int2
void GameScript::SetSavedLocationPoint(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	actor->SetBase(IE_SAVEDXPOS, parameters->int0Parameter);
	actor->SetBase(IE_SAVEDYPOS, parameters->int1Parameter);
	actor->SetBase(IE_SAVEDFACE, parameters->int2Parameter);
}

// IWD2, sets the *homepoint* P — the iwd version of SetHomeLocation
// handle [-1.-1] specially, if needed; ar6200.bcs has interesting use
void GameScript::SetStartPos(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	actor->HomeLocation = parameters->pointParameter;
}

void GameScript::SaveObjectLocation(Scriptable* Sender, Holder<Action> parameters)
{
	const Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	if (!tar) {
		return;
	}
	if (parameters->variable0Parameter.IsEmpty()) {
		parameters->variable0Parameter = "LOCALSsavedlocation";
	}
	SetPointVariable(Sender, parameters->string0Parameter, tar->Pos);
}


void GameScript::WaitRandom(Scriptable* Sender, Holder<Action> parameters)
{
	if (!Sender->CurrentActionState) {
		int width = parameters->int1Parameter - parameters->int0Parameter;
		if (width < 2) {
			width = parameters->int0Parameter;
		} else {
			width = RAND(0, width - 1) + parameters->int0Parameter;
		}
		Sender->CurrentActionState = width * core->Time.defaultTicksPerSec;
	} else {
		Sender->CurrentActionState--;
	}

	if (!Sender->CurrentActionState) {
		Sender->ReleaseCurrentAction();
		return;
	}

	assert(Sender->CurrentActionState >= 0);
}

void GameScript::Wait(Scriptable* Sender, Holder<Action> parameters)
{
	if (!Sender->CurrentActionState) {
		Sender->CurrentActionState = parameters->int0Parameter * core->Time.defaultTicksPerSec;
	} else {
		Sender->CurrentActionState--;
	}

	if (!Sender->CurrentActionState) {
		Sender->ReleaseCurrentAction();
		return;
	}

	assert(Sender->CurrentActionState >= 0);
}

// negates effect of faster AI speed
void GameScript::WaitSync(Scriptable* Sender, Holder<Action> parameters)
{
	if (!Sender->CurrentActionState) {
		Sender->CurrentActionState = parameters->int0Parameter * core->Time.ticksPerSec;
	} else {
		Sender->CurrentActionState--;
	}

	if (!Sender->CurrentActionState) {
		Sender->ReleaseCurrentAction();
		return;
	}

	assert(Sender->CurrentActionState >= 0);
}

void GameScript::SmallWait(Scriptable* Sender, Holder<Action> parameters)
{
	if (!Sender->CurrentActionState) {
		Sender->CurrentActionState = parameters->int0Parameter;
	} else {
		Sender->CurrentActionState--;
	}

	if (!Sender->CurrentActionState) {
		Sender->ReleaseCurrentAction();
	}

	assert(Sender->CurrentActionState >= 0);
}

void GameScript::SmallWaitRandom(Scriptable* Sender, Holder<Action> parameters)
{
	if (!Sender->CurrentActionState) {
		int random = parameters->int1Parameter - parameters->int0Parameter;
		if (random < 1) {
			random = 1;
		}
		Sender->CurrentActionState = RAND(0, random - 1) + parameters->int0Parameter;
	} else {
		Sender->CurrentActionState--;
	}

	if (!Sender->CurrentActionState) {
		Sender->ReleaseCurrentAction();
	}

	assert(Sender->CurrentActionState >= 0);
}




void GameScript::AddWayPoint(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}

	actor->AddWayPoint(parameters->pointParameter);
	// this is marked as AF_BLOCKING (and indeed AddWayPoint causes moves),
	// but this probably needs more thought
	Sender->ReleaseCurrentAction();
}

void GameScript::MoveToPointNoRecticle(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}
	if (!actor->InMove() || actor->Destination != parameters->pointParameter) {
		actor->WalkTo(parameters->pointParameter, IF_NORETICLE);
	}
	if (!actor->InMove()) {
		// we should probably instead keep retrying until we reach dest
		actor->ClearPath();
		Sender->ReleaseCurrentAction();
	}
}

void GameScript::MoveToPointNoInterrupt(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}
	if (!actor->InMove() || actor->Destination != parameters->pointParameter) {
		actor->WalkTo(parameters->pointParameter, IF_NOINT);
	}
	// should we always force IF_NOINT here?
	if (!actor->InMove()) {
		// we should probably instead keep retrying until we reach dest
		actor->Interrupt();
		actor->ClearPath();
		Sender->ReleaseCurrentAction();
	}
}

void GameScript::RunToPointNoRecticle(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}
	if (!actor->InMove() || actor->Destination != parameters->pointParameter) {
		actor->SetOrientation(actor->Pos, parameters->pointParameter, false);
		actor->WalkTo(parameters->pointParameter, IF_NORETICLE | IF_RUNNING);
	}
	if (!actor->InMove()) {
		// we should probably instead keep retrying until we reach dest
		actor->ClearPath();
		Sender->ReleaseCurrentAction();
	}
}

void GameScript::RunToPoint(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}
	if (!actor->InMove() || actor->Destination != parameters->pointParameter) {
		actor->SetOrientation(actor->Pos, parameters->pointParameter, false);
		actor->WalkTo(parameters->pointParameter, IF_RUNNING);
	}
	if (!actor->InMove()) {
		// we should probably instead keep retrying until we reach dest
		actor->ClearPath();
		Sender->ReleaseCurrentAction();
	}
}

//movetopoint until timer is down or target reached
void GameScript::TimedMoveToPoint(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}
	if (parameters->int0Parameter <= 0) {
		if (actor->Pos != parameters->pointParameter) {
			actor->SetPosition(parameters->pointParameter, true);
		}
		Sender->ReleaseCurrentAction();
		return;
	}

	if (!actor->InMove() || actor->Destination != parameters->pointParameter) {
		actor->WalkTo(parameters->pointParameter, 0, parameters->int1Parameter);
	}

	//hopefully this hack will prevent lockups
	if (!actor->InMove()) {
		// we should probably instead keep retrying until we reach dest
		actor->ClearPath();
		Sender->ReleaseCurrentAction();
		return;
	}

	//repeat movement...
	if (parameters->int0Parameter > 0) {
		Holder<Action> newaction = ParamCopyNoOverride(std::move(parameters));
		newaction->int0Parameter--;
		actor->AddActionInFront(std::move(newaction));
		Sender->SetWait(1);
	}

	Sender->ReleaseCurrentAction();
}

void GameScript::MoveToPoint(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}

	// iwd2 is the only one with special handling:
	// -2 is used as HomeLocation; no other unusual values are used
	if (parameters->pointParameter.x < 0) {
		parameters->pointParameter = actor->HomeLocation;
	}

	// try the actual move, if we are not already moving there
	if (!actor->InMove() || actor->Destination != parameters->pointParameter) {
		actor->WalkTo(parameters->pointParameter, parameters->int0Parameter);
	}

	// give up if we can't move there (no path was found)
	if (!actor->InMove()) {
		// we should probably instead keep retrying until we reach dest
		actor->ClearPath();
		Sender->ReleaseCurrentAction();
	}
}

//bg2, jumps to saved location in variable
void GameScript::MoveToSavedLocation(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	if (!tar) {
		tar = Sender;
	}
	Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}

	Point p = CheckPointVariable(Sender, parameters->string0Parameter);
	actor->SetPosition(p, true);
	Sender->ReleaseCurrentAction();
}
/** iwd2 returntosavedlocation (with stats) */
/** pst returntosavedplace */
/** use Sender as default subject */
void GameScript::ReturnToSavedLocation(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, std::move(parameters), GA_NO_DEAD);
	if (!tar) {
		tar = Sender;
	}
	Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}
	Point p(actor->GetBase(IE_SAVEDXPOS), actor->GetBase(IE_SAVEDYPOS));
	if (p.IsZero()) {
		Sender->ReleaseCurrentAction();
		return;
	}
	if (!actor->InMove() || actor->Destination != p) {
		actor->WalkTo(p, 0);
	}
	if (!actor->InMove()) {
		// we should probably instead keep retrying until we reach dest
		actor->ClearPath();
		Sender->ReleaseCurrentAction();
	}
}

//PST
void GameScript::RunToSavedLocation(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, std::move(parameters), GA_NO_DEAD);
	if (!tar) {
		tar = Sender;
	}
	Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}
	Point p(actor->GetBase(IE_SAVEDXPOS), actor->GetBase(IE_SAVEDYPOS));
	// the stat above is not set by default as in iwds
	if (p.IsZero()) {
		p = actor->HomeLocation;
	}
	if (p.IsZero()) {
		Sender->ReleaseCurrentAction();
		return;
	}
	if (!actor->InMove() || actor->Destination != p) {
		actor->WalkTo(p, IF_RUNNING);
	}
	if (!actor->InMove()) {
		// we should probably instead keep retrying until we reach dest
		actor->ClearPath();
		Sender->ReleaseCurrentAction();
	}
}

//iwd2
void GameScript::ReturnToSavedLocationDelete(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, std::move(parameters), GA_NO_DEAD);
	if (!tar) {
		tar = Sender;
	}
	Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}
	Point p(actor->GetBase(IE_SAVEDXPOS), actor->GetBase(IE_SAVEDYPOS));
	actor->SetBase(IE_SAVEDXPOS, 0);
	actor->SetBase(IE_SAVEDYPOS, 0);
	if (p.IsZero()) {
		Sender->ReleaseCurrentAction();
		return;
	}
	if (!actor->InMove() || actor->Destination != p) {
		actor->WalkTo(p, 0);
	}
	//what else?
	if (!actor->InMove()) {
		// we should probably instead keep retrying until we reach dest
		actor->ClearPath();
		Sender->ReleaseCurrentAction();
	}
}

void GameScript::ReturnToStartLocation(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters, GA_NO_DEAD);
	if (!tar) {
		tar = Sender;
	}
	Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}
	Point p = actor->HomeLocation;
	if (p.IsZero()) {
		Sender->ReleaseCurrentAction();
		return;
	}
	if (!actor->InMove() || actor->Destination != p) {
		actor->WalkTo(p, 0, parameters->int0Parameter);
	}
	if (!actor->InMove()) {
		// we should probably instead keep retrying until we reach dest
		actor->ClearPath();
		Sender->ReleaseCurrentAction();
	}
}

void GameScript::TriggerWalkTo(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters, 0);
	if (!tar) {
		Sender->ReleaseCurrentAction();
		return;
	}
	MoveToObjectCore(Sender, std::move(parameters), 0, false);
	tar->AddTrigger(TriggerEntry(trigger_walkedtotrigger, Sender->GetGlobalID()));
}

void GameScript::MoveToObjectNoInterrupt(Scriptable* Sender, Holder<Action> parameters)
{
	MoveToObjectCore(Sender, std::move(parameters), IF_NOINT, false);
}

void GameScript::RunToObject(Scriptable* Sender, Holder<Action> parameters)
{
	MoveToObjectCore(Sender, std::move(parameters), IF_RUNNING, false);
}

void GameScript::MoveToObject(Scriptable* Sender, Holder<Action> parameters)
{
	MoveToObjectCore(Sender, std::move(parameters), 0, false);
}

void GameScript::MoveToObjectUntilSee(Scriptable* Sender, Holder<Action> parameters)
{
	MoveToObjectCore(Sender, std::move(parameters), 0, true);
}


void GameScript::StorePartyLocation(Scriptable* /*Sender*/, Holder<Action> /*parameters*/)
{
	Game* game = core->GetGame();
	for (int i = 0; i < game->GetPartySize(false); i++) {
		const Actor* act = game->GetPC(i, false);
		GAMLocationEntry* gle = game->GetSavedLocationEntry(i);
		if (act && gle) {
			gle->Pos = act->Pos;
			gle->AreaResRef = act->AreaName;
		}
	}
}



void GameScript::MoveToOffset(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}
	Point p = Sender->Pos + parameters->pointParameter;
	if (!actor->InMove() || actor->Destination != p) {
		actor->WalkTo(p, 0);
	}
	if (!actor->InMove()) {
		// we should probably instead keep retrying until we reach dest
		actor->ClearPath();
		Sender->ReleaseCurrentAction();
	}
}

void GameScript::RunAwayFrom(Scriptable* Sender, Holder<Action> parameters)
{
	RunAwayFromCore(Sender, std::move(parameters), RunAwayFlags::LeaveArea);
}

void GameScript::RunAwayFromNoLeaveArea(Scriptable* Sender, Holder<Action> parameters)
{
	RunAwayFromCore(Sender, std::move(parameters), 0);
}

void GameScript::RunAwayFromNoInterrupt(Scriptable* Sender, Holder<Action> parameters)
{
	RunAwayFromCore(Sender, std::move(parameters), RunAwayFlags::NoInterrupt | RunAwayFlags::LeaveArea);
}

void GameScript::RunAwayFromNoInterruptNoLeaveArea(Scriptable* Sender, Holder<Action> parameters)
{
	RunAwayFromCore(Sender, std::move(parameters), RunAwayFlags::NoInterrupt);
}

// gemrb extension
void GameScript::RunAwayFromPoint(Scriptable* Sender, Holder<Action> parameters)
{
	RunAwayFromCore(Sender, std::move(parameters), RunAwayFlags::LeaveArea | RunAwayFlags::UsePoint);
}





void GameScript::KillFloatMessage(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* target = GetScriptableFromObject(Sender, std::move(parameters));
	if (!target) {
		target = Sender;
	}
	// we could kill the whole overhead queue, but no need has been shown so far
	target->overHead.Display(false, 0);
}


static void FloatMessageAtPoint(Scriptable* Sender, const Point& pos, const ieStrRef& msgRef)
{
	Map* map = Sender->GetCurrentArea();
	if (!map) return;
	String msg = core->GetString(msgRef);
	map->overHead.SetText(std::move(msg));
	map->overHead.FixPos(pos);
}

// only used three times by cranium rats
void GameScript::FloatMessageFixed(Scriptable* Sender, Holder<Action> parameters)
{
	FloatMessageAtPoint(Sender, parameters->pointParameter, ieStrRef(parameters->int0Parameter));
}



void GameScript::DisplayStringHeadNoLog(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* target = GetScriptableFromObject(Sender, parameters);
	if (!target) return;

	String msg = core->GetString(ieStrRef(parameters->int0Parameter));
	target->overHead.SetText(std::move(msg));
}



void GameScript::ForceFacing(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}
	actor->SetOrientation(ClampToOrientation(parameters->int0Parameter), false);
}

/* A -1 means random facing? */
void GameScript::Face(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}
	if (parameters->int0Parameter == -1) {
		actor->SetOrientation(RandomOrientation(), false);
	} else {
		actor->SetOrientation(ClampToOrientation(parameters->int0Parameter), false);
	}
	if (core->InCutSceneMode() && actor->GetCurrentArea()) {
		// hack for soego cutscene visibility if hargrimm is told about his betrayal (1500cs14)
		// it's not correct, since he's only supposed to explore maybe 10 feet around him, while hargrimm none
		actor->GetCurrentArea()->ExploreMapChunk(actor->SMPos, 10, 1);
	}
	actor->SetWait(1);
	Sender->ReleaseCurrentAction(); // todo, blocking?
}

void GameScript::FaceObject(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}
	const Scriptable* target = GetScriptableFromObject(Sender, std::move(parameters));
	if (!target) {
		Sender->ReleaseCurrentAction();
		return;
	}
	actor->SetOrientation(actor->Pos, target->Pos, false);
	actor->SetWait(1);
	Sender->ReleaseCurrentAction(); // todo, blocking?
}

void GameScript::FaceSavedLocation(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* target = GetScriptableFromObject(Sender, parameters);
	Actor* actor = Scriptable::As<Actor>(target);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}
	if (parameters->variable0Parameter.IsEmpty()) {
		parameters->variable0Parameter = "LOCALSsavedlocation";
	}
	Point p = CheckPointVariable(target, parameters->string0Parameter);

	actor->SetOrientation(actor->Pos, p, false);
	actor->SetWait(1);
	Sender->ReleaseCurrentAction(); // todo, blocking?
}


//starts the current area music (songtype is in int0Parameter)
//PlayAreaSong will set the CombatCounter to 150 if
//it is battlemusic (the Counter will tick back to 0)
void GameScript::StartMusic(Scriptable* Sender, Holder<Action> parameters)
{
	//don't break on bad values
	if (parameters->int0Parameter >= 10) return;
	const Map* map = Sender->GetCurrentArea();
	if (!map) return;
	bool force, restart;

	// values from mflags.ids
	// in the originals it's only used with QUICK_FADE, otherwise we'd have a few todos here
	switch (parameters->int1Parameter) {
		case 1: //force switch
			force = true;
			restart = true;
			break;
		case 3: // QUICK_FADE
			//force switch, but wait for previous music to end gracefully
			force = false;
			restart = true;
			break;
		case 2: // play
		case 4: // SLOW_FADE
		default:
			force = false;
			restart = false;
			break;
	}
	map->PlayAreaSong(static_cast<AreaSong>(parameters->int0Parameter), restart, force);
}

void GameScript::StartCombatCounter(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	const Map* map = Sender->GetCurrentArea();
	if (!map) return;
	map->PlayAreaSong(AreaSong::Battle, true, true);
}

/*iwd2 can set an areasong slot*/
void GameScript::SetMusic(Scriptable* Sender, Holder<Action> parameters)
{
	// iwd2 allows setting all 10 slots (musics.ids), though there is no evidence they are used
	// int1Parameter is from music.ids or songlist.ids (ees)
	if (parameters->int0Parameter >= 10) return;
	Map* map = Sender->GetCurrentArea();
	if (!map) return;
	map->SongList[parameters->int0Parameter] = parameters->int1Parameter;
}


void GameScript::PlaySoundPoint(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	Log(LogLevel::Message, "Actions", "PlaySound({})", parameters->string0Parameter);
	core->GetAudioPlayback().Play(parameters->string0Parameter, AudioPreset::Spatial, SFXChannel::Actions, parameters->pointParameter);
}

void GameScript::PlaySoundNotRanged(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	Log(LogLevel::Message, "Actions", "PlaySound({})", parameters->string0Parameter);
	core->GetAudioPlayback().Play(parameters->string0Parameter, AudioPreset::ScreenAction, SFXChannel::Actions);
}

void GameScript::Continue(Scriptable* /*Sender*/, Holder<Action> /*parameters*/)
{
}






void GameScript::UnhideGUI(Scriptable* /*Sender*/, Holder<Action> /*parameters*/)
{
	Game* game = core->GetGame();
	game->SetControlStatus(CS_HIDEGUI, BitOp::NAND);
}

void GameScript::HideGUI(Scriptable* /*Sender*/, Holder<Action> /*parameters*/)
{
	Game* game = core->GetGame();
	game->SetControlStatus(CS_HIDEGUI, BitOp::OR);
}







void GameScript::ChangeTileState(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters, GA_NO_DEAD);
	Door* door = Scriptable::As<Door>(tar);
	if (!door) {
		return;
	}

	door->ToggleTiles(parameters->int0Parameter); // default is false for playsound
}

void GameScript::StaticStart(Scriptable* Sender, Holder<Action> parameters)
{
	AreaAnimation* anim = Sender->GetCurrentArea()->GetAnimation(parameters->objects[1]->objectNameVar);
	if (!anim) {
		Log(LogLevel::Warning, "Actions", "Script error: No Animation Named \"{}\"", parameters->objects[1]->objectName);
		return;
	}
	anim->animFlags &= ~Animation::Flags::Once;
}

void GameScript::StaticStop(Scriptable* Sender, Holder<Action> parameters)
{
	AreaAnimation* anim = Sender->GetCurrentArea()->GetAnimation(parameters->objects[1]->objectNameVar);
	if (!anim) {
		Log(LogLevel::Warning, "Actions", "Script error: No Animation Named \"{}\"", parameters->objects[1]->objectName);
		return;
	}
	anim->animFlags |= Animation::Flags::Once;
}

void GameScript::StaticPalette(Scriptable* Sender, Holder<Action> parameters)
{
	AreaAnimation* anim = Sender->GetCurrentArea()->GetAnimation(parameters->objects[1]->objectNameVar);
	if (!anim) {
		Log(LogLevel::Warning, "Actions", "Script error: No Animation Named \"{}\"", parameters->objects[1]->objectName);
		return;
	}
	anim->SetPalette(parameters->resref0Parameter);
}

//this is a special case of PlaySequence (with wait time, not for area anims)
void GameScript::PlaySequenceTimed(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar;
	if (parameters->objects[1]) {
		tar = GetScriptableFromObject(Sender, parameters);
	} else {
		tar = Sender;
	}
	Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) {
		return;
	}

	actor->SetStance(parameters->int0Parameter);
	int delay = parameters->int1Parameter;
	actor->SetWait(delay);
}

//waitanimation: waiting while animation of target is of a certain type
void GameScript::WaitAnimation(Scriptable* Sender, Holder<Action> parameters)
{
	const Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	if (!tar) {
		tar = Sender;
	}
	const Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) {
		return;
	}

	// HACK HACK: avoid too long waits due to buggy AI evaluation
	if (actor->GetStance() != parameters->int0Parameter || parameters->int1Parameter > (signed) core->Time.round_size) {
		Sender->ReleaseCurrentAction();
		return;
	}
	parameters->int1Parameter++;
}

// the spell target and attack target are different only in iwd2
void GameScript::SetMyTarget(Scriptable* Sender, Holder<Action> parameters)
{
	const Scriptable* tar = GetScriptableFromObject(Sender, std::move(parameters));
	if (!tar) {
		// we got called with Nothing to invalidate the target
		Sender->objects.MyTarget = 0;
		return;
	}
	Sender->objects.MyTarget = tar->GetGlobalID();
}



void GameScript::SetDialogue(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* target = Scriptable::As<Actor>(Sender);
	if (!target) {
		return;
	}
	target->SetDialog(parameters->resref0Parameter);
}

void GameScript::ChangeDialogue(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Actor* target = Scriptable::As<Actor>(tar);
	if (!target) {
		return;
	}
	target->SetDialog(parameters->resref0Parameter);
}











//this is an immediate action without checking Sender
void GameScript::DetectSecretDoor(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, std::move(parameters), GA_NO_DEAD);
	Door* door = Scriptable::As<Door>(tar);
	if (!door) {
		return;
	}

	if (door->Flags & DOOR_SECRET) {
		door->Flags |= DOOR_FOUND;
	}
}

//this is an immediate action without checking Sender
void GameScript::Lock(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, std::move(parameters));
	if (!tar) {
		return;
	}
	switch (tar->Type) {
		case ST_DOOR:
			static_cast<Door*>(tar)->SetDoorLocked(true, true);
			break;
		case ST_CONTAINER:
			static_cast<Container*>(tar)->SetContainerLocked(true);
			break;
		default:
			return;
	}
}

void GameScript::Unlock(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, std::move(parameters));
	if (!tar) {
		return;
	}
	switch (tar->Type) {
		case ST_DOOR:
			static_cast<Door*>(tar)->SetDoorLocked(false, true);
			break;
		case ST_CONTAINER:
			static_cast<Container*>(tar)->SetContainerLocked(false);
			break;
		default:
			return;
	}
}

void GameScript::SetDoorLocked(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Door* door = Scriptable::As<Door>(tar);
	if (!door) {
		return;
	}

	// two dialog states in pst (and nothing else) use "FALSE" (yes, quoted)
	// they're on a critical path so we have to handle this data bug ourselves
	if (parameters->int0Parameter == -1) {
		parameters->int0Parameter = 0;
	}
	door->SetDoorLocked(parameters->int0Parameter != 0, false);
}

void GameScript::SetDoorFlag(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Door* door = Scriptable::As<Door>(tar);
	if (!door) {
		return;
	}

	ieDword flag = parameters->int0Parameter;

	//these are special flags
	if (flag & DOOR_LOCKED) {
		flag &= ~DOOR_LOCKED;
		door->SetDoorLocked(parameters->int1Parameter != 0, false);
	}
	if (flag & DOOR_OPEN) {
		flag &= ~DOOR_OPEN;
		door->SetDoorOpen(parameters->int1Parameter != 0, false, 0);
	}
	// take care of iwd2 flag bit differences as in AREIMporter's FixIWD2DoorFlags
	// ... it matters for exactly 1 user from the original data (20ctord3.bcs)
	if (core->HasFeature(GFFlags::RULES_3ED) && flag == DOOR_KEY) { // requesting SEETHROUGH
		flag = DOOR_TRANSPARENT;
	}

	if (parameters->int1Parameter) {
		door->Flags |= flag;
	} else {
		door->Flags &= ~flag;
	}
	if (flag & DOOR_TRANSPARENT) {
		// SetDoorOpen takes care of this for DOOR_OPEN and DOOR_LOCKED doesn't matter
		door->UpdateDoor();
	}
}



void GameScript::OpenDoor(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, std::move(parameters));
	Door* door = Scriptable::As<Door>(tar);
	if (!door) {
		return;
	}
	int gid = Sender->GetGlobalID();
	// no idea if this is right, or whether OpenDoor/CloseDoor should allow opening
	// of all doors, or some doors, or whether it should still check for non-actors
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (actor) {
		actor->SetModal(Modal::None);
		if (!door->TryUnlock(actor)) {
			return;
		}
	}
	door->SetDoorOpen(true, false, gid, false);
	Sender->ReleaseCurrentAction();
}

void GameScript::CloseDoor(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, std::move(parameters));
	Door* door = Scriptable::As<Door>(tar);
	if (!door) {
		return;
	}
	// see comments in OpenDoor above
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (actor) {
		// clear modal state like in OpenDoor?
		if (!door->TryUnlock(actor)) {
			return;
		}
	}
	door->SetDoorOpen(false, false, 0);
	Sender->ReleaseCurrentAction();
}


void GameScript::ContainerEnable(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Container* cnt = Scriptable::As<Container>(tar);
	if (!cnt) {
		return;
	}

	if (parameters->int0Parameter) {
		cnt->Flags &= ~CONT_DISABLED;
	} else {
		cnt->Flags |= CONT_DISABLED;
	}
}















void GameScript::MakeGlobal(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* act = Scriptable::As<Actor>(Sender);
	if (!act) {
		return;
	}
	core->GetGame()->AddNPC(act);
}

// will replace a global creature that has the same scriptname as the sender
void GameScript::MakeGlobalOverride(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* act = Scriptable::As<Actor>(Sender);
	if (!act) {
		return;
	}

	Game* game = core->GetGame();
	bool alreadyGlobal = game->InStore(act) != -1;
	if (alreadyGlobal) return;

	// remove any previous global actor with the same script name first
	Actor* target = game->FindNPC(act->GetScriptName());
	if (target) {
		int slot = game->InStore(target);
		game->DelNPC(slot);
		target->SetPersistent(-1);
	}
	game->AddNPC(act);
}

// gemrb extension
void GameScript::UnMakeGlobal(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* act = Scriptable::As<Actor>(Sender);
	if (!act) {
		return;
	}
	int slot;
	slot = core->GetGame()->InStore(act);
	if (slot >= 0) {
		core->GetGame()->DelNPC(slot);
		act->SetPersistent(-1);
	}
}

//this apparently doesn't check the gold, thus could be used from non actors
void GameScript::GivePartyGoldGlobal(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword gold = CheckVariable(Sender, parameters->string0Parameter, parameters->string1Parameter);
	Actor* act = Scriptable::As<Actor>(Sender);
	if (act) {
		ieDword mygold = act->GetStat(IE_GOLD);
		if (mygold < gold) {
			gold = mygold;
		}
		//will get saved, not adjusted
		act->SetBase(IE_GOLD, act->GetBase(IE_GOLD) - gold);
	}
	core->GetGame()->AddGold(gold);
}

void GameScript::CreatePartyGold(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	core->GetGame()->AddGold(parameters->int0Parameter);
}

void GameScript::GivePartyGold(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword gold = (ieDword) parameters->int0Parameter;
	Actor* act = Scriptable::As<Actor>(Sender);
	if (act) {
		ieDword mygold = act->GetStat(IE_GOLD);
		if (mygold < gold) {
			gold = mygold;
		}
		//will get saved, not adjusted
		act->SetBase(IE_GOLD, act->GetBase(IE_GOLD) - gold);
	}
	core->GetGame()->AddGold(gold);
}

void GameScript::DestroyPartyGold(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	int gold = core->GetGame()->PartyGold;
	if (gold > parameters->int0Parameter) {
		gold = parameters->int0Parameter;
	}
	core->GetGame()->AddGold(-gold);
}

void GameScript::TakePartyGold(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword gold = core->GetGame()->PartyGold;
	if (gold > (ieDword) parameters->int0Parameter) {
		gold = (ieDword) parameters->int0Parameter;
	}
	core->GetGame()->AddGold((ieDword) - (int) gold);
	Actor* act = Scriptable::As<Actor>(Sender);
	// fixes PST limlim shop, partymembers don't receive the taken gold
	if (act && !act->InParty) {
		act->SetBase(IE_GOLD, act->GetBase(IE_GOLD) + gold);
	}
}

void GameScript::TakeObjectGoldGlobal(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) return;

	Actor::stat_t gold = actor->GetBase(IE_GOLD);
	actor->SetBase(IE_GOLD, 0);
	SetVariable(Sender, parameters->variable0Parameter, gold, parameters->resref1Parameter);
}

void GameScript::GiveObjectGoldGlobal(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) return;

	ieDword gold = CheckVariable(Sender, parameters->string0Parameter, parameters->resref1Parameter);
	actor->SetBase(IE_GOLD, actor->GetBase(IE_GOLD) + gold);
	// no need to nullify the var, it was done manually
}






//this needs moncrate.2da, but otherwise independent from GFFlags::CHALLENGERATING
void GameScript::AddExperiencePartyCR(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	core->GetGame()->ShareXP(parameters->int0Parameter, SX_DIVIDE | SX_CR);
}


// these two didn't work in the original (bg2, ee) and were unused
void GameScript::SetMoraleAI(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* act = Scriptable::As<Actor>(Sender);
	if (!act) {
		return;
	}
	act->SetBase(IE_MORALE, parameters->int0Parameter);
}

void GameScript::IncMoraleAI(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* act = Scriptable::As<Actor>(Sender);
	if (!act) {
		return;
	}
	act->SetBase(IE_MORALE, parameters->int0Parameter + act->GetBase(IE_MORALE));
}




// ee oddity
void GameScript::ResetMorale(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* act = Scriptable::As<Actor>(Sender);
	if (!act) return;

	act->SetBase(IE_MORALEBREAK, 1);
	if (parameters->int0Parameter) {
		act->SetBase(IE_MORALE, 0);
	} else {
		act->SetBase(IE_MORALE, 10);
	}
}

void GameScript::JoinParty(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* act = Scriptable::As<Actor>(Sender);
	if (!act) {
		return;
	}
	// make sure we're in the same area, otherwise Dynaheir joins when Minsc does
	// but she's in another area and needs to be rescued first!
	Game* game = core->GetGame();
	if (act->GetCurrentArea() != game->GetCurrentArea()) {
		return;
	}

	/* calling this, so it is simpler to change */
	/* i'm not sure this is required here at all */
	SetBeenInPartyFlags(Sender, parameters);
	act->SetBase(IE_EA, EA_PC);
	if (core->HasFeature(GFFlags::HAS_DPLAYER)) {
		/* we must reset various existing scripts */
		act->SetScript("DEFAULT", AI_SCRIPT_LEVEL, true);
		act->SetScript(ResRef(), SCR_RACE, true);
		act->SetScript(ResRef(), SCR_GENERAL, true);
		act->SetScript("DPLAYER2", SCR_DEFAULT, false);
	}
	auto pdtable = core->gamedata->LoadTable("pdialog");
	if (pdtable) {
		const ieVariable& scriptname = act->GetScriptName();
		ResRef resRef;
		//set dialog only if we got a row
		if (pdtable->GetRowIndex(scriptname) != TableMgr::npos) {
			if (game->Expansion == GAME_TOB) {
				resRef = pdtable->QueryField(scriptname, "25JOIN_DIALOG_FILE");
			} else {
				resRef = pdtable->QueryField(scriptname, "JOIN_DIALOG_FILE");
			}
			act->SetDialog(resRef);
		}
	}
	int flags = JP_JOIN;
	if (parameters->actionID > 19) { // ugly way to distinguish JoinPartyOverride
		flags |= JP_OVERRIDE;
	}
	game->JoinParty(act, flags);
}

void GameScript::LeaveParty(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* act = Scriptable::As<Actor>(Sender);
	if (!act) {
		return;
	}
	core->GetGame()->LeaveParty(act);
}

//HideCreature hides only the visuals of a creature
//(feet circle and avatar)
//the scripts of the creature are still running
// iwd2 stores this flag in the MC field (MC_ENABLED)
void GameScript::HideCreature(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) {
		return;
	}

	actor->SetBase(IE_AVATARREMOVAL, parameters->int0Parameter);
	Map* map = actor->GetCurrentArea();
	if (!map || !actor->BlocksSearchMap()) return;

	if (parameters->int0Parameter == 0) {
		// move feet lice away — it can happen we "spawned" on others
		// Map::BlockSearchMapFor() is not enough
		int flags = GA_NO_DEAD | GA_NO_LOS | GA_NO_UNSCHEDULED | GA_NO_SELF;
		const auto& neighbours = map->GetAllActorsInRadius(actor->Pos, flags, actor->circleSize, actor);
		for (auto& neighbour : neighbours) {
			neighbour->SetPosition(neighbour->Pos, true);
		}
	} else {
		map->ClearSearchMapFor(actor);
	}
}

//i have absolutely no idea why this is needed when we have HideCreature
void GameScript::ForceHide(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, std::move(parameters));
	if (!tar) {
		tar = Sender;
	}
	Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) {
		return;
	}
	actor->SetBase(IE_AVATARREMOVAL, 1);
}



//this is a blocking action, because we have to move to the Entry
void GameScript::LeaveAreaLUAEntry(Scriptable* Sender, Holder<Action> parameters)
{
	if (Sender->Type != ST_ACTOR) {
		Sender->ReleaseCurrentAction();
		return;
	}
	Game* game = core->GetGame();
	if (!parameters->resref1Parameter.IsEmpty()) {
		game->LoadMos = parameters->resref1Parameter;
	}
	Point p = GetEntryPoint(parameters->resref0Parameter, parameters->resref1Parameter);
	if (p.IsInvalid()) {
		Sender->ReleaseCurrentAction();
		return;
	}
	parameters->pointParameter = p;
	parameters->string1Parameter.Reset();
	LeaveAreaLUA(Sender, std::move(parameters));
	Sender->ReleaseCurrentAction();
}

//at this time it is unclear what the LeaveAreaLUAPanic* commands are used for
//since they are always followed by the non-panic version of the command in all
//games that use them (bg1 + bg2) we simply make them de-facto no-ops for now
// Taimon: in ToB these are used in multiplayer and do something different for
// the host than the external players
void GameScript::LeaveAreaLUAPanic(Scriptable* Sender, Holder<Action> parameters)
{
	if (Sender->Type != ST_ACTOR) {
		return;
	}
	if (!parameters->resref1Parameter.IsEmpty()) {
		core->GetGame()->LoadMos = parameters->resref1Parameter;
	}
}

void GameScript::LeaveAreaLUAPanicEntry(Scriptable* Sender, Holder<Action> parameters)
{
	LeaveAreaLUAPanic(Sender, std::move(parameters));
}

void GameScript::SetToken(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	//SetAt takes a newly created reference (no need of free/copy)
	String str = core->GetString(ieStrRef(parameters->int0Parameter));
	core->GetTokenDictionary()[parameters->variable0Parameter] = std::move(str);
}


//Assigns the target object's name (not scriptname) to the token
void GameScript::SetTokenObject(Scriptable* Sender, Holder<Action> parameters)
{
	const Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	const Actor* actor = Scriptable::As<const Actor>(tar);
	if (!actor) {
		return;
	}
	core->GetTokenDictionary()[parameters->variable0Parameter] =
		actor->GetShortName();
}

void GameScript::PlayDead(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}

	actor->CurrentActionInterruptible = false;
	if (!Sender->CurrentActionTicks && parameters->int0Parameter) {
		// set countdown on first run
		Sender->CurrentActionState = parameters->int0Parameter;
		actor->SetStance(IE_ANI_DIE);
	}
	if (Sender->CurrentActionState <= 0) {
		actor->SetStance(IE_ANI_GET_UP);
		Sender->ReleaseCurrentAction();
		return;
	}
	actor->CurrentActionState--;
}

void GameScript::PlayDeadInterruptible(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}

	if (!Sender->CurrentActionTicks && parameters->int0Parameter) {
		// set countdown on first run
		Sender->CurrentActionState = parameters->int0Parameter;
		actor->SetStance(IE_ANI_DIE);
	}
	if (Sender->CurrentActionState <= 0) {
		actor->SetStance(IE_ANI_GET_UP);
		Sender->ReleaseCurrentAction();
		return;
	}
	actor->CurrentActionState--;
}

/* this is not correct, see #92 */
void GameScript::Swing(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	actor->SetStance(IE_ANI_ATTACK);
	actor->SetWait(core->Time.defaultTicksPerSec * 2);
}

/* this is not correct, see #92 */
void GameScript::SwingOnce(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	actor->SetStance(IE_ANI_ATTACK);
	actor->SetWait(core->Time.defaultTicksPerSec);
}

void GameScript::Recoil(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	actor->SetStance(IE_ANI_DAMAGE);
	actor->SetWait(1);
}

void GameScript::AnkhegEmerge(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	if (actor->GetStance() != IE_ANI_EMERGE) {
		actor->SetStance(IE_ANI_EMERGE);
		actor->SetWait(1);
	}
}

void GameScript::AnkhegHide(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	if (actor->GetStance() != IE_ANI_HIDE) {
		actor->SetStance(IE_ANI_HIDE);
		actor->SetWait(1);
	}
}

void GameScript::GlobalSetGlobal(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword value = CheckVariable(Sender, parameters->string0Parameter);
	SetVariable(Sender, parameters->string1Parameter, value);
}

/* adding the second variable to the first, they must be GLOBAL */
void GameScript::AddGlobals(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword value1 = CheckVariable(Sender, parameters->string0Parameter, "GLOBAL");
	ieDword value2 = CheckVariable(Sender, parameters->string1Parameter, "GLOBAL");
	SetVariable(Sender, parameters->string0Parameter, value1 + value2, "GLOBAL");
}

/* adding the second variable to the first, they could be area or locals */
void GameScript::GlobalAddGlobal(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword value1 = CheckVariable(Sender,
				       parameters->string0Parameter);
	ieDword value2 = CheckVariable(Sender,
				       parameters->string1Parameter);
	SetVariable(Sender, parameters->string0Parameter, value1 + value2);
}

/* adding the number to the global, they could be area or locals */
void GameScript::IncrementGlobal(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword value = CheckVariable(Sender, parameters->string0Parameter);
	SetVariable(Sender, parameters->string0Parameter,
		    value + parameters->int0Parameter);
}

// adding the number to the global ONLY if the first global is zero
// only user: 0901tria.baf:    IncrementGlobalOnce("Evil_Trias_2","GLOBAL","Good","GLOBAL",-1)
void GameScript::IncrementGlobalOnce(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword value = CheckVariable(Sender, parameters->string0Parameter);
	if (value != 0) {
		return;
	}
	SetVariable(Sender, parameters->string0Parameter, 1);

	value = CheckVariable(Sender, parameters->string1Parameter);
	SetVariable(Sender, parameters->string1Parameter, ieDword(int(value) + parameters->int0Parameter));
}

void GameScript::GlobalSubGlobal(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword value1 = CheckVariable(Sender,
				       parameters->string0Parameter);
	ieDword value2 = CheckVariable(Sender,
				       parameters->string1Parameter);
	SetVariable(Sender, parameters->string0Parameter, value1 - value2);
}

void GameScript::GlobalAndGlobal(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword value1 = CheckVariable(Sender,
				       parameters->string0Parameter);
	ieDword value2 = CheckVariable(Sender,
				       parameters->string1Parameter);
	SetVariable(Sender, parameters->string0Parameter, value1 && value2);
}

void GameScript::GlobalOrGlobal(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword value1 = CheckVariable(Sender,
				       parameters->string0Parameter);
	ieDword value2 = CheckVariable(Sender,
				       parameters->string1Parameter);
	SetVariable(Sender, parameters->string0Parameter, value1 || value2);
}

void GameScript::GlobalBOrGlobal(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword value1 = CheckVariable(Sender,
				       parameters->string0Parameter);
	ieDword value2 = CheckVariable(Sender,
				       parameters->string1Parameter);
	SetVariable(Sender, parameters->string0Parameter, value1 | value2);
}

void GameScript::GlobalBAndGlobal(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword value1 = CheckVariable(Sender,
				       parameters->string0Parameter);
	ieDword value2 = CheckVariable(Sender,
				       parameters->string1Parameter);
	SetVariable(Sender, parameters->string0Parameter, value1 & value2);
}

void GameScript::GlobalXorGlobal(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword value1 = CheckVariable(Sender,
				       parameters->string0Parameter);
	ieDword value2 = CheckVariable(Sender,
				       parameters->string1Parameter);
	SetVariable(Sender, parameters->string0Parameter, value1 ^ value2);
}

void GameScript::GlobalBOr(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword value1 = CheckVariable(Sender,
				       parameters->string0Parameter);
	SetVariable(Sender, parameters->string0Parameter,
		    value1 | parameters->int0Parameter);
}

void GameScript::GlobalBAnd(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword value1 = CheckVariable(Sender,
				       parameters->string0Parameter);
	SetVariable(Sender, parameters->string0Parameter,
		    value1 & parameters->int0Parameter);
}

void GameScript::GlobalXor(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword value1 = CheckVariable(Sender,
				       parameters->string0Parameter);
	SetVariable(Sender, parameters->string0Parameter,
		    value1 ^ parameters->int0Parameter);
}

void GameScript::GlobalMax(Scriptable* Sender, Holder<Action> parameters)
{
	int value1 = CheckVariable(Sender, parameters->string0Parameter);
	if (value1 > parameters->int0Parameter) {
		SetVariable(Sender, parameters->string0Parameter, value1);
	}
}

void GameScript::GlobalMin(Scriptable* Sender, Holder<Action> parameters)
{
	int value1 = CheckVariable(Sender, parameters->string0Parameter);
	if (value1 < parameters->int0Parameter) {
		SetVariable(Sender, parameters->string0Parameter, value1);
	}
}

void GameScript::BitClear(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword value1 = CheckVariable(Sender,
				       parameters->string0Parameter);
	SetVariable(Sender, parameters->string0Parameter,
		    value1 & ~parameters->int0Parameter);
}

void GameScript::GlobalShL(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword value1 = CheckVariable(Sender,
				       parameters->string0Parameter);
	ieDword value2 = parameters->int0Parameter;
	if (value2 > 31) {
		value1 = 0;
	} else {
		value1 <<= value2;
	}
	SetVariable(Sender, parameters->string0Parameter, value1);
}

void GameScript::GlobalShR(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword value1 = CheckVariable(Sender,
				       parameters->string0Parameter);
	ieDword value2 = parameters->int0Parameter;
	if (value2 > 31) {
		value1 = 0;
	} else {
		value1 >>= value2;
	}
	SetVariable(Sender, parameters->string0Parameter, value1);
}

void GameScript::GlobalMaxGlobal(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword value1 = CheckVariable(Sender, parameters->string0Parameter);
	ieDword value2 = CheckVariable(Sender, parameters->string1Parameter);
	if (value1 < value2) {
		SetVariable(Sender, parameters->string0Parameter, value2);
	}
}

void GameScript::GlobalMinGlobal(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword value1 = CheckVariable(Sender, parameters->string0Parameter);
	ieDword value2 = CheckVariable(Sender, parameters->string1Parameter);
	if (value1 > value2) {
		SetVariable(Sender, parameters->string0Parameter, value2);
	}
}

void GameScript::GlobalShLGlobal(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword value1 = CheckVariable(Sender, parameters->string0Parameter);
	ieDword value2 = CheckVariable(Sender, parameters->string1Parameter);
	if (value2 > 31) {
		value1 = 0;
	} else {
		value1 <<= value2;
	}
	SetVariable(Sender, parameters->string0Parameter, value1);
}
void GameScript::GlobalShRGlobal(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword value1 = CheckVariable(Sender, parameters->string0Parameter);
	ieDword value2 = CheckVariable(Sender, parameters->string1Parameter);
	if (value2 > 31) {
		value1 = 0;
	} else {
		value1 >>= value2;
	}
	SetVariable(Sender, parameters->string0Parameter, value1);
}

void GameScript::ClearAllActions(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	const Map* map = Sender->GetCurrentArea();
	int i = map->GetActorCount(true);
	while (i--) {
		Actor* act = map->GetActor(i, true);
		if (act && act != Sender && act->ValidTarget(GA_NO_DEAD)) {
			act->Stop(3);
			act->SetModal(Modal::None);
		}
	}

	// bg2 also sometimes cleared baldur.bcs, while area scripts were left untouched
	const Map* area = Sender->GetCurrentArea();
	if (!area) return;
	if (Sender->Type != ST_GLOBAL && area->MasterArea) {
		// clear game script if area is a master area
		// clear game script if Sender is in master area
		core->GetGame()->Stop();
	}
}

// clear the queue, leaving the current action intact if it is non-interruptible
void GameScript::ClearActions(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = Sender;
	if (parameters->objects[1]) {
		tar = GetScriptableFromObject(Sender, parameters);
		if (!tar) {
			Log(LogLevel::Warning, "GameScript", "Couldn't find target for ClearActions!");
			parameters->objects[1]->dump();
			return;
		}
	}

	tar->Stop(3);

	if (tar->Type == ST_ACTOR) {
		Actor* actor = (Actor*) tar;
		actor->SetModal(Modal::None);
	}
}

void GameScript::SetNumTimesTalkedTo(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	actor->TalkCount = parameters->int0Parameter;
}


void GameScript::SetLeavePartyDialogFile(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* act = Scriptable::As<Actor>(Sender);
	if (!act) {
		return;
	}
	auto pdtable = core->gamedata->LoadTable("pdialog");
	if (!pdtable) return;

	const ieVariable& scriptname = act->GetScriptName();
	if (pdtable->GetRowIndex(scriptname) != TableMgr::npos) {
		ResRef resRef;

		if (core->GetGame()->Expansion == GAME_TOB) {
			resRef = pdtable->QueryField(scriptname, "25POST_DIALOG_FILE");
		} else {
			resRef = pdtable->QueryField(scriptname, "POST_DIALOG_FILE");
		}
		act->SetDialog(resRef);
	}
}


void GameScript::IncrementChapter(Scriptable* Sender, Holder<Action> parameters)
{
	core->GetGame()->IncrementChapter();
	TextScreen(Sender, std::move(parameters));
}

void GameScript::SetCriticalPathObject(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) {
		return;
	}

	if (parameters->int0Parameter) {
		actor->SetMCFlag(MC_PLOT_CRITICAL, BitOp::OR);
	} else {
		actor->SetMCFlag(MC_PLOT_CRITICAL, BitOp::NAND);
	}
}

void GameScript::SetBeenInPartyFlags(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	//it is bit 15 of the multi-class flags (confirmed)
	actor->SetMCFlag(MC_BEENINPARTY, BitOp::OR);
}

/*iwd2 sets the high MC bits this way*/
void GameScript::SetCreatureAreaFlag(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	if (parameters->int1Parameter) {
		actor->SetMCFlag(parameters->int0Parameter, BitOp::OR);
	} else {
		actor->SetMCFlag(parameters->int0Parameter, BitOp::NAND);
	}
}


void GameScript::BitGlobal(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword value = CheckVariable(Sender, parameters->string0Parameter);
	HandleBitMod(value, parameters->int0Parameter, BitOp(parameters->int1Parameter));
	SetVariable(Sender, parameters->string0Parameter, value);
}

void GameScript::GlobalBitGlobal(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword value1 = CheckVariable(Sender, parameters->string0Parameter);
	ieDword value2 = CheckVariable(Sender, parameters->string1Parameter);
	HandleBitMod(value1, value2, BitOp(parameters->int1Parameter));
	SetVariable(Sender, parameters->string0Parameter, value1);
}

void GameScript::SetVisualRange(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	int range = parameters->int0Parameter;
	// 0 means reset back to normal
	if (range == 0) {
		range = Scriptable::VOODOO_VISUAL_RANGE;
	}

	actor->SetBase(IE_VISUALRANGE, range);
	if (actor->GetStat(IE_EA) < EA_EVILCUTOFF) {
		actor->SetBase(IE_EXPLORE, 1);
	}
	// just in case, ensuring the update happens already this tick
	// (in iwd2 script use it's not blocking, just in dialog)
	Map* map = Sender->GetCurrentArea();
	if (map) map->UpdateFog();
}

void GameScript::MakeUnselectable(Scriptable* Sender, Holder<Action> parameters)
{
	Sender->UnselectableTimer = parameters->int0Parameter * core->Time.defaultTicksPerSec;
	// hidden EE mode option, not enabled by shipped action.ids
	Sender->UnselectableType = parameters->int1Parameter;

	//update color
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	if (parameters->int0Parameter) {
		// flags may be wrong
		core->GetGame()->SelectActor(actor, false, SELECT_QUIET);
	}

	actor->SetCircleSize();
}

void GameScript::Debug(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	SetDebugMode(DebugMode(parameters->int0Parameter));
	Log(LogLevel::Warning, "GameScript", "DEBUG: {}", parameters->string0Parameter);
}

void GameScript::IncrementProficiency(Scriptable* Sender, Holder<Action> parameters)
{
	unsigned int idx = parameters->int0Parameter;
	if (idx > 31) {
		return;
	}
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Actor* target = Scriptable::As<Actor>(tar);
	if (!target) {
		return;
	}
	//start of the proficiency stats
	target->NewBase(IE_PROFICIENCYBASTARDSWORD + idx, parameters->int1Parameter, MOD_ADDITIVE);
}

void GameScript::IncrementExtraProficiency(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Actor* target = Scriptable::As<Actor>(tar);
	if (!target) {
		return;
	}
	target->SetBase(IE_FREESLOTS, target->GetBase(IE_FREESLOTS) + parameters->int0Parameter);
}

//the third parameter is a GemRB extension
void GameScript::AddJournalEntry(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	core->GetGame()->AddJournalEntry(ieStrRef(parameters->int0Parameter), (JournalSection) parameters->int1Parameter, (ieByte) parameters->int2Parameter);
}

void GameScript::SetQuestDone(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	Game* game = core->GetGame();
	game->DeleteJournalEntry(ieStrRef(parameters->int0Parameter));
	game->AddJournalEntry(ieStrRef(parameters->int0Parameter), JournalSection::Solved, (ieByte) parameters->int2Parameter);
}

// gemrb extension
void GameScript::RemoveJournalEntry(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	core->GetGame()->DeleteJournalEntry(ieStrRef(parameters->int0Parameter));
}

void GameScript::SetInternal(Scriptable* Sender, Holder<Action> parameters)
{
	unsigned int idx = parameters->int0Parameter;
	if (idx > 15) {
		return;
	}
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Actor* target = Scriptable::As<Actor>(tar);
	if (!target) {
		return;
	}
	//start of the internal stats
	target->SetBase(IE_INTERNAL_0 + idx, parameters->int1Parameter);
}

void GameScript::IncInternal(Scriptable* Sender, Holder<Action> parameters)
{
	unsigned int idx = parameters->int0Parameter;
	if (idx > 15) {
		return;
	}
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Actor* target = Scriptable::As<Actor>(tar);
	if (!target) {
		return;
	}

	//start of the internal stats
	target->SetBase(IE_INTERNAL_0 + idx,
			target->GetBase(IE_INTERNAL_0 + idx) + parameters->int1Parameter);
}

static Inventory* GetInventory(Scriptable* owner)
{
	if (owner->Type == ST_ACTOR) {
		return &(static_cast<Actor*>(owner)->inventory);
	} else if (owner->Type == ST_CONTAINER) {
		return &(static_cast<Container*>(owner)->inventory);
	}
	return nullptr;
}

void GameScript::DestroyAllEquipment(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Inventory* inv = GetInventory(Sender);
	if (inv) {
		inv->DestroyItem("", 0, (ieDword) ~0); //destroy any and all
	}
}

void GameScript::DestroyItem(Scriptable* Sender, Holder<Action> parameters)
{
	Inventory* inv = GetInventory(Sender);
	if (inv) {
		inv->DestroyItem(parameters->resref0Parameter, 0, 1); //destroy one (even indestructible?)
	}
}


//negative destroygold creates gold
void GameScript::DestroyGold(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* act = Scriptable::As<Actor>(Sender);
	if (!act) {
		return;
	}
	int max = (int) act->GetStat(IE_GOLD);
	if (parameters->int0Parameter != 0 && max > parameters->int0Parameter) {
		max = parameters->int0Parameter;
	}
	act->SetBase(IE_GOLD, act->GetBase(IE_GOLD) - max);
}

void GameScript::DestroyPartyItem(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	const Game* game = core->GetGame();
	int i = game->GetPartySize(false);
	ieDword count;
	if (parameters->int0Parameter) {
		count = 0;
	} else {
		count = 1;
	}
	while (i--) {
		Inventory* inv = &(game->GetPC(i, false)->inventory);
		int res = inv->DestroyItem(parameters->resref0Parameter, 0, count);
		if ((count == 1) && res) {
			break;
		}
	}
}

/* this is a gemrb extension */
void GameScript::DestroyPartyItemNum(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	const Game* game = core->GetGame();
	int i = game->GetPartySize(false);
	ieDword count;
	count = parameters->int0Parameter;
	while (i--) {
		Inventory* inv = &(game->GetPC(i, false)->inventory);
		count -= inv->DestroyItem(parameters->resref0Parameter, 0, count);
		if (!count) {
			break;
		}
	}
}

void GameScript::SetApparentName(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Actor* target = Scriptable::As<Actor>(tar);
	if (!target) {
		return;
	}
	target->SetName(ieStrRef(parameters->int0Parameter), 1);
}

void GameScript::SetRegularName(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Actor* target = Scriptable::As<Actor>(tar);
	if (!target) {
		return;
	}
	target->SetName(ieStrRef(parameters->int0Parameter), 2);
}

// gemrb extension
void GameScript::UnloadArea(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	int map = core->GetGame()->FindMap(parameters->resref0Parameter);
	if (map >= 0) {
		core->GetGame()->DelMap(map, parameters->int0Parameter);
	}
}

static EffectRef fx_death_ref = { "Death", -1 };
void GameScript::Kill(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, std::move(parameters));
	Actor* target = Scriptable::As<Actor>(tar);
	if (!target) {
		return;
	}

	auto fx = EffectQueue::CreateEffect(fx_death_ref, 0, 0, FX_DURATION_INSTANT_PERMANENT);
	target->fxqueue.AddEffect(std::move(fx), false);
}


void GameScript::ReputationSet(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	core->GetGame()->SetReputation(parameters->int0Parameter * 10);
}

void GameScript::ReputationInc(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	Game* game = core->GetGame();
	game->SetReputation((int) game->Reputation + parameters->int0Parameter * 10);
}

void GameScript::FullHeal(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, std::move(parameters));
	Actor* scr = Scriptable::As<Actor>(tar);
	if (!scr) {
		return;
	}

	//0 means full healing
	//Heal() might contain curing of some conditions
	//if FullHeal doesn't do that, replace this with a SetBase
	//fullhealex might still be the curing action
	scr->Heal(0);
}

static EffectRef fx_disable_button_ref = { "DisableButton", -1 };


void GameScript::RegainPaladinHood(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* act = Scriptable::As<Actor>(Sender);
	if (!act) {
		return;
	}
	// prevent refalling on next rep update (the originals did the same)
	if (core->GetGame()->Reputation < 100) {
		core->GetGame()->SetReputation(100);
	}
	act->SetMCFlag(MC_FALLEN_PALADIN, BitOp::NAND);
	act->fxqueue.RemoveAllEffectsWithParam(fx_disable_button_ref, ACT_CAST);
	act->fxqueue.RemoveAllEffectsWithParam(fx_disable_button_ref, ACT_TURN);
	act->ApplyKit(false, Actor::GetClassID(ISPALADIN));
}

void GameScript::RegainRangerHood(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* act = Scriptable::As<Actor>(Sender);
	if (!act) {
		return;
	}
	// prevent refalling on next rep update (the originals did the same)
	if (core->GetGame()->Reputation < 100) {
		core->GetGame()->SetReputation(100);
	}
	act->SetMCFlag(MC_FALLEN_RANGER, BitOp::NAND);
	act->fxqueue.RemoveAllEffectsWithParam(fx_disable_button_ref, ACT_CAST);
	act->fxqueue.RemoveAllEffectsWithParam(fx_disable_button_ref, ACT_STEALTH);
	act->ApplyKit(false, Actor::GetClassID(ISRANGER));
}









// supports invitem.ids in ees
void GameScript::SetItemFlags(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar;
	if (parameters->objects[1]) {
		tar = GetScriptableFromObject(Sender, parameters);
	} else {
		tar = Sender;
	}
	if (!tar) return;

	const Inventory* myinv;
	switch (tar->Type) {
		case ST_ACTOR:
			myinv = &(static_cast<Actor*>(tar)->inventory);
			break;
		case ST_CONTAINER:
			myinv = &(static_cast<Container*>(tar)->inventory);
			break;
		default:
			return;
	}

	int slot = myinv->FindItem(parameters->resref0Parameter, 0);
	if (slot == -1) {
		Log(LogLevel::Error, "GameScript", "Item {} not found in inventory of {}", parameters->string0Parameter, tar->GetScriptName());
		return;
	}

	BitOp op = BitOp::NAND;
	if (parameters->int1Parameter) op = BitOp::OR;
	myinv->ChangeItemFlag(slot, parameters->int0Parameter, op);
}



//same as equipitem, but with additional slots parameter, and object to perform action
// XEquipItem("00Troll1",Myself,SLOT_RING_LEFT,TRUE)
void GameScript::XEquipItem(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) {
		return;
	}
	int slot = actor->inventory.FindItem(parameters->resref0Parameter, IE_INV_ITEM_UNDROPPABLE);
	if (slot < 0) {
		return;
	}

	int slot2 = parameters->int0Parameter;
	bool equip = parameters->int1Parameter;

	if (equip) {
		if (slot != slot2) {
			// swap them first, so we equip to the desired slot
			CREItem* si = actor->inventory.RemoveItem(slot);
			CREItem* si2 = actor->inventory.RemoveItem(slot2);
			if (actor->inventory.AddSlotItem(si, slot2) != ASI_SUCCESS) {
				// should never happen, since we just made room
				error("Actions", "XEquip: suddenly no slots left!");
			}
			if (si2) {
				actor->inventory.AddSlotItem(si2, slot);
			}
		}
		actor->inventory.EquipItem(slot2);
	} else {
		CREItem* si = actor->inventory.RemoveItem(slot);
		if (si && actor->inventory.AddSlotItem(si, SLOT_ONLYINVENTORY) == ASI_FAILED) {
			Map* map = Sender->GetCurrentArea();
			if (map) {
				//drop item at the feet of the character instead of destroying it
				map->AddItemToLocation(Sender->Pos, si);
			} else {
				delete si;
			}
		}
	}

	actor->ReinitQuickSlots();
}

//GemRB extension: if int1Parameter is nonzero, don't destroy existing items
void GameScript::FillSlot(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}

	//free up target slot
	int slot = parameters->int0Parameter;
	CREItem* tmp = actor->inventory.RemoveItem(slot);

	actor->inventory.TryEquipAll(slot);

	if (tmp) {
		if (!actor->inventory.IsSlotEmpty(slot)) {
			slot = SLOT_ONLYINVENTORY;
		}

		//reequip original item
		if (actor->inventory.AddSlotItem(tmp, slot) != ASI_SUCCESS) {
			delete tmp;
		}
	}
}

// iwd2 also has a flag for unequip (it collides with the original!)
// it's basically EquipItemEx(S:Object*,I:EquipUnEquip*) from the ees,
// with xequip.ids having 1 for equipping, 0 for unequipping
// luckily iwd2 always uses both params
void GameScript::EquipItem(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	int slot = actor->inventory.FindItem(parameters->resref0Parameter, IE_INV_ITEM_UNDROPPABLE);
	if (slot < 0) {
		return;
	}

	int slot2;
	bool zeroEquips = !core->HasFeature(GFFlags::RULES_3ED);
	if (parameters->int0Parameter == zeroEquips) {
		//unequip item, and move it to the inventory
		slot2 = SLOT_ONLYINVENTORY;
	} else {
		//equip item if possible
		slot2 = SLOT_AUTOEQUIP;
	}
	CREItem* si = actor->inventory.RemoveItem(slot);
	if (!si) {
		actor->ReinitQuickSlots();
		return;
	}

	// try the same slot first if it would be eligible
	if (slot2 == SLOT_AUTOEQUIP) {
		if (actor->inventory.AddSlotItem(si, slot) != ASI_FAILED) {
			actor->ReinitQuickSlots();
			return;
		}
	}

	if (actor->inventory.AddSlotItem(si, slot2) == ASI_FAILED) {
		Map* map = Sender->GetCurrentArea();
		if (map) {
			//drop item at the feet of the character instead of destroying it
			map->AddItemToLocation(Sender->Pos, si);
		} else {
			delete si;
		}
	}
	actor->ReinitQuickSlots();
}


void GameScript::DropInventory(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* scr = Scriptable::As<Actor>(Sender);
	if (!scr) {
		return;
	}

	scr->DropItem("", 0);
}

//this should work on containers!
//using the same code for DropInventoryEXExclude
void GameScript::DropInventoryEX(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	if (!tar) {
		return;
	}
	Inventory* inv = GetInventory(tar);
	if (!inv) return;

	int x = inv->GetSlotCount();
	Map* area = tar->GetCurrentArea();
	while (x--) {
		if (!parameters->resref0Parameter.IsEmpty()) {
			const ResRef& itemRef = inv->GetSlotItem(x)->ItemResRef;
			if (itemRef == parameters->resref0Parameter) {
				continue;
			}
		}
		inv->DropItemAtLocation(x, 0, area, tar->Pos);
	}
}








//bg2
void GameScript::SetRestEncounterProbabilityDay(Scriptable* Sender, Holder<Action> parameters)
{
	Map* map = Sender->GetCurrentArea();
	map->RestHeader.DayChance = (ieWord) parameters->int0Parameter;
}

void GameScript::SetRestEncounterProbabilityNight(Scriptable* Sender, Holder<Action> parameters)
{
	Map* map = Sender->GetCurrentArea();
	map->RestHeader.NightChance = (ieWord) parameters->int0Parameter;
}

//iwd
void GameScript::SetRestEncounterChance(Scriptable* Sender, Holder<Action> parameters)
{
	Map* map = Sender->GetCurrentArea();
	map->RestHeader.DayChance = (ieWord) parameters->int0Parameter;
	map->RestHeader.NightChance = (ieWord) parameters->int1Parameter;
}





void GameScript::StopMoving(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}

	actor->ClearPath();
}

void GameScript::ApplyDamage(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Actor* damagee = Scriptable::As<Actor>(tar);
	if (!damagee) {
		return;
	}
	Actor* damager = Scriptable::As<Actor>(Sender);
	if (!damager) {
		damager = damagee;
	}

	damagee->Damage(parameters->int0Parameter, parameters->int1Parameter >> 16, damager);
}

void GameScript::ApplyDamagePercent(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Actor* damagee = Scriptable::As<Actor>(tar);
	if (!damagee) {
		return;
	}
	Actor* damager = Scriptable::As<Actor>(Sender);
	if (!damager) {
		damager = damagee;
	}

	//this, if the percent is calculated from the current hp
	damagee->Damage((parameters->int0Parameter * damagee->Modified[IE_HITPOINTS]) / 100, parameters->int1Parameter >> 16, damager);
	//this, if the percent is calculated from the max hp
	//damagee->Damage(parameters->int0Parameter, parameters->int1Parameter >> 16, damager, MOD_PERCENT);
}

void GameScript::Damage(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* damager = Sender;
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Actor* damagee = Scriptable::As<Actor>(tar);
	if (!damagee) {
		return;
	}

	// bones.ids handling
	int diceNum = (parameters->int1Parameter >> 12) & 15;
	int diceSize = (parameters->int1Parameter >> 4) & 255;
	int diceAdd = parameters->int1Parameter & 15;
	int damage = 0;
	const Actor* damager2 = Scriptable::As<Actor>(Sender);

	if (damager2 && damager2 != damagee) {
		damage = damager2->LuckyRoll(diceNum, diceSize, diceAdd, LR_DAMAGELUCK, damagee);
	} else {
		damage = core->Roll(diceNum, diceSize, diceAdd);
	}
	int type = MOD_ADDITIVE;
	// delta.ids
	switch (parameters->int0Parameter) {
		case DM_LOWER: // lower
			break;
		case DM_RAISE: //raise
			damage = -damage;
			break;
		case DM_SET: //set
			type = MOD_ABSOLUTE;
			break;
		case 4: // GemRB extension
			type = MOD_PERCENT;
			break;
		// NOTE: forge.d has a bunch of calls missing a parameter, eg. Damage(Protagonist, 15)
		// it's unclear if it worked, but let's accommodate it
		default:
			damage = parameters->int0Parameter;
			break;
	}
	//damagetype seems to be always 0
	damagee->Damage(damage, 0, damager, type);
}

void GameScript::SetHomeLocation(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Actor* movable = Scriptable::As<Actor>(tar);
	if (!movable) {
		return;
	}

	movable->HomeLocation = parameters->pointParameter;
	//no movement should be started here, i think
}

void GameScript::SetMasterArea(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	core->GetGame()->SetMasterArea(parameters->resref0Parameter);
}

void GameScript::Berserk(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	const Actor* act = Scriptable::As<Actor>(Sender);
	if (!act) {
		return;
	}

	const Map* map = Sender->GetCurrentArea();
	if (!map) {
		return;
	}

	const Actor* target;
	if (!act->GetStat(IE_BERSERKSTAGE2) && RAND(0, 1)) {
		//anyone
		target = GetNearestEnemyOf(map, act, ORIGIN_SEES_ENEMY);
	} else {
		target = GetNearestOf(map, act, ORIGIN_SEES_ENEMY);
	}

	if (!target) {
		Sender->SetWait(6);
	} else {
		//generate attack action
		Holder<Action> newaction = GenerateActionDirect("NIDSpecial3()", target);
		if (newaction) {
			Sender->AddActionInFront(std::move(newaction));
		}
	}
	Sender->ReleaseCurrentAction();
}

void GameScript::Panic(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* act = Scriptable::As<Actor>(Sender);
	if (!act) {
		return;
	}
	act->Panic(nullptr, PanicMode::RandomWalk);
}






void GameScript::SendTrigger(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters, GA_NO_DEAD);
	if (!tar) {
		return;
	}
	tar->AddTrigger(TriggerEntry(trigger_trigger, parameters->int0Parameter));
}

void GameScript::Shout(Scriptable* Sender, Holder<Action> parameters)
{
	const Actor* actor = Scriptable::As<Actor>(Sender);
	// skip dead ones or the paladin ogres turn Garren hostile
	if (!actor || actor->GetStat(IE_STATE_ID) & STATE_DEAD) {
		return;
	}

	const Map* map = Sender->GetCurrentArea();
	map->Shout(actor, parameters->int0Parameter, false);
}

void GameScript::GlobalShout(Scriptable* Sender, Holder<Action> parameters)
{
	const Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor || actor->GetStat(IE_STATE_ID) & STATE_DEAD) {
		return;
	}

	const Map* map = Sender->GetCurrentArea();
	// true means global, unlimited, shout distance
	map->Shout(actor, parameters->int0Parameter, true);
}

void GameScript::Help(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	const Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}

	const Map* map = Sender->GetCurrentArea();
	map->Shout(actor, 0, false);
}

void GameScript::GiveOrder(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	if (tar) {
		tar->AddTrigger(TriggerEntry(trigger_receivedorder, Sender->GetGlobalID(), parameters->int0Parameter));
		tar->objects.LastCommander = Sender->GetGlobalID();
	}
}

// ees support mapnotes.ids
void GameScript::AddMapnote(Scriptable* Sender, Holder<Action> parameters)
{
	Map* map = Sender->GetCurrentArea();
	map->AddMapNote(parameters->pointParameter, parameters->int1Parameter, ieStrRef(parameters->int0Parameter));
}

void GameScript::RemoveMapnote(Scriptable* Sender, Holder<Action> parameters)
{
	Map* map = Sender->GetCurrentArea();
	map->RemoveMapNote(parameters->pointParameter);
}








// attack creatures with the same specific value as the target creature
void GameScript::GroupAttack(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* scr = GetScriptableFromObject(Sender, std::move(parameters), GA_NO_DEAD);
	if (!scr || scr->Type != ST_ACTOR) {
		return;
	}

	Actor* actor = Scriptable::As<Actor>(scr);
	int specific = actor->GetStat(IE_SPECIFIC);
	Sender->ReleaseCurrentAction(); // it's not an instant
	Holder<Action> attack = GenerateAction("Attack()");
	attack->objects[1]->objectFields[4] = specific;
	actor->AddActionInFront(std::move(attack));
}

void GameScript::Explore(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Sender->GetCurrentArea()->FillExplored(true);
}

void GameScript::UndoExplore(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Sender->GetCurrentArea()->FillExplored(false);
}

void GameScript::ExploreMapChunk(Scriptable* Sender, Holder<Action> parameters)
{
	Map* map = Sender->GetCurrentArea();
	/*
	There is a mode flag in int1Parameter, but i don't know what is it,
	ExploreMapChunk will reveal both visibility/explored map, but the
	visibility will fade in the next update cycle (which is quite frequent).
	The action is an instant, so it will only run once.
	*/
	map->ExploreMapChunk(SearchmapPoint(parameters->pointParameter), parameters->int1Parameter, 0);
}


//The integer parameter is a GemRB extension, if set to 1, the player
//gains experience for learning the spell
void GameScript::AddSpecialAbility(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}

	actor->LearnSpell(parameters->resref0Parameter, parameters->int0Parameter | LS_MEMO | LS_LEARN);
	core->SetEventFlag(EF_ACTION);
}

//actually this just depletes a spell, doesn't remove it from the book
//GemRB extension: the first/second int parameter can also make it removed
//from the spell memorization schedule (also from the spellbook)
void GameScript::RemoveSpell(Scriptable* Sender, Holder<Action> parameters)
{
	ResRef spellRes;
	int type;
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	if (!ResolveSpellName(spellRes, parameters)) {
		return;
	}

	if (!parameters->resref0Parameter.IsEmpty()) {
		//the spell resref is in the string parameter
		type = parameters->int0Parameter;
	} else {
		//the spell number is in the int0 parameter
		type = parameters->int1Parameter;
	}
	if (type == 2) {
		//remove spell from both book and memorization
		actor->spellbook.RemoveSpell(spellRes);
		return;
	}
	//type == 1 remove spell only from memorization
	//type == 0 original behaviour: deplete only
	actor->spellbook.UnmemorizeSpell(spellRes, !type, 2);
}

void GameScript::SetScriptName(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	if (!tar || tar->Type != ST_ACTOR) {
		return;
	}
	tar->SetScriptName(parameters->variable0Parameter);
}

//iwd2
//advance time with a constant
//This is in seconds according to IESDP
void GameScript::AdvanceTime(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	core->GetGame()->AdvanceTime(parameters->int0Parameter * core->Time.defaultTicksPerSec);
	core->GetGame()->ResetPartyCommentTimes();
}

// advance at the beginning of the specified hour (minus one tick? unsure)
// the parameter is HOURS (time.ids, 0 to 23)
// never advance a full day or more (in fact, duplicating this action does nothing)
void GameScript::DayNight(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	int delta = parameters->int0Parameter * core->Time.hour_size - core->GetGame()->GameTime % core->Time.day_size;
	if (delta < 0) {
		delta += core->Time.day_size;
	}
	core->GetGame()->AdvanceTime(delta, false);
}

// most games take no parameters: RestParty()
// pst style parameters: RestParty(I:SuggestedDream*,I:HP*,I:Renting*)
// - suggested dream: unused and always -1 in the original data
//   (compatibility: if suggested dream is 0, then area flags determine the 'movie')
// - hp: number of hps healed
// - renting: crashes pst, we simply ignore it
void GameScript::RestParty(Scriptable* Sender, Holder<Action> parameters)
{
	Game* game = core->GetGame();
	game->RestParty(RestChecks::NoCheck, parameters->int0Parameter, parameters->int1Parameter);
	Sender->ReleaseCurrentAction();
}

// similar to the pst variant of RestParty
// RestPartyEx(I:Gold*,I:HpBonus*,I:DisableMovie*Boolean)
void GameScript::RestPartyEx(Scriptable* Sender, Holder<Action> parameters)
{
	int dream = parameters->int2Parameter ? -1 : 0;
	if (parameters->int0Parameter) dream = 1; // force the "rest at inn" movie
	Game* game = core->GetGame();
	game->PartyGold -= parameters->int0Parameter;
	game->RestParty(RestChecks::NoCheck, dream, parameters->int1Parameter + 1);
	Sender->ReleaseCurrentAction();
}

//doesn't advance game time, just removes fatigue & refreshes spells of target
//this is a non-blocking action
static EffectRef fx_fatigue_ref = { "FatigueModifier", -1 };

void GameScript::Rest(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	actor->spellbook.ChargeAllSpells();
	actor->fxqueue.RemoveAllEffects(fx_fatigue_ref);
	actor->SetBase(IE_FATIGUE, 0);
}

//doesn't advance game time, just removes fatigue
void GameScript::RestNoSpells(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	actor->fxqueue.RemoveAllEffects(fx_fatigue_ref);
	actor->SetBase(IE_FATIGUE, 0);
}

//this most likely advances time and heals whole party
void GameScript::RestUntilHealed(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	core->GetGame()->RestParty(RestChecks::NoCheck, 0, 0);
	Sender->ReleaseCurrentAction();
}

//iwd2
//removes all delayed/duration/semi permanent effects (like a ctrl-r)
void GameScript::ClearPartyEffects(Scriptable* /*Sender*/, Holder<Action> /*parameters*/)
{
	const Game* game = core->GetGame();
	int i = game->GetPartySize(false);
	while (i--) {
		Actor* tar = game->GetPC(i, false);
		tar->fxqueue.RemoveExpiredEffects(0xffffffff);
	}
}

//iwd2 removes effects from a single sprite
void GameScript::ClearSpriteEffects(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, std::move(parameters));
	Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) {
		return;
	}
	actor->fxqueue.RemoveExpiredEffects(0xffffffff);
}

//IWD2 special, can mark only actors, hope it is enough
void GameScript::MarkObject(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	//unsure, could mark dead objects?
	const Scriptable* tar = GetScriptableFromObject(Sender, std::move(parameters), GA_NO_DEAD);
	if (!tar || tar->Type != ST_ACTOR) {
		return;
	}

	actor->objects.LastMarked = tar->GetGlobalID();
}


void GameScript::ForceMarkedSpell(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	actor->objects.LastMarkedSpell = parameters->int0Parameter;
}

void GameScript::SetMarkedSpell(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	if (parameters->int0Parameter) {
		if (actor->objects.LastMarkedSpell) {
			return;
		}
		if (!actor->spellbook.HaveSpell(parameters->int0Parameter, 0)) {
			return;
		}
	}

	actor->objects.LastMarkedSpell = parameters->int0Parameter;
}

void GameScript::SetDialogueRange(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	actor->SetBase(IE_DIALOGRANGE, parameters->int0Parameter);
}


void GameScript::SetArmourLevel(Scriptable* Sender, Holder<Action> parameters)
{
	const Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	if (!tar || tar->Type != ST_ACTOR) {
		return;
	}
	Actor* actor = static_cast<Actor*>(Sender);
	actor->SetBase(IE_ARMOR_TYPE, parameters->int0Parameter);
}

void GameScript::RandomWalk(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}
	actor->RandomWalk(true, false);
}

void GameScript::RandomRun(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}
	actor->RandomWalk(true, true);
}

void GameScript::RandomWalkContinuous(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor || !actor->GetCurrentArea()) {
		Sender->ReleaseCurrentAction();
		return;
	}

	// unlike other randomwalk actions, this one queues its payload, so it can get interrupted;
	// it just queues MoveToPoint and itself again
	// ... that's why we don't use Movable::RandomWalk
	Map* area = actor->GetCurrentArea();
	if (actor->BlocksSearchMap()) {
		area->ClearSearchMapFor(actor);
	}
	PathNode randomStep;
	const bool foundStep = area->RandomWalk(actor->Pos, actor->circleSize, std::max<int>(5, actor->maxWalkDistance), actor, randomStep);
	if (actor->BlocksSearchMap()) {
		area->BlockSearchMapFor(actor);
	}
	if (foundStep) {
		Holder<Action> moveAction = GenerateAction("MoveToPoint()");
		moveAction->pointParameter = randomStep.point;
		Holder<Action> randomWalk = GenerateAction("RandomWalkContinuous()");
		actor->AddActionInFront(std::move(randomWalk));
		actor->AddActionInFront(std::move(moveAction));
	}

	actor->ReleaseCurrentAction();
}

void GameScript::RandomFly(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}
	int x = RAND(0, 31);
	if (x < 10) {
		actor->SetOrientation(PrevOrientation(actor->GetOrientation()), false);
	} else if (x > 20) {
		actor->SetOrientation(NextOrientation(actor->GetOrientation()), false);
	}
	//fly in this direction for 20 steps
	actor->MoveLine(20, actor->GetOrientation());
}


//call the usecontainer action in target (not used)
void GameScript::ForceUseContainer(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, std::move(parameters));
	if (!tar || tar->Type != ST_ACTOR) {
		Sender->ReleaseCurrentAction(); //why blocking???
		return;
	}
	Holder<Action> newaction = GenerateAction("UseContainer()");
	tar->AddActionInFront(std::move(newaction));
	Sender->ReleaseCurrentAction(); //why blocking???
}

//these actions directly manipulate a game variable (as the original engine)
void GameScript::SetMazeEasier(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	int value = CheckVariable(Sender, "MAZEDIFFICULTY", "GLOBAL");
	if (value > 0) {
		SetVariable(Sender, "MAZEDIFFICULTY", value - 1, "GLOBAL");
	}
}

void GameScript::SetMazeHarder(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	int value = CheckVariable(Sender, "MAZEDIFFICULTY", "GLOBAL");
	if (value < 2) {
		SetVariable(Sender, "MAZEDIFFICULTY", value + 1, "GLOBAL");
	}
}

void GameScript::GenerateMaze(Scriptable* /*Sender*/, Holder<Action> /*parameters*/)
{
	core->SetEventFlag(EF_CREATEMAZE);
}


void GameScript::StartRainNow(Scriptable* /*Sender*/, Holder<Action> /*parameters*/)
{
	core->GetGame()->StartRainOrSnow(false, WB_RAIN | WB_RARELIGHTNING);
}

void GameScript::Weather(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	Game* game = core->GetGame();
	switch (parameters->int0Parameter & WB_FOG) {
		case WB_NORMAL:
			game->StartRainOrSnow(false, 0);
			break;
		case WB_RAIN:
			game->StartRainOrSnow(true, WB_RAIN | WB_RARELIGHTNING);
			break;
		case WB_SNOW:
			game->StartRainOrSnow(true, WB_SNOW);
			break;
		case WB_FOG:
			game->StartRainOrSnow(true, WB_FOG);
			break;
	}
}

// Pos could be [-1,-1] in which case it copies the ground piles to their
// original position in the second area
void GameScript::CopyGroundPilesTo(Scriptable* Sender, Holder<Action> parameters)
{
	const Map* map = Sender->GetCurrentArea();
	Map* othermap = core->GetGame()->GetMap(parameters->resref0Parameter, false);
	if (!othermap) {
		return;
	}

	for (const auto& pile : map->GetTileMap()->GetContainers()) {
		if (pile->containerType != IE_CONTAINER_PILE) continue;

		// creating (or grabbing) the container in the other map at the given position
		Container* otherPile;
		if (parameters->pointParameter.IsInvalid()) {
			otherPile = othermap->GetPile(pile->Pos);
		} else {
			otherPile = othermap->GetPile(parameters->pointParameter);
		}

		// transfer the pile to the other container
		unsigned int i = pile->inventory.GetSlotCount();
		while (i--) {
			CREItem* item = pile->RemoveItem(i, 0);
			otherPile->AddItem(item);
		}
	}
}


// iwd specific, but unused in original data
// bardsong.ids mapping clearly does not follow regular spell naming:
const ResRef songs[6] = { "SPIN151", "SPIN144", "SPIN145", "SPIN146", "SPIN147", "SPIN148" };
void GameScript::PlayBardSong(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	int songIdx = parameters->int0Parameter;
	if (!actor || songIdx < 0 || songIdx > 5) {
		return;
	}

	actor->SetModalSpell(Modal::BattleSong, songs[songIdx]);
	actor->SetModal(Modal::BattleSong);
}

void GameScript::BattleSong(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	actor->SetModal(Modal::BattleSong);
}

void GameScript::FindTraps(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	actor->SetModal(Modal::DetectTraps);
}

void GameScript::Hide(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}

	if (actor->TryToHide()) {
		actor->SetModal(Modal::Stealth);
	}
	//TODO: expiry isn't instant (skill based transition?)
}

static EffectRef fx_set_invisible_state_ref = { "State:Invisible", -1 };
void GameScript::Unhide(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}

	if (actor->Modal.State == Modal::Stealth) {
		actor->SetModal(Modal::None);
	}
	actor->fxqueue.RemoveAllEffects(fx_set_invisible_state_ref);
}

void GameScript::Turn(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}

	if (actor->Modified[IE_DISABLEDBUTTON] & (1 << ACT_TURN)) {
		return;
	}

	int skill = actor->GetStat(IE_TURNUNDEADLEVEL);
	if (skill < 1) return;

	actor->SetModal(Modal::TurnUndead);
}

void GameScript::TurnAMT(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}
	actor->SetOrientation(NextOrientation(actor->GetOrientation(), parameters->int0Parameter), true);
	actor->SetWait(1);
	Sender->ReleaseCurrentAction(); // todo, blocking?
}


void GameScript::AttachTransitionToDoor(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Door* door = Scriptable::As<Door>(tar);
	if (!door) {
		return;
	}

	door->LinkedInfo = MakeVariable(parameters->variable0Parameter);
}



// NOTE: pst has PolymorphEx (aliased) with RangeModes int1 that we ignore
// scripts only used with 0, 1 or 4, but RE shows the field to be practically ignored
void GameScript::Polymorph(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* act = Scriptable::As<Actor>(Sender);
	if (!act) {
		return;
	}
	act->SetBase(IE_ANIMATION_ID, parameters->int0Parameter);
}

void GameScript::PolymorphCopy(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	const Scriptable* tar = GetScriptableFromObject(Sender, std::move(parameters));
	const Actor* target = Scriptable::As<Actor>(tar);
	if (!target) {
		return;
	}
	PolymorphCopyCore(target, actor);
}

/* according to IESDP this only copies the animation ID */
void GameScript::PolymorphCopyBase(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* act = Scriptable::As<Actor>(Sender);
	if (!act) {
		return;
	}
	const Scriptable* tar = GetScriptableFromObject(Sender, std::move(parameters));
	const Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) {
		return;
	}

	act->SetBase(IE_ANIMATION_ID, actor->GetBase(IE_ANIMATION_ID));
}












void GameScript::SpawnPtActivate(Scriptable* Sender, Holder<Action> parameters)
{
	if (parameters->objects[1]) {
		const Map* map = Sender->GetCurrentArea();
		Spawn* spawn = map->GetSpawn(parameters->objects[1]->objectName);
		if (spawn) {
			spawn->Enabled = 1;
		}
	}
}

void GameScript::SpawnPtDeactivate(Scriptable* Sender, Holder<Action> parameters)
{
	if (parameters->objects[1]) {
		const Map* map = Sender->GetCurrentArea();
		Spawn* spawn = map->GetSpawn(parameters->objects[1]->objectName);
		if (spawn) {
			spawn->Enabled = 0;
		}
	}
}

void GameScript::SpawnPtSpawn(Scriptable* Sender, Holder<Action> parameters)
{
	if (parameters->objects[1]) {
		Map* map = Sender->GetCurrentArea();
		Spawn* spawn = map->GetSpawn(parameters->objects[1]->objectName);
		if (spawn) {
			spawn->Enabled = 1; //??? maybe use an unconditionality flag
			map->TriggerSpawn(spawn);
		}
	}
}



// gemrb extension: sets a variable to the stat value
void GameScript::GetStat(Scriptable* Sender, Holder<Action> parameters)
{
	ieDword value = 0;

	const Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	const Actor* actor = Scriptable::As<Actor>(tar);
	if (actor) {
		value = actor->GetStat(parameters->int0Parameter);
	}
	SetVariable(Sender, parameters->string0Parameter, value);
}

void GameScript::BreakInstants(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	//don't do anything, apparently the point of this action is to
	//delay the execution of further actions to the next AI cycle
	//Sender->SetWait(1);
	Sender->ReleaseCurrentAction(); // this doesn't really need to block
}


void GameScript::SetNoOneOnTrigger(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* ip;
	ieVariable name = "null";
	if (parameters->objects[1]) {
		name = parameters->objects[1]->objectName;
		ip = Sender->GetCurrentArea()->TMap->GetInfoPoint(name);
	} else {
		ip = Sender;
	}
	if (!ip || (ip->Type != ST_TRIGGER && ip->Type != ST_TRAVEL && ip->Type != ST_PROXIMITY)) {
		Log(LogLevel::Warning, "Actions", "Script error: No trigger named \"{}\"", name);
		parameters->dump();
		return;
	}

	ip->ClearTriggers();
	// we also need to reset the IF_INTRAP bit for any actors that are inside or subsequent triggers will be skipped
	// there are only two users of this action, so we can be a bit sloppy and skip the geometry checks
	std::vector<Actor*> nearActors = Sender->GetCurrentArea()->GetAllActorsInRadius(ip->Pos, GA_NO_LOS | GA_NO_DEAD | GA_NO_UNSCHEDULED, MAX_OPERATING_DISTANCE);
	for (const auto& candidate : nearActors) {
		candidate->SetInTrap(false);
	}
}



//pst action
void GameScript::ActivatePortalCursor(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* ip;
	if (!parameters->objects[1]) {
		ip = Sender;
	} else {
		ip = Sender->GetCurrentArea()->TMap->GetInfoPoint(parameters->objects[1]->objectNameVar);
	}
	if (!ip) {
		return;
	}
	if (ip->Type != ST_PROXIMITY && ip->Type != ST_TRAVEL) {
		return;
	}
	InfoPoint* tar = static_cast<InfoPoint*>(ip);
	if (parameters->int0Parameter) {
		tar->Trapped |= PORTAL_CURSOR;
	} else {
		tar->Trapped &= ~PORTAL_CURSOR;
	}
}

//pst action
void GameScript::EnablePortalTravel(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* ip;
	if (!parameters->objects[1]) {
		ip = Sender;
	} else {
		ip = Sender->GetCurrentArea()->TMap->GetInfoPoint(parameters->objects[1]->objectNameVar);
	}
	if (!ip) {
		return;
	}
	if (ip->Type != ST_PROXIMITY && ip->Type != ST_TRAVEL) {
		return;
	}
	InfoPoint* tar = static_cast<InfoPoint*>(ip);
	if (parameters->int0Parameter) {
		tar->Trapped |= PORTAL_TRAVEL;
	} else {
		tar->Trapped &= ~PORTAL_TRAVEL;
	}
}

// gemrb extension: unhardcoded iwd action (for the forge entrance change)
void GameScript::ChangeDestination(Scriptable* Sender, Holder<Action> parameters)
{
	InfoPoint* ip = Sender->GetCurrentArea()->TMap->GetInfoPoint(parameters->objects[1]->objectNameVar);
	if (ip && (ip->Type == ST_TRAVEL)) {
		//alter the destination area, don't touch the entrance variable link
		ip->Destination = parameters->resref0Parameter;
	}
}

void GameScript::MoveCursorPoint(Scriptable* /*Sender*/, Holder<Action> /*parameters*/)
{
	// according to IESDP this does nothing...
	// the other cursor actions we implement affect only GameControl
	// in GemRB you wouldnt need to move the mouse before scripting a click etc, so this is probably not needed.
}

// false means no talk
void GameScript::DialogueInterrupt(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	if (parameters->int0Parameter != 0) {
		actor->SetMCFlag(MC_NO_TALK, BitOp::NAND);
	} else {
		actor->SetMCFlag(MC_NO_TALK, BitOp::OR);
	}
}

void GameScript::EquipMostDamagingMelee(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	actor->inventory.EquipBestWeapon(EQUIP_MELEE);
}

void GameScript::EquipRanged(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	actor->inventory.EquipBestWeapon(EQUIP_RANGED);
}

//will equip best weapon regardless of range considerations
void GameScript::EquipWeapon(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	actor->inventory.EquipBestWeapon(EQUIP_MELEE | EQUIP_RANGED);
}

void GameScript::SetBestWeapon(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}

	const Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	const Actor* target = Scriptable::As<Actor>(tar);
	if (!target) {
		return;
	}

	if (WithinPersonalRange(actor, target, parameters->int0Parameter)) {
		actor->inventory.EquipBestWeapon(EQUIP_MELEE);
	} else {
		actor->inventory.EquipBestWeapon(EQUIP_RANGED);
	}
}

void GameScript::FakeEffectExpiryCheck(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Actor* target = Scriptable::As<Actor>(tar);
	if (!target) {
		return;
	}

	target->fxqueue.RemoveExpiredEffects(parameters->int0Parameter * core->Time.defaultTicksPerSec);
}

void GameScript::SetInterrupt(Scriptable* Sender, Holder<Action> parameters)
{
	if (parameters->int0Parameter) {
		Sender->Interrupt();
	} else {
		Sender->NoInterrupt();
	}
}

void GameScript::SelectWeaponAbility(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* scr = Scriptable::As<Actor>(Sender);
	if (!scr) {
		return;
	}

	// weapon
	int slot = parameters->int0Parameter;
	if (core->QuerySlotType(slot) & SLOT_WEAPON) {
		slot = Inventory::GetWeaponQuickSlot(slot);
		if (slot < 0 || slot >= MAX_QUICKWEAPONSLOT) {
			return;
		}
		// nothing to do? Then don't disrupt by reequipping
		if (slot == scr->inventory.GetEquipped() && parameters->int1Parameter == scr->inventory.GetEquippedHeader()) return;

		scr->SetEquippedQuickSlot(slot, parameters->int1Parameter);
		core->SetEventFlag(EF_ACTION);
		return;
	}

	//quick item
	if (core->QuerySlotType(slot) & SLOT_ITEM) {
		slot -= Inventory::GetQuickSlot();
		if (slot < 0 || slot >= MAX_QUICKITEMSLOT) {
			return;
		}
		if (scr->PCStats) {
			scr->PCStats->QuickItemHeaders[slot] = (ieWord) parameters->int1Parameter;
		}
	}
}



//addfeat will be able to remove feats too
//(the second int parameter is a value to add to the feat)
void GameScript::AddFeat(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) {
		return;
	}
	//value to add to the feat
	int value = parameters->int1Parameter;
	//default is increase by 1
	if (!value) value = 1;
	Feat feat = static_cast<Feat>(parameters->int0Parameter);
	value += actor->GetFeat(feat);
	//SetFeatValue will handle edges
	actor->SetFeatValue(feat, value);
}

void GameScript::MatchHP(Scriptable* Sender, Holder<Action> parameters)
{
	if (Sender->Type != ST_ACTOR) {
		return;
	}
	const Actor* scr = (const Actor*) Sender;
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) {
		return;
	}
	switch (parameters->int0Parameter) {
		case 1: //sadly the hpflags are not the same as stats
			actor->SetBase(IE_HITPOINTS, scr->GetBase(IE_HITPOINTS));
			break;
		case 0:
			actor->SetBase(IE_MAXHITPOINTS, scr->GetBase(IE_MAXHITPOINTS));
			break;
		default: //this is gemrb extension
			actor->SetBase(parameters->int0Parameter, scr->GetBase(parameters->int0Parameter));
			break;
	}
}

void GameScript::ChangeColor(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* scr = Scriptable::As<Actor>(Sender);
	if (!scr) {
		return;
	}
	ieDword stat = parameters->int0Parameter; // clownrge.ids
	if (stat < 9 || stat > 14) {
		return;
	}
	stat += IE_COLORS - 9;
	scr->SetBase(stat, (scr->GetBase(stat) & ~255) | (parameters->int1Parameter & 255)); // clownclr.ids
}

//removes previous kit, adds new
void GameScript::AddKit(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* scr = Scriptable::As<Actor>(Sender);
	if (!scr) {
		return;
	}
	//remove previous kit stuff
	scr->ApplyKit(true);
	//this adds the current level abilities
	scr->SetBase(IE_KIT, parameters->int0Parameter);
	scr->ApplyKit(false);
}

//doesn't remove old kit
void GameScript::AddSuperKit(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* scr = Scriptable::As<Actor>(Sender);
	if (!scr) {
		return;
	}
	scr->SetBase(IE_KIT, parameters->int0Parameter);
	scr->ApplyKit(false);
}


//this action is weird in the original game, because it overwrites ALL
//IDS stats.
//in this version, if a stat is set to 0, it won't change
//it will alter only the main IDS stats
// (unused in the originals, but if that changes, make sure all ids files are handled; eg. see iwd2 script.2da)
void GameScript::ChangeAIType(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* scr = Scriptable::As<Actor>(Sender);
	if (!scr) {
		return;
	}
	const Object* ob = parameters->objects[1].get();
	if (!ob) {
		return;
	}

	for (int i = 0; i < MAX_OBJECT_FIELDS; i++) {
		int val = ob->objectFields[i];
		if (!val) continue;
		if (ObjectIDSTableNames[i] == "ea") {
			scr->SetBase(IE_EA, val);
			continue;
		}
		if (ObjectIDSTableNames[i] == "general") {
			scr->SetBase(IE_GENERAL, val);
			continue;
		}
		if (ObjectIDSTableNames[i] == "race") {
			scr->SetBase(IE_RACE, val);
			continue;
		}
		if (ObjectIDSTableNames[i] == "class") {
			scr->SetBase(IE_CLASS, val);
			continue;
		}
		if (ObjectIDSTableNames[i] == "gender") {
			scr->SetBase(IE_SEX, val);
			continue;
		}
		if (ObjectIDSTableNames[i] == "specific") {
			scr->SetBase(IE_SPECIFIC, val);
			continue;
		}
		if (ObjectIDSTableNames[i] == "align") {
			scr->SetBase(IE_ALIGNMENT, val);
			continue;
		}
	}
}

//same as MoveToPoint, but not blocking
void GameScript::Leader(Scriptable* Sender, Holder<Action> parameters)
{
	if (Sender->Type != ST_ACTOR) {
		return;
	}

	std::string tmp = std::format("MoveToPoint([{}.{}])", parameters->pointParameter.x, parameters->pointParameter.y);
	Holder<Action> newact = GenerateAction(std::move(tmp));
	Sender->AddAction(std::move(newact));
}

//same as MoveToPointNoRecticle, but not blocking
void GameScript::Follow(Scriptable* Sender, Holder<Action> parameters)
{
	if (Sender->Type != ST_ACTOR) {
		return;
	}

	std::string tmp = std::format("MoveToPointNoRecticle([{}.{}])", parameters->pointParameter.x, parameters->pointParameter.y);
	Holder<Action> newact = GenerateAction(std::move(tmp));
	Sender->AddAction(std::move(newact));
}

void GameScript::FollowCreature(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* scr = Scriptable::As<Actor>(Sender);
	if (!scr) {
		Sender->ReleaseCurrentAction();
		return;
	}

	const Scriptable* tar = GetStoredActorFromObject(Sender, std::move(parameters));
	const Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}

	scr->objects.LastFollowed = actor->GetGlobalID();
	scr->FollowOffset.Invalidate();
	if (!scr->InMove() || scr->Destination != actor->Pos) {
		scr->WalkTo(actor->Pos, 0, 1);
	}
}

void GameScript::RunFollow(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* scr = Scriptable::As<Actor>(Sender);
	if (!scr) {
		Sender->ReleaseCurrentAction();
		return;
	}

	const Scriptable* tar = GetStoredActorFromObject(Sender, std::move(parameters));
	const Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}

	scr->objects.LastFollowed = actor->GetGlobalID();
	scr->FollowOffset.Invalidate();
	if (!scr->InMove() || scr->Destination != actor->Pos) {
		scr->WalkTo(actor->Pos, IF_RUNNING, 1);
	}
}

void GameScript::ProtectPoint(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* scr = Scriptable::As<Actor>(Sender);
	if (!scr) {
		Sender->ReleaseCurrentAction();
		return;
	}

	if (!scr->InMove() || scr->Destination != parameters->pointParameter) {
		scr->WalkTo(parameters->pointParameter, 0, 1);
	}
	// we should handle 'Protect' here rather than just unblocking
	Sender->ReleaseCurrentAction();
}

void GameScript::ProtectObject(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* scr = Scriptable::As<Actor>(Sender);
	if (!scr) {
		Sender->ReleaseCurrentAction();
		return;
	}

	Scriptable* tar = GetStoredActorFromObject(Sender, parameters);
	Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}

	scr->objects.LastFollowed = actor->GetGlobalID();
	scr->objects.LastProtectee = actor->GetGlobalID();
	actor->objects.LastProtector = scr->GetGlobalID();
	//not exactly range
	scr->FollowOffset.x = parameters->int0Parameter;
	scr->FollowOffset.y = parameters->int0Parameter;
	if (!scr->InMove() || scr->Destination != tar->Pos) {
		scr->WalkTo(tar->Pos, 0, MAX_OPERATING_DISTANCE);
	}
	// we should handle 'Protect' here rather than just unblocking
	Sender->ReleaseCurrentAction();
}



void GameScript::TransformItem(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	if (!tar || tar->Type != ST_ACTOR) {
		return;
	}
	TransformItemCore((Actor*) tar, std::move(parameters), true);
}

void GameScript::TransformPartyItem(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	const Game* game = core->GetGame();
	int i = game->GetPartySize(false);
	while (i--) {
		Actor* tar = game->GetPC(i, false);
		TransformItemCore(tar, parameters, true);
	}
}

void GameScript::TransformItemAll(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	if (!tar || tar->Type != ST_ACTOR) {
		return;
	}
	TransformItemCore((Actor*) tar, std::move(parameters), false);
}

void GameScript::TransformPartyItemAll(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	const Game* game = core->GetGame();
	int i = game->GetPartySize(false);
	while (i--) {
		Actor* tar = game->GetPC(i, false);
		TransformItemCore(tar, parameters, false);
	}
}

// pst spawning
void GameScript::GeneratePartyMember(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	auto pcs = core->gamedata->LoadTable("bios");
	if (!pcs) {
		return;
	}
	ieVariable string = pcs->GetRowName(parameters->int0Parameter);
	Actor* actor = core->GetGame()->FindNPC(string);
	if (!actor) {
		return;
	}
	if (!actor->GetCurrentArea()) {
		core->GetGame()->GetCurrentArea()->AddActor(actor, true);
	}
	actor->SetOrientation(ClampToOrientation(parameters->int1Parameter), false);
	actor->MoveTo(parameters->pointParameter);
	actor->Die(nullptr);
	actor->SetBaseBit(IE_STATE_ID, STATE_DEAD, true);
}



void GameScript::EnableSpriteDither(Scriptable* /*Sender*/, Holder<Action> /*parameters*/)
{
	core->DitherSprites = true;
}

void GameScript::DisableSpriteDither(Scriptable* /*Sender*/, Holder<Action> /*parameters*/)
{
	core->DitherSprites = false;
}



static std::unique_ptr<Effect> GetEffect(ieDword opcode)
{
	if (opcode == 0xffffffff) {
		return nullptr;
	}
	auto fx = std::make_unique<Effect>();
	fx->Opcode = opcode;
	return fx;
}

//this action uses the sceffect.ids (which should be covered by our cgtable.2da)
//The original engines solved cg by hardcoding either vvcs or sparkles
//so either we include sparkles as possible CG or just simulate all of these with projectiles
//in any case, this action just creates an opcode (0xeb) and plays sound
static EffectRef fx_iwd_casting_glow_ref = { "CastingGlow2", -1 };


//this action plays a vvc animation over target
//we simply apply the appropriate opcode on the target (see iwdopcodes)
//the list of vvcs is in iwdshtab.2da (sheffect.ids)
static EffectRef fx_iwd_visual_spell_hit_ref = { "IWDVisualSpellHit", -1 };














// gemrb extension
//Sets up multiple tokens randomly (one per 2da row)
//the row label column sets the token names
void GameScript::SetToken2DA(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	auto tm = core->gamedata->LoadTable(parameters->resref0Parameter);
	if (!tm) {
		Log(LogLevel::Error, "Actions", "Cannot find {}.2da.", parameters->string0Parameter);
		return;
	}

	TableMgr::index_t count = tm->GetRowCount();
	for (TableMgr::index_t i = 0; i < count; i++) {
		//roll a random number between 0 and column #
		TableMgr::index_t j = RAND<TableMgr::index_t>(0, tm->GetColumnCount(i) - 1);
		ieVariable tokenname = tm->GetRowName(i);

		core->GetTokenDictionary()[tokenname] = StringFromTLK(tm->QueryField(i, j));
	}
}

// gemrb extension for scriptable tracks
void GameScript::SetTrackString(Scriptable* Sender, Holder<Action> parameters)
{
	Map* map = Sender->GetCurrentArea();
	if (!map) return;
	map->SetTrackString(ieStrRef(parameters->int0Parameter), parameters->int1Parameter, parameters->int2Parameter);
}

void GameScript::StateOverrideFlag(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	core->GetGame()->StateOverrideFlag = parameters->int0Parameter;
}

void GameScript::StateOverrideTime(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	core->GetGame()->StateOverrideTime = parameters->int0Parameter;
}

void GameScript::BanterBlockFlag(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	core->GetGame()->BanterBlockFlag = parameters->int0Parameter;
}

void GameScript::BanterBlockTime(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	core->GetGame()->BanterBlockTime = parameters->int0Parameter;
}



// like GameScript::Kill, but forces chunking damage (disabling resurrection)
void GameScript::ChunkCreature(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, std::move(parameters));
	Actor* target = Scriptable::As<Actor>(tar);
	if (!target) {
		return;
	}

	auto fx = EffectQueue::CreateEffect(fx_death_ref, 0, 8, FX_DURATION_INSTANT_PERMANENT);
	target->fxqueue.AddEffect(std::move(fx), false);
}

void GameScript::MultiPlayerSync(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Sender->SetWait(2);
}

// gemrb extension
void GameScript::SetOriginalClass(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Actor* actor = Scriptable::As<Actor>(tar);
	int classBit = parameters->int0Parameter & MC_WAS_ANY;
	if (!actor || !classBit) {
		return;
	}

	if (parameters->int1Parameter == 0) {
		// only reset the class bits
		actor->SetMCFlag(MC_WAS_ANY, BitOp::NAND);
		parameters->int1Parameter = int(BitOp::OR);
	}
	actor->SetMCFlag(classBit, BitOp(parameters->int1Parameter));
}





void GameScript::DestroyGroundPiles(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	const Map* map = Sender->GetCurrentArea();
	if (!map) return;
	TileMap* tm = map->GetTileMap();
	size_t containerCount = tm->GetContainerCount();
	while (containerCount--) {
		Container* pile = tm->GetContainer(containerCount);
		if (pile->containerType != IE_CONTAINER_PILE) continue;

		pile->inventory.DestroyItem("", 0, (ieDword) ~0); //destroy any and all
		pile->RemoveItem(0, 0); // force ground icon refresh
		tm->CleanupContainer(pile);
	}
}


// pretty ineffectual action, due to this being important in the importer
// only the CheckAreaDiffLevel trigger would pick this change up
void GameScript::OverrideAreaDifficulty(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	Map* map = core->GetGame()->GetMap(parameters->resref0Parameter, false);
	if (!map) return;
	map->AreaDifficulty = parameters->int0Parameter;
}


// SetNoWaitX(I:SetReset*Boolean) was a stub
// TODO: ee, ContinueGame(I:State*Boolean)
//       IESDP: If "State" is `FALSE` then this action clears the "Last Save" definition in `baldur.lua` for the current
//       campaign that would otherwise enable the player to automatically load the latest save from the start menu of the game.
//       Specifying `TRUE` does nothing.
// TODO: ee, unclear if really useful DisableAI(O:Object*,I:Disable*Boolean) used in cutscenes
// IESDP says: this action activates or deactivates all creature scripts of the given target depending on the second parameter.
// ... but they're already disabled; is this used more to enable them despite cutscene logic?





// TODO: ee, voice channels actions
// 470 WaitForVoiceChannel()
// 	Delays actions until the voice channel of the active creature is ready to play a new sound.
//
// 471 PlaySoundThroughVoice(S:Sound*)
// 	Plays the specified sound through the actor's voice channel.

}
