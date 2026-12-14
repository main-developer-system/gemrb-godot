// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/TileMap.cpp, the info point half
#include "TileMap.h"

#include "Geometry.h"

#include <climits>

namespace ie {

InfoPoint* TileMap::AddInfoPoint(const ieVariable& Name, unsigned short Type, const std::shared_ptr<Gem_Polygon>& outline)
{
	auto ip = std::make_unique<InfoPoint>();
	ip->SetScriptName(Name);
	switch (Type) {
		case 0:
			ip->Type = ST_PROXIMITY;
			break;

		case 1:
			ip->Type = ST_TRIGGER;
			break;

		case 2:
			ip->Type = ST_TRAVEL;
			break;
		//this is just to satisfy whiny compilers
		default:
			ip->Type = ST_PROXIMITY;
			break;
	}
	if (outline) {
		ip->outline = outline;
		ip->BBox = outline->BBox;
	}
	infoPoints.push_back(std::move(ip));
	return infoPoints.back().get();
}

//if detectable is set, then only detectable infopoints will be returned
InfoPoint* TileMap::GetInfoPoint(const Point& p, bool skipSilent) const
{
	for (const auto& infoPoint : infoPoints) {
		//these flags disable any kind of user interaction
		//scripts can still access an infopoint by name
		if (infoPoint->Flags & (INFO_DOOR | TRAP_DEACTIVATED))
			continue;

		if (infoPoint->Type == ST_PROXIMITY && !infoPoint->VisibleTrap(0)) {
			continue;
		}

		// skip portals without PORTAL_CURSOR set
		if (infoPoint->IsPortal() && !(infoPoint->Trapped & PORTAL_CURSOR)) {
			continue;
		}

		if (skipSilent && infoPoint->Flags & TRAP_SILENT) {
			continue;
		}

		if (!(infoPoint->GetInternalFlag() & IF_ACTIVE))
			continue;

		if (infoPoint->outline) {
			if (infoPoint->outline->PointIn(p)) {
				return infoPoint.get();
			}
		} else if (infoPoint->BBox.PointInside(p)) {
			return infoPoint.get();
		}
	}
	return nullptr;
}

InfoPoint* TileMap::GetInfoPoint(const ieVariable& Name) const
{
	for (const auto& infoPoint : infoPoints) {
		if (infoPoint->GetScriptName() == Name) {
			return infoPoint.get();
		}
	}
	return nullptr;
}

InfoPoint* TileMap::GetTravelTo(const ResRef& Destination) const
{
	for (const auto& infoPoint : infoPoints) {
		if (infoPoint->Type != ST_TRAVEL) continue;

		if (infoPoint->Destination == Destination) {
			return infoPoint.get();
		}
	}
	return nullptr;
}

InfoPoint* TileMap::AdjustNearestTravel(Point& p) const
{
	unsigned int min = UINT_MAX;
	InfoPoint* best = nullptr;

	for (const auto& infoPoint : infoPoints) {
		if (infoPoint->Type != ST_TRAVEL) continue;

		unsigned int dist = SquaredDistance(p, infoPoint->Pos);
		if (dist < min) {
			min = dist;
			best = infoPoint.get();
		}
	}
	if (best) {
		p = best->Pos;
	}
	return best;
}

} // namespace ie
