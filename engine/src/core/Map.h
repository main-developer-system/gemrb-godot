// SPDX-License-Identifier: GPL-2.0-or-later
// The navigation half of GemRB's Map: the area's TileProps, the actors standing on it,
// the traversability cache, and the per-tick movement update (Map::UpdateScripts'
// backoff / DoStepForActor loop). Scripts, triggers and the rest of Map come later.
#pragma once

#include "Variables.h"
#include "Actor.h"
#include "TileMap.h"
#include "TileProps.h"
#include "TraversabilityCache.h"

#include <vector>

namespace ie {

class AreaFog;

class Map {
public:
	explicit Map(TileProps props);
	~Map();
	Map(const Map&) = delete;
	Map& operator=(const Map&) = delete;

	TileProps tileProps;
	ResRef areaName;  // GemRB keeps the area resref as the Map's script name
	ieVarsMap locals; // the area's variables (MYAREA and ARxxxx scopes)
	const AreaFog* fog = nullptr; // owned by the Godot area, which builds it from the ARE

	// Map::IsExplored / IsVisible; an area without fog is all explored and visible
	bool IsExplored(const Point& p) const;
	bool IsVisible(const Point& p) const;
	std::vector<Actor*> actors;
	std::unique_ptr<TileMap> TMap = std::make_unique<TileMap>();

	// Map::AddActor / RemoveActor (search map and traversability bookkeeping only)
	void AddActor(Actor* actor, const Point& pos);
	void RemoveActor(Actor* actor);
	TileMap* GetTileMap() const { return TMap.get(); }

	// Map actor lookups. "any" also counts the party; without it only the area's own
	// creatures (GemRB: !IsInExtendedParty)
	int GetActorCount(bool any) const;
	Actor* GetActor(int index, bool any) const;
	Actor* GetActor(const ieVariable& name, int flags) const;
	Actor* GetActorByGlobalID(ieDword objectID) const;
	Scriptable* GetScriptableByGlobalID(ieDword objectID);
	Scriptable* GetScriptByGlobalID(ieDword objectID) { return GetScriptableByGlobalID(objectID); }

	// one game tick: GemRB Map::UpdateScripts' movement part, plus Game::Ticks++
	void Tick();

	bool IsVisibleLOS(const Point& s, const Point& d) const;
	bool IsVisibleLOS(const SearchmapPoint& s, const SearchmapPoint& d) const;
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
