// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/TileMap: the area's named non-actor scriptables. GemRB keeps the overlays
// here too; ours live in the Godot area. Doors and info points; containers join with
// items (stage 9).
#pragma once

#include "Container.h"
#include "Door.h"
#include "InfoPoint.h"

#include <memory>
#include <vector>

#define IE_CONTAINER_PILE 4

namespace ie {

class TileMap {
public:
	// TileMap::AddDoor; GemRB passes its own overlays[0], ours comes from the Godot area
	Door* AddDoor(Holder<TileOverlay> overlay, const ResRef& ID, const ieVariable& Name, unsigned int Flags,
		      int ClosedIndex, std::vector<ieWord> indices, DoorTrigger&& dt)
	{
		auto door = std::make_unique<Door>(std::move(overlay), std::move(dt));
		door->Flags = Flags;
		door->closedIndex = ClosedIndex;
		door->SetTiles(std::move(indices));
		door->SetName(ID);
		door->SetScriptName(Name);
		doors.push_back(std::move(door));
		return doors.back().get();
	}
	Door* GetDoor(size_t idx) const { return idx < doors.size() ? doors[idx].get() : nullptr; }
	Door* GetDoor(const Point& p) const
	{
		for (const auto& door : doors) {
			if (door->HitTest(p)) return door.get();
		}
		return nullptr;
	}
	Door* GetDoorByPosition(const Point& p) const
	{
		for (const auto& door : doors) {
			if (door->toOpen[0] == p || door->toOpen[1] == p) return door.get();
		}
		return nullptr;
	}
	Door* GetDoor(const ieVariable& name) const
	{
		for (const auto& door : doors) {
			if (door->GetScriptName() == name) return door.get();
		}
		return nullptr;
	}
	const std::vector<std::unique_ptr<Door>>& GetDoors() const { return doors; }
	size_t GetDoorCount() const { return doors.size(); }
	void ClearDoors() { doors.clear(); }

	/* type is an optional filter for container type*/
	void AddContainer(Holder<Container> c);
	//gets container by active region (click target)
	Container* GetContainer(const Point& position, int type = -1) const;
	//gets container by activation position (spell target)
	Container* GetContainerByPosition(const Point& position, int type = -1) const;
	Container* GetContainer(const ieVariable& Name) const;
	Container* GetContainer(size_t idx) const;
	const auto& GetContainers() const { return containers; }
	/* cleans up empty heaps, returns 1 if container removed*/
	int CleanupContainer(Container* container);
	size_t GetContainerCount() const { return containers.size(); }

	// TileMap::AddInfoPoint and the info point lookups
	InfoPoint* AddInfoPoint(const ieVariable& Name, unsigned short Type, const std::shared_ptr<Gem_Polygon>& outline);
	InfoPoint* GetInfoPoint(const Point& p, bool skipSilent) const;
	InfoPoint* GetInfoPoint(const ieVariable& Name) const;
	InfoPoint* GetInfoPoint(size_t idx) const { return idx < infoPoints.size() ? infoPoints[idx].get() : nullptr; }
	const std::vector<std::unique_ptr<InfoPoint>>& GetInfoPoints() const { return infoPoints; }
	InfoPoint* GetTravelTo(const ResRef& Destination) const;
	InfoPoint* AdjustNearestTravel(Point& p) const;
	size_t GetInfoPointCount() const { return infoPoints.size(); }
	void ClearInfoPoints() { infoPoints.clear(); }

private:
	std::vector<std::unique_ptr<InfoPoint>> infoPoints;
	std::vector<std::unique_ptr<Door>> doors;
	std::vector<Holder<Container>> containers;
};

} // namespace ie
