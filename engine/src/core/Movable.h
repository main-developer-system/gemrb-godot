// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Scriptable/Movable: walking a path, turning, bumping and being bumped.
//
// GemRB's Movable sits on Selectable and Scriptable and reaches into Actor for stats,
// speed and bump rules. Until the Actor port (stage 9) those pieces live here, named
// as in GemRB, and the Map side is Map. Paths come from GemRB's PathFinderScheduler:
// worker threads compute them and DoStep collects them, as in GemRB.
#pragma once

#include "Orientation.h"
#include "PathFinder.h"
#include "PathFinderRequest.h"
#include "Region.h"
#include "Scriptable.h"
#include "TraversabilityCache.h"
#include "CharAnimations.h"
#include "CreFile.h"
#include "ie_stats.h"
#include "ie_types.h"

#include <array>

namespace ie {

class Map;
class Movable;

// Actor.h
#define MAX_PATH_TRIES      8
#define MAX_BUMP_BACK_TRIES 16
#define MAX_RAND_WALK       10
#define DNJ_FIT             1
#define DNJ_UNHINDERED      2
#define DNJ_BIRD            (DNJ_FIT | DNJ_UNHINDERED)

#define DNJ_JUMP      4
// Actor.h GetActor/ValidTarget flags
#define GA_DEFAULT        0
#define GA_TALK           1
#define GA_ATTACK         2
#define GA_SPELL          3
#define GA_DEFEND         4
#define GA_PICK           5
#define GA_ACTION         15
#define GA_SELECT         16
#define GA_NO_DEAD        32
#define GA_POINT          64
#define GA_NO_HIDDEN      128
#define GA_NO_ALLY        256
#define GA_NO_ENEMY       512
#define GA_NO_NEUTRAL     1024
#define GA_NO_SELF        2048
#define GA_NO_LOS         4096
#define GA_DETECT         8192
#define GA_NO_UNSCHEDULED 16384
#define GA_ONLY_BUMPABLE  32768
#define GA_CAN_BUMP       65536
#define GA_BIGBAD         131072

// GemRB MovementState, see the long comment in GemRB's Movable.h
enum class MovementState {
	NoMovement,
	FindPathScheduled,
	PathSearchFailed,
	Moving,
};

class Movable : public Scriptable, public TraversabilityActor {
public:
	explicit Movable(ScriptableType type = ST_ACTOR) : Scriptable(type) {}
	Movable(const Movable&) = delete;
	Movable& operator=(const Movable&) = delete;
	~Movable() override;

	// ---- Scriptable / Selectable / Actor state the movement code reads
	int circleSize = 1;
	ieDword appearance = 0xffffff; // Actor::appearance: the hours it is on the map
	std::array<ieDword, MAX_STATS> Modified {}; // Actor::Modified (no effects yet: the base stats)
	ieByte InParty = 0; // Actor::InParty: the party slot, 1 based; 0 if not in the party
	Point Destination;
	Point HomeLocation;
	ieWord maxWalkDistance = 0;

	ieDword GetStat(unsigned int stat) const { return Modified[stat]; }

	// Actor::CalculateSpeedFromRate, BG2's speed: 1500 / movement rate (encumbrance 1 until items)
	int GetSpeed() const;
	// Actor::BlocksSearchMap
	bool BlocksSearchMap() const;
	// Actor::ValidTarget(GA_ONLY_BUMPABLE) and (GA_CAN_BUMP); combatCounter is Game::CombatCounter
	bool IsBumpable() const;
	bool CanBump() const;
	// Actor::Schedule
	bool Schedule(ieDword gametime, bool checkhide) const;
	// Actor::ValidTarget
	bool ValidTarget(int gaFlags, const Scriptable* checker = nullptr) const;
	// Actor::IsInvisibleTo; flags: 1 invisibility, 2 improved invisibility, 4 sanctuary
	bool IsInvisibleTo(const Scriptable* checker, int flags = 1) const;
	// Actor::Immobile (time stop comes with its effect)
	int Immobile() const;
	const CharAnimations* anims = nullptr; // Actor::anims, owned by the Godot actor
	// Selectable::IsOver
	bool IsOver(const Point& p) const;
	int CircleSize2Radius() const { return ie::CircleSize2Radius(circleSize); }

	// TraversabilityActor
	Point TraversabilityPos() const override { return Pos; }
	int TraversabilitySizeCategory() const override { return circleSize; }
	bool TraversabilityBumpable() const override { return IsBumpable(); }
	bool TraversabilityAlive() const override { return !(InternalFlags & (IF_REALLYDIED | IF_JUSTDIED)); }

