// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/GameScript/Matching.h and the GSUtils parts the runtime needs: finding the
// scriptables an Object names, copying actions, and building actions from text.
#pragma once

#include "GameScript.h"

namespace ie {

class Scriptable;

Scriptable* GetScriptableFromObject(Scriptable* Sender, const Object* oC, int gaFlags = 0, bool anyone = false);
Scriptable* GetScriptableFromObject(Scriptable* Sender, const Trigger* parameters, int gaFlags = 0);
Scriptable* GetScriptableFromObject(Scriptable* Sender, const Holder<Action>& parameters, int gaFlags = 0);
Scriptable* GetScriptableFromObject2(Scriptable* Sender, const Holder<Action>& parameters, int gaFlags = 0);
bool MatchActor(const Scriptable* Sender, ieDword ID, const Object* oC);

Holder<Object> ObjectCopy(const Object* object);
Holder<Action> ParamCopy(const Holder<Action>& parameters);
Holder<Action> ParamCopyNoOverride(const Holder<Action>& parameters);

// ParseText.cpp
Holder<Action> GenerateAction(std::string string);
Holder<Trigger> GenerateTrigger(std::string string);

} // namespace ie
