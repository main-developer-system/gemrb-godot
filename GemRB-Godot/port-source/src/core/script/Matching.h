// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/GameScript/Matching.h and the GSUtils parts the runtime needs: finding the
// scriptables an Object names, copying actions, and building actions from text.
#pragma once

#include "GameScript.h"
#include "Targets.h"

namespace ie {

class Actor;
class Map;
class Scriptable;
class TileMap;

enum class GroupType {
	Enemy,
	PC,
	Neutral, // has no enemies
};

Targets* GetAllObjects(const Map* map, Scriptable* Sender, const Object* oC, int ga_flags, bool anyone = false);
Targets* GetAllObjects(const Map* map, Scriptable* Sender, const Trigger* parameters, int gaFlags);
Targets* GetAllObjects(const Map* map, Scriptable* Sender, const Holder<Action>& parameters, int gaFlags);
Targets* GetAllActors(Scriptable* Sender, int ga_flags);
Scriptable* GetStoredActorFromObject(Scriptable* Sender, const Holder<Action>& parameters, int gaFlags = 0);
Scriptable* GetStoredActorFromObject(Scriptable* Sender, const Object* oC, int ga_flags = 0, bool anyone = false);
Scriptable* GetActorObject(const TileMap* TMap, const ieVariable& name);

Targets* GetMyTarget(const Scriptable* Sender, const Actor* actor, Targets* parameters, int ga_flags);
Targets* XthNearestOf(Targets* parameters, int count, int ga_flags);
Targets* XthNearestDoor(Targets* parameters, unsigned int count);
Targets* XthNearestEnemyOf(Targets* parameters, int count, int gaFlags, bool farthest = false);
Targets* ClosestEnemySummoned(const Scriptable* origin, Targets* parameters, int ga_flags);
Targets* XthNearestEnemyOfType(const Scriptable* origin, Targets* parameters, unsigned int count, int ga_flags);
Targets* XthNearestMyGroupOfType(const Scriptable* origin, Targets* parameters, unsigned int count, int ga_flags);
int GetObjectCount(Scriptable* Sender, const Trigger* parameters);
int GetObjectCount(Scriptable* Sender, const Object* oC, bool anyone = false);
int GetObjectLevelCount(Scriptable* Sender, const Trigger* parameters);

// GSUtils
bool IsInObjectRect(const Point& pos, const Region& rect);
GroupType GetGroup(const Actor* actor);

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
