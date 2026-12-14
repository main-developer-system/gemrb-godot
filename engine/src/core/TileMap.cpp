// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/TileMap.cpp, the info point half
#include "Interface.h"
#include "TileMap.h"

#include "Geometry.h"

#include <climits>

namespace ie {

//containers
void TileMap::AddContainer(Holder<Container> c)
{
	containers.push_back(c);
}

Container* TileMap::GetContainer(size_t idx) const
{
	if (idx >= containers.size()) {
		return nullptr;
	}
	return containers[idx].get();
}

Container* TileMap::GetContainer(const ieVariable& Name) const
{
	for (const auto& container : containers) {
		if (container->GetScriptName() == Name) {
			return container.get();
		}
	}
	return nullptr;
}

//look for a container at position
//use type = IE_CONTAINER_PILE if you want to find ground piles only
//in this case, empty piles won't be found!
Container* TileMap::GetContainer(const Point& position, int type) const
{
	for (const auto& container : containers) {
		if (type != -1 && type != container->containerType) {
			continue;
		}

		if (!container->BBox.PointInside(position)) continue;

		//IE piles don't have polygons, the bounding box is enough for them
		if (container->containerType == IE_CONTAINER_PILE) {
			//don't find empty piles if we look for any container
			//if we looked only for piles, then we still return them
			if ((type == -1) && !container->inventory.GetSlotCount()) {
				continue;
			}
			return container.get();
		} else if (container->outline && container->outline->PointIn(position)) {
			return container.get();
		}
	}
	return nullptr;
}

Container* TileMap::GetContainerByPosition(const Point& position, int type) const
{
	for (const auto& container : containers) {
		if (type != -1 && type != container->containerType) {
			continue;
		}

		if (container->Pos != position) {
			continue;
		}

		//IE piles don't have polygons, the bounding box is enough for them
		if (container->containerType == IE_CONTAINER_PILE) {
			//don't find empty piles if we look for any container
			//if we looked only for piles, then we still return them
			if ((type == -1) && !container->inventory.GetSlotCount()) {
				continue;
			}
			return container.get();
		}
		return container.get();
	}
	return nullptr;
}

int TileMap::CleanupContainer(Container* container)
{
	if (container->containerType != IE_CONTAINER_PILE) return 0;
	if (container->inventory.GetSlotCount()) return 0;

	for (size_t i = 0; i < containers.size(); i++) {
		if (containers[i].get() == container) {
			containers.erase(containers.begin() + i);
			if (container == core->GetCurrentContainer()) {
				// force cleanup higher up in case someone inspects it at the wrong time
				core->SetCurrentContainer(nullptr, nullptr);
			}
			return 1;
		}
	}
	Log(LogLevel::Error, "TileMap", "Invalid container cleanup: {}",
	    container->GetScriptName());
	return 1;
}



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
