// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Port of GemRB core/GameScript/Actions.cpp, made by tools/port_script_unit.py; the
// definitions that need classes not ported yet are in deferred/Actions.cpp.txt.
#include "GSUtils.h"

#include "ScriptUnported.h"

#include "../Actor.h"
#include "../Door.h"
#include "../Game.h"
#include "../GameData.h"
#include "../Geometry.h"
#include "../Interface.h"
#include "../Map.h"
#include "../Tables.h"
#include "../TileMap.h"
#include "../ie_stats.h"


namespace ie {

//------------------------------------------------------------
// Action Functions
//-------------------------------------------------------------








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


// basically ChangeAIScript, but anyone can run it and it affects the area instead
void GameScript::SetAreaScript(Scriptable* Sender, Holder<Action> parameters)
{
	Map* map = Sender->GetCurrentArea();
	if (!map) return;
	map->SetScript(parameters->resref0Parameter, parameters->int0Parameter, false);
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














void GameScript::ChangeTileState(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters, GA_NO_DEAD);
	Door* door = Scriptable::As<Door>(tar);
	if (!door) {
		return;
	}

	door->ToggleTiles(parameters->int0Parameter); // default is false for playsound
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
























void GameScript::GiveObjectGoldGlobal(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) return;

	ieDword gold = CheckVariable(Sender, parameters->string0Parameter, parameters->resref1Parameter);
	actor->SetBase(IE_GOLD, actor->GetBase(IE_GOLD) + gold);
	// no need to nullify the var, it was done manually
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





void GameScript::LeaveAreaLUAPanicEntry(Scriptable* Sender, Holder<Action> parameters)
{
	LeaveAreaLUAPanic(Sender, std::move(parameters));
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



void GameScript::SetNumTimesTalkedTo(Scriptable* Sender, Holder<Action> parameters)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}
	actor->TalkCount = parameters->int0Parameter;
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














































void GameScript::StopMoving(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		return;
	}

	actor->ClearPath();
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







void GameScript::SendTrigger(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters, GA_NO_DEAD);
	if (!tar) {
		return;
	}
	tar->AddTrigger(TriggerEntry(trigger_trigger, parameters->int0Parameter));
}




void GameScript::GiveOrder(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	if (tar) {
		tar->AddTrigger(TriggerEntry(trigger_receivedorder, Sender->GetGlobalID(), parameters->int0Parameter));
		tar->objects.LastCommander = Sender->GetGlobalID();
	}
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







void GameScript::SetScriptName(Scriptable* Sender, Holder<Action> parameters)
{
	Scriptable* tar = GetScriptableFromObject(Sender, parameters);
	if (!tar || tar->Type != ST_ACTOR) {
		return;
	}
	tar->SetScriptName(parameters->variable0Parameter);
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






// iwd specific, but unused in original data
// bardsong.ids mapping clearly does not follow regular spell naming:
const ResRef songs[6] = { "SPIN151", "SPIN144", "SPIN145", "SPIN146", "SPIN147", "SPIN148" };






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







void GameScript::SetInterrupt(Scriptable* Sender, Holder<Action> parameters)
{
	if (parameters->int0Parameter) {
		Sender->Interrupt();
	} else {
		Sender->NoInterrupt();
	}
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





































void GameScript::StateOverrideFlag(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	core->GetGame()->StateOverrideFlag = parameters->int0Parameter;
}

void GameScript::StateOverrideTime(Scriptable* /*Sender*/, Holder<Action> parameters)
{
	core->GetGame()->StateOverrideTime = parameters->int0Parameter;
}






void GameScript::MultiPlayerSync(Scriptable* Sender, Holder<Action> /*parameters*/)
{
	Sender->SetWait(2);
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
