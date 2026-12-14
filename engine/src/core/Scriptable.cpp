// SPDX-License-Identifier: GPL-2.0-or-later
// Port of GemRB core/Scriptable/Scriptable.cpp (everything but spellcasting).
#include "Scriptable.h"

#include "Actor.h"
#include "Interface.h"
#include "Log.h"
#include "Map.h"
#include "ie_stats.h"
#include "script/ScriptEngine.h"
#include "script/ScriptUnported.h"
#include "script/Matching.h"

#include <cassert>

namespace ie {

static ieDword globalActorCounter = 10000;
static const unsigned short ClearActionsID = 133; // same for all games
unsigned int Scriptable::VOODOO_VISUAL_RANGE = 28;

Scriptable::Scriptable(ScriptableType type)
{
	globalID = ++globalActorCounter;
	if (globalActorCounter == 0) {
		Log(LogLevel::Fatal, "Scriptable", "GlobalID overflowed, quitting due to too many actors.");
	}

	Type = type;
	if (Type == ST_ACTOR) {
		InternalFlags = IF_VISIBLE | IF_USEDSAVE;
		if (core->features.startActive) {
			InternalFlags |= IF_ACTIVE;
		}
	} else {
		InternalFlags = IF_ACTIVE | IF_VISIBLE | IF_NOINT;
	}

	ClearTriggers();
	AddTrigger(TriggerEntry(trigger_oncreation));
}

Scriptable::~Scriptable()
{
	if (CurrentAction) {
		ReleaseCurrentAction();
	}
	// GemRB calls ClearActions(4) here; its Actor part has already been destroyed by
	// then, so only the queue itself is left to clear
	actionQueue.clear();
}

ieDword Scriptable::GetLocal(const ieVariable& key, ieDword fallback) const
{
	auto lookup = locals.find(key);
	if (lookup != locals.cend()) {
		return lookup->second;
	}
	return fallback;
}

void Scriptable::SetScriptName(const ieVariable& text)
{
	// recreate to remove internal spaces
	scriptName = MakeVariable(text.view());
}

void Scriptable::SetDialog(const ResRef& resref)
{
	if (!resref.IsEmpty()) {
		Dialog = resref;
	}
}

// ai is set if this is an actor currently in the party: the AI script level then
// loads a .bs script instead of a .bcs
void Scriptable::SetScript(const ResRef& aScript, int idx, bool ai)
{
	if (idx >= MAX_SCRIPTS) {
		Log(LogLevel::Fatal, "Scriptable", "Invalid script index!");
		return;
	}
	if (Scripts[size_t(idx)] && Scripts[size_t(idx)]->running) {
		Scripts[size_t(idx)]->dead = true;
	} else {
		Scripts[size_t(idx)].reset();
	}

	// NONE is an 'invalid' script name, seldom used to reset the slot, which we do above
	if (!aScript.IsEmpty() && aScript != ResRef("NONE")) {
		if (idx != AI_SCRIPT_LEVEL) ai = false;
		Scripts[size_t(idx)] = MakeHolder<GameScript>(aScript, this, idx, ai);
	}
}

bool Scriptable::IsPC() const
{
	if (Type != ST_ACTOR) return false;
	return static_cast<const Actor*>(this)->GetStat(IE_EA) <= EA_CHARMED;
}

void Scriptable::Update()
{
	Ticks++;
	AdjustedTicks++;
	if (AuraCooldown) AuraCooldown--;

	if (UnselectableTimer) {
		UnselectableTimer--;
		// GemRB also restores the selection circle and reselects party members here
		// (stage 8, with selection)
		if (!UnselectableTimer) UnselectableType = 0;
	}

	TickScripting();

	ProcessActions();

	InterruptCasting = false;
}

void Scriptable::TickScripting()
{
	// Stagger script updates, but not for just loaded area scripts, ensuring they run first
	if (Ticks % 16 != globalID % 16 && (Type != ST_AREA || Ticks > 1)) {
		return;
	}

	ieDword actorState = 0;
	Actor* actor = As<Actor>();
	if (actor) {
		actorState = actor->Modified[IE_STATE_ID];
	}

	// Dead actors only get one chance to run a new script.
	if ((InternalFlags & (IF_REALLYDIED | IF_JUSTDIED)) == IF_REALLYDIED) {
		return;
	}

	ScriptTicks++;

	// If no action is running, we've had triggers set recently or we haven't checked recently, do a script update.
	// we potentially delay a forced update for 1 tick, since TriggerCountdown is only set later (like the original)
	bool needsUpdate = (!CurrentAction) || (TriggerCountdown > 0) || (IdleTicks > 15);

	// Also do a script update if one was forced..
	if (InternalFlags & IF_FORCEUPDATE) {
		needsUpdate = true;
		InternalFlags &= ~IF_FORCEUPDATE;
	}
	// also force it for on-screen actors
	// but only if the place was already explored, so scrolling over the black void does not activate
	const Region& vp = core->viewport;
	bool explored = [actor](const Map* map, const Point& pos) {
		if (!map) return true;
		if (!actor) return map->IsExplored(pos);
		// check all four corners, since actors can be bigger than a fog cell
		Region rgn = actor->DrawingRegion();
		Point vert = rgn.Maximum();
		if (map->IsExplored(vert)) return true;
		vert.y = rgn.y;
		if (map->IsExplored(vert)) return true;
		vert.x = rgn.x;
		if (map->IsExplored(vert)) return true;
		vert.y = rgn.y + rgn.h;
		if (map->IsExplored(vert)) return true;
		return false;
	}(area, Pos);
	if (!needsUpdate && vp.PointInside(Pos) && explored) {
		needsUpdate = true;
	}

	// a ~neutral actor that is hidden or scrolled off-screen skips full AI this tick
	if (actor && !core->features.startActive) {
		bool forced = actor->GetSafeStat(IE_MC_FLAGS) & MC_IGNORE_INHIBIT_AI || actor->GetSafeStat(IE_ENABLEOFFSCREENAI);
		if (!forced) {
			ieDword ea = actor->GetSafeStat(IE_EA);
			if (ea > EA_CONTROLLABLE && ea < EA_EVILCUTOFF && (!explored || !actor->DrawingRegion().IntersectsRegion(vp))) {
				return;
			}
		}
	}

	// Charmed actors don't get frequent updates.
	if ((actorState & STATE_CHARMED) && IdleTicks < 5) {
		needsUpdate = false;
	}

	if (!needsUpdate) {
		IdleTicks++;
		return;
	}

	if (!triggers.empty()) {
		TriggerCountdown = 5;
	}
	IdleTicks = 0;
	InternalFlags &= ~IF_JUSTDIED;
	if (TriggerCountdown > 0) {
		TriggerCountdown--;
	}

	ExecuteScript(MAX_SCRIPTS);
}

void Scriptable::ExecuteScript(int scriptCount)
{
	// area scripts still run for at least the current area, in bg1 (see ar2631, confirmed by testing)
	// but not in bg2 (kill Abazigal in ar6005)
	if (core->InCutSceneMode()) {
		if (!(core->features.cutsceneAreaScripts && (Type == ST_AREA || Type == ST_PROXIMITY))) {
			return;
		}
	}

	// Don't abort if there is a running non-interruptible action.
	// NOTE: the original didn't check for the next action, causing odd timing bugs
	if ((InternalFlags & IF_NOINT) && (CurrentAction || GetNextAction())) {
		return;
	}
	if (!CurrentActionInterruptible) {
		if (!CurrentAction && !GetNextAction()) {
			Log(LogLevel::Fatal, "Scriptable", "No current action and no next action.");
		}
		return;
	}
	// don't abort ActionOverride spawned actions
	if (CurrentAction && CurrentAction->flags & ACF_OVERRIDE) {
		return;
	}

	bool changed = false;
	Actor* act = As<Actor>();
	if (act && (act->GetStat(IE_CASTERHOLD) || act->GetStat(IE_SUMMONDISABLE))) return;

	// don't touch if we're on autopilot for everything but the party, except for Edwin
	if (UnselectableTimer && (UnselectableType & 1) == 0) {
		if (!act || !act->InParty || act->GetLongName() != "Edwin") return;
	}

	// don't run if the final dialog action queue is still playing out (we're already out of dialog!)
	if (Type == ST_AREA && !core->features.cutsceneAreaScripts && core->dialogueFlags & DF_POSTPONE_SCRIPTS) {
		return;
	}

	// don't run scripts if we're in dialog, regardless of DF_FREEZE_SCRIPTS
	if (core->DialogInvolves(this) && (!act || act->Modified[IE_IGNOREDIALOGPAUSE] == 0)) {
		return;
	}

	if (act) {
		Game* game = core->GetGame();
		if (act->InParty && game->nextBored > 100 && CurrentAction && act->ValidTarget(GA_SELECT)) {
			// GemRB also counts the bard song and shaman dance modal states here (stage 10)
			game->nextBored = 0;
		}

		// if party AI is disabled, don't run non-override scripts
		if (act->InParty && !(game->ControlStatus & CS_PARTY_AI)) scriptCount = 1;

		// hardcoded action overrides like charm, confusion, panic and berserking
		if (act->OverrideActions()) {
			ClearTriggers();
			return;
		}
	}

	bool continuing = false, done = false;
	for (scriptLevel = 0; scriptLevel < scriptCount; scriptLevel++) {
		auto script = Scripts[size_t(scriptLevel)];
		if (script) {
			changed |= script->Update(&continuing, &done);
			if (script->dead) {
				script.reset();
			}
		}

		/* scripts are not concurrent, see WAITPC override script for example */
		if (done) break;
	}

	if (changed) {
		ClearTriggers();
	}

	if (act) {
		// if nothing is happening, look around, check if we're bored and so on
		act->IdleActions(CurrentAction != nullptr);
	}
}

void Scriptable::AddAction(Holder<Action> aC)
{
	if (!aC) {
		Log(LogLevel::Warning, "Scriptable", "AA: NULL action encountered for {}!", scriptName.view());
		return;
	}

	InternalFlags |= IF_ACTIVE;
	if (core->features.startActive) {
		InternalFlags &= ~IF_IDLE;
	}
	if (actionflags[aC->actionID] & AF_SCRIPTLEVEL) {
		aC->int0Parameter = scriptLevel;
	}

	// attempt to handle 'instant' actions, from instant.ids, which run immediately
	// when added if the action queue is empty, even on actors which are Held/etc
	// but try to ignore iwd2 ActionOverride for 41pstail.bcs
	auto nextAction = GetNextAction();
	bool ignoreQueue = !nextAction || (core->features.rules3ed && nextAction->objects[0]);
	if (!CurrentAction && ignoreQueue && area) {
		int instant = AF_SCR_INSTANT;
		if (core->inDialog) {
			instant = AF_DLG_INSTANT;
		}
		if (actionflags[aC->actionID] & instant) {
			CurrentAction = std::move(aC);
			GameScript::ExecuteAction(this, CurrentAction);
			return;
		}
	}

	actionQueue.push_back(std::move(aC));
}

void Scriptable::AddActionInFront(Holder<Action> aC)
{
	if (!aC) {
		Log(LogLevel::Warning, "Scriptable", "AAIF: null action encountered for {}!", scriptName.view());
		return;
	}
	InternalFlags |= IF_ACTIVE;
	actionQueue.push_front(aC);
}

Holder<Action> Scriptable::GetNextAction() const
{
	if (actionQueue.empty()) return nullptr;
	return actionQueue.front();
}

Holder<Action> Scriptable::PopNextAction()
{
	if (actionQueue.empty()) return nullptr;
	Holder<Action> aC = actionQueue.front();
	actionQueue.pop_front();
	return aC;
}

// clear all actions, unless some are marked to be preserved
void Scriptable::ClearActions(int skipFlags)
{
	// GemRB clears the dialog target reticle here if we wanted to talk (NIDSpecial1, stage 12)

	// pst sometimes uses clearactions in the middle of a cutscene (eg. 1203cd21)
	// and expect it to clear only the previous actions, not the whole queue
	bool savedCurrentAction = false;
	if (core->features.pstStateFlags && CurrentAction && CurrentAction->actionID == ClearActionsID) {
		ReleaseCurrentAction();
	} else {
		if (skipFlags == 1 && CurrentAction && CurrentAction->flags & ACF_OVERRIDE) {
			savedCurrentAction = true;
		} else if (skipFlags == 2 && CurrentAction && actionflags[CurrentAction->actionID] & AF_IWD2_OVERRIDE) {
			savedCurrentAction = true;
		} else if (skipFlags == 3 && (CurrentActionInterruptible == false || InternalFlags & IF_NOINT)) {
			savedCurrentAction = true;
		} else {
			ReleaseCurrentAction();
		}

		for (unsigned int i = 0; i < actionQueue.size(); i++) {
			Holder<Action> aC = actionQueue.front();
			if (skipFlags == 1 && aC->flags & ACF_OVERRIDE) continue;
			if (skipFlags == 2 && actionflags[aC->actionID] & AF_IWD2_OVERRIDE) continue;
			if (skipFlags == 3 && aC == CurrentAction && savedCurrentAction) continue;

			actionQueue.pop_front();
			i--;
		}
	}
	if (savedCurrentAction) return;

	WaitCounter = 0;
	objects.LastTarget = 0;
	objects.LastTargetPos.Invalidate();
	// intentionally not resetting LastTargetPersistent
	objects.LastSpellTarget = 0;

	if (Type == ST_ACTOR) {
		Interrupt();
		if (skipFlags != 4) As<Actor>()->ResetAttackProjectile();
	} else {
		NoInterrupt();
	}
}

void Scriptable::ReleaseCurrentAction()
{
	CurrentAction = nullptr;
	CurrentActionState = 0;
	CurrentActionTarget = 0;
	CurrentActionInterruptible = true;
	CurrentActionTicks = 0;
}

void Scriptable::ProcessActions()
{
	if (WaitCounter) {
		WaitCounter--;
		if (WaitCounter) return;
	}

	int lastAction = -1;
	while (true) {
		CurrentActionInterruptible = true;
		if (!CurrentAction) {
			if (!(CurrentActionTicks == 0 && CurrentActionState == 0)) {
				Log(LogLevel::Error, "Scriptable", "Last action: {}", lastAction);
			}
			assert(CurrentActionTicks == 0 && CurrentActionState == 0);
			CurrentAction = PopNextAction();
		} else {
			CurrentActionTicks++;
		}
		if (!CurrentAction) {
			ClearActions(4);
			break;
		}
		lastAction = CurrentAction->actionID;
		GameScript::ExecuteAction(this, CurrentAction);
		// break execution in case of a Wait flag
		if (WaitCounter) {
			break;
		}
		// break execution in case of blocking action (AF_BLOCKING)
		if (CurrentAction) {
			break;
		}
		// break execution if a fade was started (it pauses script processing, so this can only be true once here)
		if (core->fading) {
			break;
		}
		// break execution in case of movement
		if (InMove()) {
			break;
		}
	}
}

bool Scriptable::InMove() const
{
	if (Type != ST_ACTOR) {
		return false;
	}
	// Tests the movement state, not `path`: an actor whose path request is still in flight holds
	// no path yet, and counts as in-move.
	return As<Movable>()->HasMovementInProgress();
}

void Scriptable::LeftDialog()
{
	AddTrigger(TriggerEntry(trigger_wasindialog));
}

void Scriptable::Activate()
{
	InternalFlags |= IF_ACTIVE;
	InternalFlags &= ~IF_IDLE;
}

void Scriptable::PartyRested()
{
	AddTrigger(TriggerEntry(trigger_partyrested));
}

void Scriptable::AddTrigger(TriggerEntry trigger)
{
	triggers.push_back(trigger);
	ImmediateEvent();
	SetLastTrigger(trigger.triggerID, trigger.param1);
}

// plenty of triggers in svitrobj don't send trigger messages and so never see the code in AddTrigger
void Scriptable::SetLastTrigger(ieDword triggerID, ieDword scriptableID)
{
	assert(triggerID < MAX_TRIGGERS);
	if (triggerflags[triggerID] & TF_SAVED) {
		ScriptDebugLog(DebugMode::TRIGGERS, "{}: Added LastTrigger: {} for trigger {}", scriptName.view(), scriptableID, triggerID);
		objects.LastTrigger = scriptableID;
	}
}

bool Scriptable::MatchTrigger(unsigned short id, ieDword param) const
{
	for (const auto& trigger : triggers) {
		if (trigger.triggerID != id) continue;
		if (param && trigger.param1 != param) continue;
		return true;
	}
	return false;
}

bool Scriptable::MatchTriggerWithObject(unsigned short id, const Object* obj, ieDword param) const
{
	for (const auto& trigger : triggers) {
		if (trigger.triggerID != id) continue;
		if (param && trigger.param2 != param) continue;
		if (!MatchActor(this, trigger.param1, obj)) continue;
		return true;
	}
	return false;
}

const TriggerEntry* Scriptable::GetMatchingTrigger(unsigned short id, unsigned int notflags) const
{
	for (const auto& trigger : triggers) {
		if (trigger.triggerID != id) continue;
		if (notflags & trigger.flags) continue;
		return &trigger;
	}
	return nullptr;
}

std::string Scriptable::GetName() const
{
	switch (Type) {
		case ST_PROXIMITY: return "Proximity";
		case ST_TRIGGER: return "Trigger";
		case ST_TRAVEL: return "Travel";
		case ST_DOOR: return "Door";
		case ST_CONTAINER: return "Container";
		case ST_AREA: return "Area";
		case ST_GLOBAL: return "Global";
		case ST_ACTOR: return As<Actor>()->GetLongName();
		default: return "NONE";
	}
}

unsigned int Scriptable::GetVisualRange() const
{
	if (core->features.pstStateFlags || Type != ST_ACTOR) {
		// everyone uses the same range
		return VOODOO_VISUAL_RANGE;
	}
	return static_cast<const Actor*>(this)->GetStat(IE_VISUALRANGE);
}

bool Scriptable::TimerActive(ieDword ID)
{
	const auto& tit = scriptTimers.find(ID);
	if (tit == scriptTimers.end()) {
		return false;
	}
	return tit->second > core->GetGame()->GameTime;
}

bool Scriptable::TimerExpired(ieDword ID)
{
	const auto& tit = scriptTimers.find(ID);
	if (tit == scriptTimers.end()) {
		return false;
	}
	if (tit->second <= core->GetGame()->GameTime) {
		// expired timers become inactive after being checked
		scriptTimers.erase(tit);
		return true;
	}
	return false;
}

void Scriptable::StartTimer(ieDword ID, ieDword expiration)
{
	ieDword newTime = core->GetGame()->GameTime + expiration * core->Time.defaultTicksPerSec;
	const auto& tit = scriptTimers.find(ID);
	if (tit != scriptTimers.end()) {
		tit->second = newTime;
		return;
	}
	scriptTimers.emplace(ID, newTime);
}

// ---- Actor, the parts the script engine reads so far

bool Actor::OverrideActions()
{
	const Game* game = core->GetGame();
	if (game->StateOverrideFlag && game->StateOverrideTime) return false;
	// charm, berserk, confusion and feeblemind come with effects (stage 10); until then only
	// a creature saved with one of those states can need them
	if (Modified[IE_STATE_ID] & (STATE_CHARMED | STATE_BERSERK | STATE_CONFUSED | STATE_FEEBLE)) {
		ReportUnported("Actor::OverrideActions");
	}
	return false;
}

void Actor::IdleActions(bool /*nonidle*/)
{
	// bored and idle sounds, looking around, the cleric/druid "follows" (stage 9)
}

int Actor::GetXPLevel(int /*modified*/) const
{
	ReportUnported("Actor::GetXPLevel (multiclass)");
	return int(GetStat(IE_LEVEL));
}

int Actor::GetTotalAC() const
{
	ReportUnported("Actor::AC.GetTotal");
	return int(GetStat(IE_ARMORCLASS));
}

bool Actor::SetBase(unsigned int StatIndex, ieDword Value)
{
	if (StatIndex >= MAX_STATS) {
		return false;
	}
	ieDword diff = Modified[StatIndex] - BaseStats[StatIndex];
	BaseStats[StatIndex] = Value;
	SetStat(StatIndex, Value + diff, 1);
	return true;
}

bool Actor::SetBaseBit(unsigned int StatIndex, ieDword Value, bool setreset)
{
	if (StatIndex >= MAX_STATS) {
		return false;
	}
	if (setreset) {
		BaseStats[StatIndex] |= Value;
	} else {
		BaseStats[StatIndex] &= ~Value;
	}
	if (setreset) {
		SetStat(StatIndex, Modified[StatIndex] | Value, 1);
	} else {
		SetStat(StatIndex, Modified[StatIndex] & ~Value, 1);
	}
	return true;
}

bool Actor::SetStat(unsigned int StatIndex, ieDword Value, int pcf)
{
	if (StatIndex >= MAX_STATS) {
		return false;
	}
	if (pcf && Modified[StatIndex] != Value) {
		ReportUnported("Actor::SetStat post-change functions");
	}
	Modified[StatIndex] = Value;
	return true;
}

int Actor::NewBase(unsigned int StatIndex, ieDword ModifierValue, ieDword ModifierType)
{
	int oldmod = BaseStats[StatIndex];

	switch (ModifierType) {
		case MOD_ADDITIVE:
			//flat point modifier
			SetBase(StatIndex, BaseStats[StatIndex] + ModifierValue);
			break;
		case MOD_ABSOLUTE:
			//straight stat change
			SetBase(StatIndex, ModifierValue);
			break;
		case MOD_PERCENT:
			//percentile
			SetBase(StatIndex, BaseStats[StatIndex] * ModifierValue / 100);
			break;
		case MOD_MULTIPLICATIVE:
			SetBase(StatIndex, BaseStats[StatIndex] * ModifierValue);
			break;
		case MOD_DIVISIVE:
			if (ModifierValue == 0) {
				Log(LogLevel::Error, "Actor", "Invalid modifier value (0) passed to NewBase: {} ({})!", ModifierType, GetScriptName());
				break;
			}
			SetBase(StatIndex, BaseStats[StatIndex] / ModifierValue);
			break;
		case MOD_MODULUS:
			if (ModifierValue == 0) {
				Log(LogLevel::Error, "Actor", "Invalid modifier value (0) passed to NewBase: {} ({})!", ModifierType, GetScriptName());
				break;
			}
			SetBase(StatIndex, BaseStats[StatIndex] % ModifierValue);
			break;
		case MOD_LOGAND:
			SetBase(StatIndex, BaseStats[StatIndex] && ModifierValue);
			break;
		case MOD_LOGOR:
			SetBase(StatIndex, BaseStats[StatIndex] || ModifierValue);
			break;
		case MOD_BITAND:
			SetBase(StatIndex, BaseStats[StatIndex] & ModifierValue);
			break;
		case MOD_BITOR:
			SetBase(StatIndex, BaseStats[StatIndex] | ModifierValue);
			break;
		case MOD_INVERSE:
			SetBase(StatIndex, !BaseStats[StatIndex]);
			break;
		default:
			Log(LogLevel::Error, "Actor", "Invalid modifier type passed to NewBase: {} ({})!", ModifierType, GetScriptName());
	}
	return BaseStats[StatIndex] - oldmod;
}

ieDword Actor::GetActiveClass() const
{
	if (!(Modified[IE_MC_FLAGS] & MC_WAS_ANY)) {
		return Modified[IE_CLASS];
	}
	ReportUnported("Actor::GetActiveClass (dual-classed)");
	return Modified[IE_CLASS];
}

int Actor::GetClassLevel(const char* which) const
{
	ReportUnported((std::string("Actor::Get") + which + "Level").c_str());
	return 0;
}

ieDword Actor::GetClassMask() const
{
	ReportUnported("Actor::GetClassMask");
	return 0;
}

std::string Actor::dump() const
{
	return std::format("Actor {} ({}) at {},{}\n", GetScriptName().view(), LongName, Pos.x, Pos.y);
}

} // namespace ie
