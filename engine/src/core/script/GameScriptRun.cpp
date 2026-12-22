// SPDX-License-Identifier: GPL-2.0-or-later
// Port of GemRB GameScript.cpp's runtime: GameScript (Update, EvaluateAllBlocks,
// ExecuteString/EvaluateString, ExecuteAction with ActionOverride), Condition, Trigger,
// ResponseSet and Response evaluation, and GSUtils' ObjectCopy/ParamCopy.
#include "GameScript.h"

#include "Matching.h"
#include "ScriptEngine.h"

#include "../Actor.h"
#include "../Common.h"
#include "../GameControl.h"
#include "../Interface.h"
#include "../Scriptable.h"
#include "../ie_stats.h"

#include <cassert>

namespace ie {

GameScript::GameScript(const ResRef& resref, Scriptable* MySelf, int ScriptLevel, bool AIScript)
	: MySelf(MySelf), Name(resref), scriptlevel(ScriptLevel)
{
	scriptHolder = LoadScript(Name, AIScript);
	script = scriptHolder.get();
}

GameScript::~GameScript() = default;

/*
 * if you pass non-NULL parameters, continuing is set to whether we Continue()ed
 * (should start false and be passed to next script's Update),
 * and done is set to whether we processed a block without Continue()
 *
 * NOTE: After calling, callers should deallocate this object if `dead==true`.
 */
bool GameScript::Update(bool* continuing, bool* done)
{
	if (!MySelf) return false;
	if (!script) return false;
	if (!(MySelf->GetInternalFlag() & IF_ACTIVE)) {
		return false;
	}

	bool continueExecution = false;
	if (continuing) continueExecution = *continuing;

	RandomNumValue = RAND<int>();
	for (size_t a = 0; a < script->responseBlocks.size(); a++) {
		auto rB = script->responseBlocks[a];
		if (!rB->condition->Evaluate(MySelf)) {
			continue;
		}

		// if this isn't a continue-d block, we have to clear the queue
		// we cannot clear the queue and cannot execute the new block
		// if we already have stuff on the queue!
		if (!continueExecution) {
			if (MySelf->GetCurrentAction() || MySelf->GetNextAction()) {
				if (MySelf->GetInternalFlag() & IF_NOINT) {
					if (done) *done = true;
					return false;
				}

				if (lastResponseBlock == a) {
					// don't interrupt if the already running block still matches
					// - bg2 *does* need this (ar1516 irenicus fight doesn't work properly otherwise)
					// - iwd2 targos goblins misbehave without it (gemrb issue 344)
					if (done) *done = true;
					return false;
				}

				// movetoobjectfollow would break if this isn't called; the IE clears the path too
				MySelf->Stop();
			}
			lastResponseBlock = a;
		}
		running = true;
		continueExecution = rB->responseSet->Execute(MySelf) != 0;
		running = false;
		if (continuing) *continuing = continueExecution;
		if (!continueExecution) {
			if (done) *done = true;
			return true;
		}
	}
	return continueExecution;
}

std::string GameScript::DescribeMatches() const
{
	if (!script) return "not found";
	std::string out = std::to_string(script->responseBlocks.size()) + " blocks, last run " + std::to_string(int(lastResponseBlock)) + ", matching:";
	for (size_t a = 0; a < script->responseBlocks.size(); a++) {
		if (script->responseBlocks[a]->condition->Evaluate(MySelf)) out += " " + std::to_string(a);
	}
	return out;
}

// IE simply takes the first action's object for cutscene object
// then adds these actions to its queue:
// SetInterrupt(false), <actions>, SetInterrupt(true)
void GameScript::EvaluateAllBlocks(bool testConditions)
{
	if (!MySelf || !(MySelf->GetInternalFlag() & IF_ACTIVE) || !script) {
		return;
	}

	// pst and ee StartCutSceneEx don't skip trigger evaluation when the second param is set
	if (testConditions) {
		for (const auto& rB : script->responseBlocks) {
			if (!rB->condition || !rB->responseSet) continue;
			if (rB->condition->Evaluate(MySelf)) {
				rB->responseSet->Execute(MySelf);
			}
		}
		return;
	}

	// this is the original IE behaviour:
	// cutscenes don't evaluate conditions - they just choose the
	// first response, take the object from the first action,
	// and then add the actions to that object's queue.
	for (const auto& rB : script->responseBlocks) {
		const ResponseSet* rS = rB->responseSet.get();
		if (rS->responses.empty()) continue;

		auto response = rS->responses[0];
		if (response->actions.empty()) continue;

		auto action = response->actions[0];
		Scriptable* target = GetScriptableFromObject(MySelf, action->objects[1].get());
		if (!target) {
			Log(LogLevel::Error, "GameScript", "Failed to find CutSceneID target!");
			if (InDebugMode(DebugMode::CUTSCENE) && action->objects[1]) {
				action->objects[1]->dump();
			}
			continue;
		}

		// save the target in case it selfdestructs and we need to manually exit the cutscene
		core->SetCutSceneRunner(target);

		// the original first queued them all similarly to DialogHandler::DialogChoose
		if (target->Type != ST_ACTOR) {
			Holder<Action> interrupt = GenerateAction("SetInterrupt(FALSE)");
			response->actions.insert(response->actions.begin(), interrupt);
			interrupt = GenerateAction("SetInterrupt(TRUE)");
			response->actions.push_back(std::move(interrupt));
		}
		response->Execute(target);

		// NOTE: this will break blocking instants, if there are any
		target->ReleaseCurrentAction();
	}
}

void GameScript::ExecuteString(Scriptable* Sender, std::string string)
{
	if (string.empty()) return;
	Holder<Action> act = GenerateAction(std::move(string));
	if (!act) return;
	Sender->AddActionInFront(std::move(act));
}

// This must return integer because Or(3) returns 3
int GameScript::EvaluateString(Scriptable* Sender, const char* String)
{
	if (String[0] == 0) return 0;
	Holder<Trigger> tri = GenerateTrigger(String);
	if (tri) {
		return tri->Evaluate(Sender);
	}
	return 0;
}

bool Condition::Evaluate(Scriptable* Sender) const
{
	int ORcount = 0;
	unsigned int result = 0;
	bool subresult = true;

	if (triggers.empty()) {
		return true;
	}

	for (const auto& tR : triggers) {
		// do not evaluate triggers in an Or() block if one of them
		// was already True() ... but this sane approach was only used in iwd2!
		if (!core->features.efficientOr || !ORcount || !subresult) {
			result = unsigned(tR->Evaluate(Sender));
		}
		if (result > 1) {
			// we started an Or() block
			if (ORcount) {
				Log(LogLevel::Warning, "GameScript", "Unfinished OR block encountered! 1");
				if (!subresult) {
					return false;
				}
			}
			ORcount = int(result);
			subresult = false;
			continue;
		}
		if (ORcount) {
			subresult |= (result != 0);
			if (--ORcount) {
				continue;
			}
			result = subresult;
		}
		if (!result) {
			return false;
		}
	}
	if (ORcount) {
		Log(LogLevel::Warning, "GameScript", "Unfinished OR block encountered! 2");
		return subresult;
	}
	return true;
}

static std::string TriggerName(unsigned short id)
{
	int idx = triggersTable->FindValue(id);
	if (idx < 0) idx = triggersTable->FindValue(id | 0x4000);
	return idx < 0 ? std::string() : triggersTable->GetStringIndex(size_t(idx));
}

/* this may return more than a boolean, in case of Or(x) */
int Trigger::Evaluate(Scriptable* Sender) const
{
	if (triggerID >= MAX_TRIGGERS) {
		Log(LogLevel::Error, "GameScript", "Corrupted (too high) trigger code: {}", triggerID);
		return 0;
	}
	TriggerFunction func = triggers[triggerID];
	if (!func) {
		triggers[triggerID] = GameScript::False;
		Log(LogLevel::Warning, "GameScript", "Unhandled trigger code: {:#x} {}", triggerID, TriggerName(triggerID));
		return 0;
	}
	if (senderObject) {
		Sender = GetScriptableFromObject(Sender, senderObject.get());
		if (!Sender) {
			return 0;
		}
	}
	ScriptDebugLog(DebugMode::TRIGGERS, "Executing trigger code: {:#x} {} (Sender: {} / {})", triggerID, TriggerName(triggerID),
		       Sender->GetScriptName().view(), Sender->GetName());

	int ret = func(Sender, this);
	if (flags & TF_NEGATE) {
		return !ret;
	}
	// ideally we'd set LastTrigger here, but we need the resolved target object
	return ret;
}

int ResponseSet::Execute(Scriptable* Sender)
{
	switch (responses.size()) {
		case 0: return 0;
		case 1: return responses[0]->Execute(Sender);
		default: break;
	}

	// ees added a switch-case mode with the Switch trigger
	if (Sender->weightsAsCases) {
		for (const auto& response : responses) {
			if (response->weight == Sender->weightsAsCases) {
				Sender->weightsAsCases = 0;
				return response->Execute(Sender);
			}
		}
		Sender->weightsAsCases = 0;
	} else {
		int randWeight = 0;
		int maxWeight = 0;
		for (const auto& response : responses) {
			maxWeight += response->weight;
		}
		if (maxWeight) {
			randWeight = RAND(0, maxWeight - 1);
		}
		for (const auto& response : responses) {
			if (response->weight > randWeight) {
				return response->Execute(Sender);
			}
			randWeight -= response->weight;
		}
	}
	return 0;
}

// continue is effective only as the last action in the block
// in iwd2, unlike the rest, instants do get immediately executed
// (if continue will be used, this happens regardless of the queue)
// we know in bg2 this is not the case (c829de45), hence people getting confused why
// SetGlobal calls don't affect conditions after their block was continued from
int Response::Execute(Scriptable* Sender)
{
	const bool startActive = core->features.startActive;
	int ret = 0; // continue or not
	if (actions.empty()) return ret;

	bool iwd2 = core->features.efficientOr;
	Holder<Action> last = actions.back();
	bool hasContinue = false;
	if (iwd2 && actionflags[last->actionID] & AF_CONTINUE) {
		hasContinue = true;
	}

	for (size_t i = 0; i < actions.size(); i++) {
		Holder<Action> aC = actions[i];
		bool iwd2Instant = hasContinue && actionflags[aC->actionID] & AF_SCR_INSTANT;
		if ((actionflags[aC->actionID] & AF_MASK) == AF_IMMEDIATE || iwd2Instant) {
			// mimicking AddAction
			Sender->SetInternalFlag(IF_ACTIVE, BitOp::OR);
			if (startActive) Sender->SetInternalFlag(IF_IDLE, BitOp::NAND);
			GameScript::ExecuteAction(Sender, std::move(aC));
			ret = 0;
		} else if ((actionflags[aC->actionID] & AF_MASK) == AF_NONE) {
			Sender->AddAction(std::move(aC));
			ret = 0;
		} else if ((actionflags[aC->actionID] & AF_MASK) == AF_MASK) {
			// covers also AF_CONTINUE, since Continue, the only user, also has AF_IMMEDIATE
			ret = 1;
		}
	}
	return ret;
}

static std::string ActionText(int actionID)
{
	int idx = actionsTable->FindValue(actionID);
	return std::format("Action: {} {}\n", actionID, idx < 0 ? std::string() : actionsTable->GetStringIndex(size_t(idx)));
}

static void HandleActionOverride(Scriptable* target, const Holder<Action>& aC)
{
	auto newAction = ParamCopyNoOverride(aC);
	// mark the target action, so other ActionOverrides don't clear it
	newAction->flags |= ACF_OVERRIDE;

	if (core->features.clearingActionOverride) {
		// bg2, but not iwd2, clears the previous non-actionoverriden actions in the queue
		target->ClearActions(1);
	} else if (core->features.rules3ed) { // iwd2
		if (target->CurrentActionInterruptible) {
			target->ReleaseCurrentAction();
		}
	} else { // for all the games we don't understand fully yet
		target->ReleaseCurrentAction();
	}

	target->AddAction(std::move(newAction));
	if (!(actionflags[aC->actionID] & AF_INSTANT)) {
		assert(target->GetNextAction());
		// there are plenty of places where it's vital that ActionOverride is not interrupted,
		// so make double sure it doesn't happen
		target->CurrentActionInterruptible = false;
	}
}

static bool CheckSleepException(const Scriptable* sender, int actionID)
{
	const Actor* actor = Scriptable::As<Actor>(sender);
	if (!actor) return false;
	if (actionflags[size_t(actionID)] & AF_SLEEP) return false;

	// action is not in actsleep.ids, so better be awake
	return actor->GetStat(IE_STATE_ID) & STATE_SLEEP;
}

// allow only instants to run on dead actors
static bool CheckDeadException(const Scriptable* sender, int actionID)
{
	const Actor* actor = Scriptable::As<Actor>(sender);
	if (!actor) return false;
	if (!(actor->GetStat(IE_STATE_ID) & STATE_DEAD)) return false;

	// original also required AF_SLEEP, but we're probably fine without
	if (actionflags[size_t(actionID)] & AF_INSTANT) return false;
	return true;
}

void GameScript::ExecuteAction(Scriptable* Sender, Holder<Action> aC)
{
	int actionID = aC->actionID;

	// reallow area scripts after us, if they were disabled
	if (aC->flags & ACF_REALLOW_SCRIPTS) {
		core->GetGameControl()->SetDialogueFlags(DF_POSTPONE_SCRIPTS, BitOp::NAND);
	}

	// check for ActionOverride
	// actions use the second and third object, so this is only set when overridden (see GenerateActionCore)
	const Object* overrider = aC->objects[0].get();
	if (overrider) {
		Scriptable* scr = GetScriptableFromObject(Sender, overrider);
		if (CheckDeadException(scr, actionID)) {
			scr = GetScriptableFromObject(Sender, overrider, GA_NO_DEAD);
		}
		Sender->ReleaseCurrentAction();

		if (scr) {
			if (CheckSleepException(scr, actionID)) {
				ScriptDebugLog(DebugMode::ACTIONS, "Sender {} tried to run ActionOverride on a sleeping {} with incompatible action {}",
					       Sender->GetScriptName().view(), scr->GetScriptName().view(), actionID);
				return;
			}
			ScriptDebugLog(DebugMode::ACTIONS, "Sender {} ran ActionOverride on {}", Sender->GetScriptName().view(), scr->GetScriptName().view());
			HandleActionOverride(scr, aC);
		} else {
			// skip showing errors when party size is lower than the (original) max
			bool pc = overrider->objectFilters[0] >= 21 && overrider->objectFilters[0] < 27; // Player2-Player6
			if (!pc) {
				Log(LogLevel::Error, "GameScript", "ActionOverride failed for object and action: ");
				overrider->dump();
				aC->dump();
			}
		}
		return;
	}
	if (CheckSleepException(Sender, actionID)) {
		ScriptDebugLog(DebugMode::ACTIONS, "Sleeping sender {} tried to run non-compatible action {}", Sender->GetScriptName().view(), actionID);
		Sender->ReleaseCurrentAction();
		return;
	}
	if (InDebugMode(DebugMode::ACTIONS)) {
		Log(LogLevel::Warning, "GameScript", "{}Sender: {}\n", ActionText(actionID), Sender->GetScriptName().view());
	}

	ActionFunction func = actions[size_t(actionID)];
	if (!func) {
		actions[size_t(actionID)] = NoAction;
		Log(LogLevel::Warning, "GameScript", "Unknown {}", ActionText(actionID));
		Sender->ReleaseCurrentAction();
		return;
	}

	// turning off interruptible flag
	// uninterruptible actions will set it back
	if (Sender->Type == ST_ACTOR) {
		Sender->Activate();
		if (actionflags[size_t(actionID)] & AF_ALIVE && Sender->GetInternalFlag() & IF_STOPATTACK) {
			Log(LogLevel::Warning, "GameScript", "Aborted action due to death!");
			Sender->ReleaseCurrentAction();
			return;
		}
	}
	func(Sender, std::move(aC));

	// don't bother with special flow control actions
	if (actionflags[size_t(actionID)] & AF_IMMEDIATE) {
		return;
	}

	// Releasing nonblocking actions, blocking actions will release themselves
	if (!(actionflags[size_t(actionID)] & AF_BLOCKING)) {
		Sender->ReleaseCurrentAction();
	}
}

// ---- GSUtils

Holder<Object> ObjectCopy(const Object* object)
{
	if (!object) return nullptr;
	Holder<Object> newObject = MakeHolder<Object>();
	newObject->objectName = object->objectName;
	std::copy(std::begin(object->objectFields), std::end(object->objectFields), newObject->objectFields);
	std::copy(std::begin(object->objectFilters), std::end(object->objectFilters), newObject->objectFilters);
	newObject->objectRect = object->objectRect;
	return newObject;
}

Holder<Action> ParamCopy(const Holder<Action>& parameters)
{
	Holder<Action> newAction = Action::MakeAction();
	newAction->actionID = parameters->actionID;
	newAction->int0Parameter = parameters->int0Parameter;
	newAction->int1Parameter = parameters->int1Parameter;
	newAction->int2Parameter = parameters->int2Parameter;
	newAction->pointParameter = parameters->pointParameter;
	newAction->string0Parameter = parameters->string0Parameter;
	newAction->string1Parameter = parameters->string1Parameter;
	for (size_t c = 0; c < 3; c++) {
		newAction->objects[c] = ObjectCopy(parameters->objects[c].get());
	}
	return newAction;
}

Holder<Action> ParamCopyNoOverride(const Holder<Action>& parameters)
{
	Holder<Action> newAction = Action::MakeAction();
	newAction->actionID = parameters->actionID;
	newAction->int0Parameter = parameters->int0Parameter;
	newAction->int1Parameter = parameters->int1Parameter;
	newAction->int2Parameter = parameters->int2Parameter;
	newAction->pointParameter = parameters->pointParameter;
	newAction->string0Parameter = parameters->string0Parameter;
	newAction->string1Parameter = parameters->string1Parameter;
	newAction->objects[0] = nullptr;
	newAction->objects[1] = ObjectCopy(parameters->objects[1].get());
	newAction->objects[2] = ObjectCopy(parameters->objects[2].get());
	return newAction;
}

} // namespace ie

