// SPDX-License-Identifier: GPL-2.0-or-later
// The navigation half of GemRB's Map: the area's TileProps, the actors standing on it,
// the traversability cache, and the per-tick movement update (Map::UpdateScripts'
// backoff / DoStepForActor loop). Scripts, triggers and the rest of Map come later.
#pragma once

#include "Movable.h"
#include "TileProps.h"
#include "TraversabilityCache.h"

#include <vector>

namespace ie {

class AreaFog;

class Map {
public:
	explicit Map(TileProps props);
	Map(const Map&) = delete;
	Map& operator=(const Map&) = delete;

	TileProps tileProps;
	const AreaFog* fog = nullptr; // owned by the Godot area, which builds it from the ARE

	// Map::IsExplored / IsVisible; an area without fog is all explored and visible
	bool IsExplored(const Point& p) const;
	bool IsVisible(const Point& p) const;
	std::vector<Movable*> actors;

	// Map::AddActor / RemoveActor (search map and traversability bookkeeping only)
	void AddActor(Movable* actor, const Point& pos);
	void RemoveActor(Movable* actor);

	// one game tick: GemRB Map::UpdateScripts' movement part, plus Game::Ticks++
	void Tick();

	PathMapFlags GetBlocked(const Point& p) const;
	PathMapFlags GetBlockedInRadius(const Point& p, unsigned int size, bool stopOnImpassable = true) const;
	bool IsWalkableTo(const Point& s, const Point& d, bool actorsAreBlocking, const Movable* caller) const;
	void AdjustPositionNavmap(Point& goal, const Size& radius = Size()) const;
	Movable* GetActor(const Point& p, const Movable* checker) const; // GA_NO_DEAD | GA_NO_UNSCHEDULED | GA_NO_SELF
	// Map::GetActorsInRect
	std::vector<Movable*> GetActorsInRect(const Region& rgn, int excludeFlags) const;
	// Map::JumpActors: actors marked DNJ_JUMP (by a door) move to the nearest free spot
	void JumpActors(bool jump);
	void ClearSearchMapFor(const Movable* actor);
	void BlockSearchMapFor(const Movable* actor);
	PathNode GetLineEnd(const Point& p, int steps, orient_t orient) const;
	void RunAway(const Point& s, const Point& d, int maxPathLength, bool backAway, Movable* caller);

	// PathFinderScheduler::PerformImmediatePathCalculation
	Path FindPath(const FindPathRequest& request, const Movable* instigator);

private:
	std::vector<TraversabilityActor*> cacheActors;
	TraversabilityCache traversabilityCache;
};

} // namespace ie
