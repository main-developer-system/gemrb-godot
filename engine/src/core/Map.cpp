// SPDX-License-Identifier: GPL-2.0-or-later
#include "Map.h"

#include "Container.h"
#include "TileMap.h"

#include "script/ScriptUnported.h"

#include "AreaFog.h"
#include "Interface.h"

#include "Geometry.h"

#include <algorithm>

namespace ie {

Map::Map(TileProps props)
	: Scriptable(ST_AREA), tileProps(std::move(props)), traversabilityCache(&tileProps, &cacheActors)
{
	area = this;
	core->GetGame()->AddMap(this);
}

std::string Map::dump() const
{
	std::string buffer;
	AppendFormat(buffer, "Debugdump of Area {}:\n", GetScriptName());
	AppendFormat(buffer, "Scripts: {}\n", Scripts[0] ? Scripts[0]->GetName() : ResRef("none"));
	AppendFormat(buffer, "Actors: {}  Doors: {}  Info points: {}\n", actors.size(), TMap->GetDoorCount(), TMap->GetInfoPointCount());
	return buffer;
}

void Map::AddActor(Actor* actor, const Point& pos)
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

void Map::RemoveActor(Actor* actor)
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
	traversabilityCache.MarkNewFrame();

	bool has_pcs = false;
	for (const auto& actor : actors) {
		if (actor->InParty) {
			has_pcs = true;
			break;
		}
	}

	// if masterarea, then we allow 'any' actors
	// if not masterarea, we allow only players
	if (!has_pcs && !(MasterArea && !actors.empty())) {
		return;
	}

	// area scripts run only while the party is here (see GemRB Map::UpdateScripts)
	if (has_pcs) {
		//Run all the Map Scripts (as in the original)
		//The default area script is in the last slot anyway
		Update();
	} else {
		ProcessActions();
	}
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

	// Check if we need to start some door scripts
	for (const auto& door : TMap->GetDoors()) {
		door->Update();
	}

	//Check if we need to start some trap scripts
	int ipCount = 0;
	while (true) {
		//For each InfoPoint in the map
		InfoPoint* ip = TMap->GetInfoPoint(size_t(ipCount++));
		if (!ip)
			break;

		// portals glow with the area animations (stage 8: Map::DrawPortal)

		//If this InfoPoint has no script and it is not a Travel Trigger, skip it
		// InfoPoints of all types don't run scripts if TRAP_DEACTIVATED is set
		// (eg, TriggerActivation changes this, see lightning room from SoA)
		int wasActive = (!(ip->Flags & TRAP_DEACTIVATED)) || (ip->Type == ST_TRAVEL);
		if (!wasActive) continue;

		if (ip->Type == ST_TRIGGER) {
			ip->Update();
			continue;
		}

		size_t q = actors.size(); // GemRB runs its script run queue here; ours is every area actor
		ieDword exitID = ip->GetGlobalID();
		while (q--) {
			Actor* actor = actors[q];
			if (ip->Type == ST_PROXIMITY) {
				if (ip->Entered(actor)) {
					// if trap triggered, then mark actor
					actor->SetInTrap(ieDword(ipCount));
				}
			} else {
				// ST_TRAVEL
				// don't move if doing something else
				// added CurrentAction as part of blocking action fixes
				if (actor->CannotPassEntrance(exitID)) {
					continue;
				}
				if (core->inDialog) {
					// "You cannot leave during a dialog" comes with the message window (stage 12)
					continue;
				}
				if (ip->Entered(actor)) {
					// Map::UseExit: area travel comes with the world map (stage 11)
					ReportUnported("Map::UseExit");
				}
			}
		}

		// PST's enter sound plays with the audio (stage 13)
		ip->Update();
	}
}

static inline bool MustSave(const Actor* actor)
{
	if (actor->Persistent()) {
		return false;
	}
	// check for familiars, summons?
	return true;
}

int Map::GetActorCount(bool any) const
{
	if (any) {
		return int(actors.size());
	}
	int ret = 0;
	for (const Actor* actor : actors) {
		if (MustSave(actor)) ret++;
	}
	return ret;
}

Actor* Map::GetActor(int index, bool any) const
{
	if (any) {
		return actors[size_t(index)];
	}
	for (auto actor : actors) {
		if (!MustSave(actor)) continue;
		if (!index--) return actor;
	}
	return nullptr;
}

Actor* Map::GetActor(const ieVariable& name, int flags) const
{
	// if there is more than one match, return the most recently created actor
	// since they always get added at the end, we can just reverse the search order
	// fixes pst ar1500 1500cs6 cutscene not displaying text properly
	for (auto iter = actors.rbegin(); iter != actors.rend(); ++iter) {
		Actor* actor = *iter;
		if (actor->GetScriptName() == name) {
			// there can be more with the same scripting name, see bg2/ar0014.baf
			if (!actor->ValidTarget(flags)) continue;
			return actor;
		}
	}
	return nullptr;
}

Actor* Map::GetActorByGlobalID(ieDword objectID) const
{
	if (!objectID) return nullptr;
	for (const auto& actor : actors) {
		if (actor->GetGlobalID() == objectID) return actor;
	}
	return nullptr;
}

Scriptable* Map::GetScriptableByGlobalID(ieDword objectID)
{
	if (!objectID) return nullptr;
	Scriptable* scr = GetActorByGlobalID(objectID);
	if (scr) return scr;
	for (const auto& door : TMap->GetDoors()) {
		if (door->GetGlobalID() == objectID) return door.get();
	}
	for (const auto& ip : TMap->GetInfoPoints()) {
		if (ip->GetGlobalID() == objectID) return ip.get();
	}
	// containers come with items (stage 9)
	// GemRB returns the map itself last; the area scriptable arrives with the area script
	return nullptr;
}

Map::~Map()
{
	core->GetGame()->RemoveMap(this);
}

bool Map::IsVisibleLOS(const Point& s, const Point& d) const
{
	return PathFinder::IsVisibleLOS(tileProps, s, d);
}

bool Map::IsVisibleLOS(const SearchmapPoint& s, const SearchmapPoint& d) const
{
	return PathFinder::IsVisibleLOS(tileProps, s, d);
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

Container* Map::AddContainer(const ieVariable& Name, unsigned short cType,
			     const std::shared_ptr<Gem_Polygon>& outline)
{
	auto c = MakeHolder<Container>();
	c->SetScriptName(Name);
	c->containerType = cType;
	c->outline = outline;
	c->SetMap(this);
	if (outline) {
		c->BBox = outline->BBox;
	}
	TMap->AddContainer(c);
	return c.get();
}

std::vector<Actor*> Map::GetActorsInRect(const Region& rgn, int excludeFlags) const
{
	std::vector<Actor*> actorlist;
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
