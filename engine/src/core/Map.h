// SPDX-License-Identifier: GPL-2.0-or-later
// The navigation half of GemRB's Map: the area's TileProps, the actors standing on it,
// the traversability cache, and the per-tick movement update (Map::UpdateScripts'
// backoff / DoStepForActor loop). Scripts, triggers and the rest of Map come later.
#pragma once

#include "Variables.h"
#include "Actor.h"
#include "Interface.h"
#include "TileMap.h"
#include "TileProps.h"
#include "TraversabilityCache.h"

#include <vector>

namespace ie {

class AreaFog;

// GemRB's Map is a Scriptable (ST_AREA): the area script, its variables (MYAREA and
// ARxxxx scopes) and its global id all come from there
class Map : public Scriptable {
public:
	explicit Map(TileProps props);
	~Map();
	Map(const Map&) = delete;
	Map& operator=(const Map&) = delete;

	TileProps tileProps;
	// Map::GetScriptRef: the area resref is the Map's script name
	ResRef GetScriptRef() const { return ResRef(GetScriptName()); }
	void SetAreaRef(const ResRef& ref)
	{
		SetScriptName(ieVariable(ref.Str()));
		// AREImporter: reset MasterArea, since the script name wasn't available in the constructor
		MasterArea = core->GetGame()->MasterArea(ref);
	}
	bool MasterArea = false;
	std::string dump() const override;
	// Map::UpdateTraversabilityCache / GetTraversabilityCacheData / GetAllActors
	bool UpdateTraversabilityCache() { return traversabilityCache.Update(); }
	TraversabilityCache::Data_t& GetTraversabilityCacheData() { return traversabilityCache.GetData(); }
	const std::vector<Actor*>& GetAllActors() const { return actors; }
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
	// Map::AddContainer
	Container* AddContainer(const ieVariable& Name, unsigned short cType, const std::shared_ptr<Gem_Polygon>& outline);
	// Map::ResetStencilViewport: GemRB rebuilds its screen stencil after a wall toggles;
	// our per-object stencils compare their wall lists each frame, so nothing to do
	void ResetStencilViewport() const {}
	// Map::GetActorsInRect
	std::vector<Actor*> GetActorsInRect(const Region& rgn, int excludeFlags) const;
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
