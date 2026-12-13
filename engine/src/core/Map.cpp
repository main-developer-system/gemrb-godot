// SPDX-License-Identifier: GPL-2.0-or-later
#include "Map.h"

#include "AreaFog.h"
#include "Interface.h"

#include "Geometry.h"

#include <algorithm>

namespace ie {

Map::Map(TileProps props)
	: tileProps(std::move(props)), traversabilityCache(&tileProps, &cacheActors)
{
}

void Map::AddActor(Movable* actor, const Point& pos)
{
	actor->area = this;
	actor->SetPos(pos);
	actor->Destination = pos;
	actor->ImpedeBumping();
	actors.push_back(actor);
	cacheActors.push_back(actor);
	if (actor->BlocksSearchMap()) {
		BlockSearchMapFor(actor);
	}
}

void Map::RemoveActor(Movable* actor)
{
	ClearSearchMapFor(actor);
	actors.erase(std::remove(actors.begin(), actors.end(), actor), actors.end());
	cacheActors.erase(std::remove(cacheActors.begin(), cacheActors.end(), actor), cacheActors.end());
	actor->area = nullptr;
}

// Map::UpdateScripts, the movement part: everything moves on the same game tick
void Map::Tick()
{
	Game* game = core->GetGame();
	++game->Ticks;
	traversabilityCache.MarkNewFrame();
	const ieDword time = game->Ticks; // make sure everything moves at the same time
	for (auto* actor : actors) {
		actor->Update(); // scripts and the action queue, then the step below
		if (actor->GetRandomBackoff()) {
			actor->DecreaseBackoff();
			if (!actor->GetRandomBackoff() && actor->GetSpeed() > 0) {
				LogDebugPathfinder("Map::UpdateScripts", "{}: backoff expired at {}, re-pathing to {}",
						   actor->GetScriptName(), actor->Pos, actor->Destination);
				actor->NewPath();
			}
		} else {
			// Map::DoStepForActor
			const int walkScale = actor->GetSpeed();
			if (walkScale == 0 || !actor->TraversabilityAlive()) {
				continue;
			}
			actor->DoStep(walkScale, time);
		}
	}
}

bool Map::IsExplored(const Point& p) const
{
	return !fog || fog->IsExplored(p);
}

bool Map::IsVisible(const Point& p) const
{
	return !fog || fog->IsVisible(p);
}

PathMapFlags Map::GetBlocked(const Point& p) const
{
	return PathFinder::GetBlockedTile(tileProps, SearchmapPoint(p));
}

PathMapFlags Map::GetBlockedInRadius(const Point& p, unsigned int size, bool stopOnImpassable) const
{
	return PathFinder::GetBlockedInRadiusTile(tileProps, SearchmapPoint(p), size, stopOnImpassable);
}

bool Map::IsWalkableTo(const Point& s, const Point& d, bool actorsAreBlocking, const Movable* caller) const
{
	return PathFinder::IsWalkableTo(tileProps, s, d, actorsAreBlocking, caller ? caller->circleSize : 0);
}

void Map::AdjustPositionNavmap(Point& goal, const Size& radius) const
{
	SearchmapPoint smptGoal { goal };
	PathFinder::AdjustPosition(tileProps, smptGoal, radius);
	goal = smptGoal.ToNavmapCenter();
}

// Map::GetActor with GA_NO_DEAD | GA_NO_UNSCHEDULED | GA_NO_SELF
Movable* Map::GetActor(const Point& p, const Movable* checker) const
{
	for (auto* actor : actors) {
		if (!actor->IsOver(p)) continue;
		if (actor == checker || !actor->TraversabilityAlive()) continue;
		if (!actor->ValidTarget(GA_NO_UNSCHEDULED)) continue;
		return actor;
	}
	return nullptr;
}

std::vector<Movable*> Map::GetActorsInRect(const Region& rgn, int excludeFlags) const
{
	std::vector<Movable*> actorlist;
	actorlist.reserve(actors.size());
	for (auto* actor : actors) {
		if (!actor->ValidTarget(excludeFlags)) continue;
		// imagine drawing a tiny box inside the circle, but not over the center
		if (!rgn.PointInside(actor->Pos) && !actor->IsOver(rgn.origin)) continue;
		actorlist.push_back(actor);
	}
	return actorlist;
}

void Map::JumpActors(bool jump)
{
	for (auto* actor : actors) {
		if (actor->Modified[IE_DONOTJUMP] & DNJ_JUMP) {
			if (jump && !(actor->GetStat(IE_DONOTJUMP) & DNJ_BIRD)) {
				ClearSearchMapFor(actor);
				// GemRB adjusts Pos in place; SetPos also keeps SMPos in step. As in GemRB
				// the footprint is painted again only when the actor next moves.
				Point p = actor->Pos;
				AdjustPositionNavmap(p);
				actor->SetPos(p);
				actor->ImpedeBumping();
			}
			actor->Modified[IE_DONOTJUMP] = 0; // SetBase: no effects yet, base is modified
		}
	}
}

// PathFinder::ClearSearchMapFor(actors, actor, tileProps)
void Map::ClearSearchMapFor(const Movable* actor)
{
	std::vector<const Movable*> nearActors;
	constexpr unsigned int radiusFeet = MAX_CIRCLE_SIZE * 3; // WithinRange takes feet
	for (const auto* other : actors) {
		const float_t angle = AngleFromPoints(other->Pos, actor->Pos);
		if (Distance(actor->Pos, other) > Feet2Pixels(radiusFeet, angle)) continue;
		if (!other->TraversabilityAlive()) continue; // GA_NO_DEAD | GA_NO_UNSCHEDULED
		nearActors.push_back(other);
	}

	tileProps.PaintSearchMap(actor->SMPos, actor->circleSize, PathMapFlags::UNMARKED);

	// restore the searchmap areas of nearby actors the unmarking may have cleared
	for (const Movable* neighbour : nearActors) {
		if (neighbour == actor) continue;
		if (neighbour->BlocksSearchMap()) {
			BlockSearchMapFor(neighbour);
		}
	}
}

void Map::BlockSearchMapFor(const Movable* actor)
{
	auto flag = actor->IsPC() ? PathMapFlags::PC : PathMapFlags::NPC;
	tileProps.PaintSearchMap(actor->SMPos, actor->circleSize, flag);
}

PathNode Map::GetLineEnd(const Point& p, int steps, orient_t orient) const
{
	return PathFinder::CalculateLineEnd(tileProps, p, steps, orient);
}

void Map::RunAway(const Point& s, const Point& d, int maxPathLength, bool backAway, Movable* caller)
{
	if (!caller || !caller->GetSpeed()) return;
	Point p;
	if (!PathFinder::CalculateRunAwayPoint(tileProps, s, d, maxPathLength, caller->GetSpeed(), caller->circleSize, p)) return;
	const int minDistance = caller->circleSize;
	const int extraFlags = backAway ? PF_BACKAWAY : 0;
	caller->ScheduleFindPath(FindPathRequestType::RunAway, s, p, minDistance, extraFlags);
}

Path Map::FindPath(const FindPathRequest& request, const Movable* instigator)
{
	if (!traversabilityCache.HasUpdatedTraversabilityThisFrame()) {
		traversabilityCache.Update();
	}
	// runs against the live tileprops, so the requester's own footprint is painted back after
	const bool clearedOwnFootprint = request.blocksSearchMaps && instigator;
	if (clearedOwnFootprint) {
		ClearSearchMapFor(instigator);
	}
	const ActorPathContext actorContext {
		static_cast<unsigned int>(request.actorCircleSize),
		request.instigatorScriptName,
		request.selfBumpable
	};
	int flags = request.pathfindingFlags;
	Path found = PathFinder::FindPath(traversabilityCache.GetData(), tileProps, request.source, request.destination,
					  actorContext, request.minDistance, flags);
	if (!found && request.canRePathIgnoringActors) {
		LogDebugPathfinder("WalkTo", "{}, re-pathing ignoring actors", request.instigatorScriptName);
		flags &= ~static_cast<int>(PF_ACTORS_ARE_BLOCKING);
		found = PathFinder::FindPath(traversabilityCache.GetData(), tileProps, request.source, request.destination,
					     actorContext, request.minDistance, flags);
	}
	if (clearedOwnFootprint) {
		BlockSearchMapFor(instigator);
	}
	return found;
}

} // namespace ie
