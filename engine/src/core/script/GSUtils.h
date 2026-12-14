// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// Port of GemRB core/GameScript/GSUtils.h. Declarations whose definitions still wait
// for classes not ported yet are removed by tools/defer_unbuildable.py's companion step
// (see deferred/GSUtils.cpp.txt), so a caller of one is deferred too instead of failing
// to link.
#pragma once

#include "GameScript.h"
#include "Matching.h"
#include "ScriptEngine.h"

#include "../Polygon.h"

namespace ie {

using ieStrRef = ieDword;

// GemRB includes/ie_types.h
enum class DiffMode {
	NO_OPERATION = -1,
	LESS_OR_EQUALS,
	EQUALS,
	LESS_THAN,
	GREATER_THAN,
	GREATER_OR_EQUALS,
	NOT_EQUALS,
	BINARY_LESS_OR_EQUALS, // (left has only bits in right)
	BINARY_MORE_OR_EQUALS, // (left has equal or more bits than right)
	BINARY_INTERSECT, // (left and right has at least one common bit)
	BINARY_NOT_INTERSECT, // (no common bits)
	BINARY_MORE, // left has more bits than right
	BINARY_LESS // left has less bits than right
};

class SrcVector;
struct MouseEvent;
class Inventory;
struct CREItem;

using VarContext = ResRef;

//whoseeswho for GetNearestEnemy:
#define ENEMY_SEES_ORIGIN 1
#define ORIGIN_SEES_ENEMY 2


extern Gem_Polygon** polygons;

// MoveItemCore rvs
enum class MIC {
	Invalid = -2,
	Full,
	NoItem,
	GotItem,
};

// MoveNearerTo flags
enum class MNT {
	None = 0,
	NoRelease = 1,
	FinalDistance = 2,
};

// deferred: int GetReaction(const Actor* target, const Scriptable* Sender);
// deferred: ieWordSigned GetHappiness(const Scriptable* Sender, int reputation);
int GetHPPercent(const Scriptable* Sender);
// deferred: unsigned int StoreCountItems(const ResRef& storeName, const ResRef& itemName);
// deferred: bool StoreHasItemCore(const ResRef& storename, const ResRef& itemname);
// deferred: bool RemoveStoreItem(const ResRef& storeName, const ResRef& itemName, ieDword count = 0);
// deferred: bool HasItemCore(const Inventory* inventory, const ResRef& itemname, ieDword flags, ieDword itemFlags = 0, int negate = 0);
// deferred: void ClickCore(Scriptable* Sender, const MouseEvent& me, int speed);
// deferred: void TransformItemCore(Actor* actor, const Holder<Action>& parameters, bool onlyone);
// deferred: void CreateVisualEffectCore(Actor* target, const ResRef& effect, int iterations);
// deferred: void CreateVisualEffectCore(const Scriptable* Sender, const Point& position, const ResRef& effect, int iterations);
// deferred: void GetPositionFromScriptable(const Scriptable* scr, Point& position, bool trap);
// deferred: void BeginDialog(Scriptable* Sender, const Holder<Action>& parameters, int flags);
// deferred: void ChangeAnimationCore(Actor* src, const ResRef& replacement, bool effect);
// deferred: void PolymorphCopyCore(const Actor* src, Actor* tar);
// deferred: void CreateCreatureCore(Scriptable* Sender, Holder<Action> parameters, int flags);
// deferred: MIC MoveItemCore(Scriptable* Sender, Scriptable* target, const ResRef& resref, int flags, int setflag, int count = 0);
// deferred: void MoveToObjectCore(Scriptable* Sender, Holder<Action> parameters, ieDword flags, bool untilsee);
// deferred: bool CreateItemCore(CREItem* item, const ResRef& resref, int a, int b, int c, ieWord expiry = 0);
// deferred: void AttackCore(Scriptable* Sender, Scriptable* target, int flags);
void HandleBitMod(ieDword& value1, ieDword value2, BitOp opcode);
// deferred: bool ResolveSpellName(ResRef& spellRes, const Holder<Action>& parameter);
// deferred: void ResolveSpellName(ResRef& spellRes, ieDword number);
// deferred: ieDword ResolveSpellNumber(const ResRef& spellRef);
// deferred: bool ResolveItemName(ResRef& itemres, const Actor* act, ieDword Slot);
// deferred: void EscapeAreaCore(Scriptable* Sender, const Point& p, const ResRef& area, const Point& enter, EscapeArea flags, int wait);
void GoNear(Scriptable* Sender, const Point& p);
// deferred: void MoveNearerTo(Scriptable* Sender, const Scriptable* target, int distance, MNT flags = MNT::None);
// deferred: MNT MoveNearerTo(Scriptable* Sender, const Point& p, int distance, MNT flags = MNT::None);

Actor* GetNearestOf(const Map* map, const Actor* origin, int whoseeswho);
Actor* GetNearestEnemyOf(const Map* map, const Actor* origin, int whoseeswho);
void FreeSrc(const SrcVector* poi, const ResRef& key);
SrcVector* LoadSrc(const ResRef& resname);
void SetVariable(Scriptable* Sender, const StringParam& VarName, ieDword value, VarContext Context = {});
void SetPointVariable(Scriptable* Sender, const StringParam& VarName, const Point& point, const VarContext& Context = {});
// deferred: Point GetEntryPoint(const ResRef& areaname, const ResRef& entryname);
//these are used from other plugins
int CanSee(const Scriptable* Sender, const Scriptable* target, bool range, int nodead, bool halveRange = false);
int SeeCore(Scriptable* Sender, const Trigger* parameters, int extraFlags);
bool DiffCore(ieDword a, ieDword b, DiffMode diffMode);
// deferred: void DisplayStringCore(Scriptable* Sender, ieStrRef str, int flags, const char* sound = nullptr);
// deferred: bool CreateMovementEffect(Actor* actor, const ResRef& area, const Point& position, int face);
// deferred: void MoveBetweenAreasCore(Actor* actor, const ResRef& area, const Point& position, int face, bool adjust);
ieDword CheckVariable(const Scriptable* Sender, const StringParam& VarName, VarContext Context = {}, bool* valid = nullptr);
Point CheckPointVariable(const Scriptable* Sender, const StringParam& VarName, const VarContext& Context = {}, bool* valid = nullptr);
bool VariableExists(const Scriptable* Sender, const StringParam& VarName, const VarContext& Context);
Holder<Action> GenerateActionCore(const char* src, const char* str, unsigned short actionID);
Holder<Trigger> GenerateTriggerCore(const char* src, const char* str, int trIndex, int negate);
// deferred: unsigned int GetSpellDistance(const ResRef& spellRes, Scriptable* Sender, const Point& target = Point());
// deferred: unsigned int GetItemDistance(const ResRef& itemres, int header, float_t angle);
// deferred: void AmbientActivateCore(const Scriptable* Sender, const Holder<Action>& parameters, bool flag);
// deferred: void SpellCore(Scriptable* Sender, Holder<Action> parameters, int flags);
// deferred: void SpellPointCore(Scriptable* Sender, Holder<Action> parameters, int flags);
// deferred: Gem_Polygon* GetPolygon2DA(ieDword index);
// deferred: void AddXPCore(const Holder<Action>& parameters, bool divide = false);
// deferred: int NumItemsCore(Scriptable* Sender, const Trigger* parameters);
// deferred: unsigned int NumBouncingSpellLevelCore(Scriptable* Sender, const Trigger* parameters);
// deferred: unsigned int NumImmuneToSpellLevelCore(Scriptable* Sender, const Trigger* parameters);
// deferred: void RunAwayFromCore(Scriptable* Sender, const Holder<Action>& parameters, int flags);
// deferred: void MoveGlobalObjectCore(Scriptable* Sender, const Holder<Action>& parameters, int flags);
int OverrideStatsIDS(int stat);

}

