// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Port of the creature parts of GemRB core/PathFinder.cpp: a creature marks its footprint on
// the search map (PC or NPC), and clearing one footprint repaints the neighbours it touched.
// Kept apart from PathFinder.cpp, which the path tests build without the creature classes.

#include "PathFinder.h"

#include "Actor.h"
#include "globals.h"

namespace ie {

void PathFinder::BlockSearchMapFor(const Movable* actor, TileProps& tileProps)
{
	auto flag = actor->IsPC() ? PathMapFlags::PC : PathMapFlags::NPC;
	tileProps.PaintSearchMap(actor->SMPos, actor->circleSize, flag);
}

void PathFinder::ClearSearchMapFor(const std::vector<Actor*>& actors, const Movable* actor, TileProps& tileProps)
{
	ClearSearchMapFor(actors, actor, actor->Pos, actor->SMPos, actor->circleSize, tileProps);
}

void PathFinder::ClearSearchMapFor(const std::vector<Actor*>& actors, const Movable* instigatorIdentity, const Point& actorPos, const SearchmapPoint& actorSMPos, int actorCircleSize, TileProps& tileProps)
{
	// Find nearby actors that need their searchmap restored
	std::vector<Actor*> nearActors;
	constexpr unsigned int radiusFeet = MAX_CIRCLE_SIZE * 3; // WithinRange takes feet
	constexpr int flags = GA_NO_DEAD | GA_NO_LOS | GA_NO_UNSCHEDULED;

	for (auto actor : actors) {
		if (!WithinRange(actor, actorPos, radiusFeet)) {
			continue;
		}
		if (!actor->ValidTarget(flags)) {
			continue;
		}
		nearActors.emplace_back(actor);
	}

	tileProps.PaintSearchMap(actorSMPos, actorCircleSize, PathMapFlags::UNMARKED);

	// Restore the searchmap areas of any nearby actors that could
	// have been cleared by this PaintSearchMap(..., PathMapFlags::UNMARKED).
	// Skip the instigator itself — its footprint was just cleared intentionally.
	for (const Actor* neighbour : nearActors) {
		if (neighbour == instigatorIdentity) continue;
		if (neighbour->BlocksSearchMap()) {
			BlockSearchMapFor(neighbour, tileProps);
		}
	}
}

} // namespace ie