	// ---- Movable
	MovementState GetMovementState() const { return movementState; }
	bool HasMovementInProgress() const
	{
		return movementState == MovementState::Moving || movementState == MovementState::FindPathScheduled;
	}
	void SetMovementState(MovementState s) { movementState = s; }

	int GetRandomBackoff() const { return randomBackoff; }
	void Backoff();
	void DecreaseBackoff() { randomBackoff--; }

	void ImpedeBumping()
	{
		oldPos = Pos;
		bumped = false;
	}
	void BumpAway(const Movable& bumper, float_t dirX, float_t dirY);
	void BumpBack();
	bool IsBumped() const { return bumped; }
	const Path& GetPath() const { return path; }
	int GetPathTries() const { return pathTries; }
	void IncrementPathTries() { pathTries++; }
	void ResetPathTries() { pathTries = 0; }
	bool IsInMovingStance() const { return StanceID == IE_ANI_WALK || StanceID == IE_ANI_RUN; }
	orient_t GetNextFace() const;
	orient_t GetOrientation() const { return Orientation; }
	unsigned char GetStance() const { return StanceID; }
	void SetStance(unsigned int arg);
	void SetStanceDirect(unsigned int arg) { StanceID = static_cast<unsigned char>(arg); }
	void SetOrientation(orient_t value, bool slow);
	void SetOrientation(const Point& from, const Point& to, bool slow);
	void SetAttackMoveChances(const std::array<ieWord, 3>& amc) { AttackMovements = amc; }
	void DoStep(unsigned int walkScale, ieDword time);
	void AddWayPoint(const Point& Des);
	void ScheduleFindPath(FindPathRequestType InRequestType, const Point& InSource, const Point& InDestination,
			      int InMinDistance, int InOptionalAdditionalFlags = 0);
	void OnPathCalculated(Path&& newPath, const FindPathRequest& pathRequest);
	void RunAwayFrom(const Point& Source, int PathLength, bool noBackAway);
	void MoveLine(int steps, orient_t Orient);
	void WalkTo(const Point& Des, int MinDistance = 0, FindPathRequestType InRequestType = FindPathRequestType::WalkTo);
	// Actor::WalkTo: resets path tries and sets the run flag first
	void WalkTo(const Point& Des, ieDword flags, int MinDistance, FindPathRequestType InRequestType);
	// Actor::NewPath: re-path to Destination after a backoff
	void NewPath();
	void MoveTo(const Point& Des);
	void Stop(int flags = 0) override;
	void ClearPath(bool resetDestination = true);
	FindPathRequestPriority GetFindPathRequestPriority() const { return FindPathRequestPriority::Normal; }
	FindPathRequestId pathRequestId = FindPathRequestId::NullId();
	Point GetMostLikelyPosition() const;

private:
	unsigned char StanceID = IE_ANI_AWAKE;
	orient_t Orientation = S;
	orient_t NewOrientation = S;
	std::array<ieWord, 3> AttackMovements = { 100, 0, 0 };
	MovementState movementState = MovementState::NoMovement;
	Path path;
	Point lastFailedDestination;
	unsigned int prevTicks = 0;
	int bumpBackTries = 0;
	bool pathAbandoned = false;

	ieDword timeStartStep = 0;
	int pathTries = 0;
	int randomBackoff = 0;
	Point oldPos;
	float_t stepFractionX = 0;
	float_t stepFractionY = 0;
	bool bumped = false;
	int pathfindingDistance = 1;
	unsigned int requestedGoalDistance = 0;

	bool AdvancePastReachedStep();
	bool IsOutOfTheWayOf(const Movable& bumper, const Point& cell) const;
	bool FindBumpSpot(const Movable& bumper, float_t dirX, float_t dirY, Point& spot) const;
	void TrimStaleLeadingSteps(Path& newPath, const Point& requestSource) const;
};

// Core.cpp helpers
unsigned int Distance(const Point& p, const Scriptable* b);
unsigned int Distance(const Scriptable* a, const Scriptable* b);
unsigned int SquaredDistance(const Scriptable* a, const Scriptable* b);
unsigned int PersonalDistance(const Point& p, const Scriptable* b);
bool WithinRange(const Scriptable* actor, const Point& dest, int distance);
bool WithinPersonalRange(const Scriptable* actor, const Point& dest, int distance);
float_t Feet2Pixels(int feet, float_t angle);

} // namespace ie