namespace ie {

std::string Trigger::dump() const
{
	std::string buffer = std::format("Trigger: {}\nInt parameters: {} {} {}\nPoint: {},{}\nString0: {}\nString1: {}\n", triggerID,
					  int0Parameter, int1Parameter, int2Parameter, pointParameter.x, pointParameter.y,
					  string0Parameter.view(), string1Parameter.view());
	buffer += objectParameter ? objectParameter->dump(false) : std::string("No object\n");
	Log(LogLevel::Debug, "GameScript", "{}", buffer);
	return buffer;
}

std::string Action::dump() const
{
	std::string buffer = std::format("Int0: {}, Int1: {}, Int2: {}\nString0: {}, String1: {}\nPoint: {},{}\n", int0Parameter,
					  int1Parameter, int2Parameter, string0Parameter.view(), string1Parameter.view(),
					  pointParameter.x, pointParameter.y);
	for (size_t i = 0; i < 3; i++) {
		if (objects[i]) {
			buffer += std::format("{}. ", i + 1) + objects[i]->dump(false);
		} else {
			buffer += std::format("{}. Object - NULL\n", i + 1);
		}
	}
	buffer += std::format("RefCount: {}\tactionID: {}\n", shared_from_this().use_count() - 1, actionID);
	Log(LogLevel::Debug, "GameScript", "{}", buffer);
	return buffer;
}

} // namespace ie
