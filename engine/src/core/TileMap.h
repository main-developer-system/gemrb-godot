// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/TileMap: the area's named non-actor scriptables. GemRB keeps the overlays
// here too; ours live in the Godot area. Doors and info points; containers join with
// items (stage 9).
#pragma once

#include "Door.h"
#include "InfoPoint.h"

#include <memory>
#include <vector>

namespace ie {

class TileMap {
public:
	Door* AddDoor(std::unique_ptr<Door> door)
	{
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

	// not yet ported: nothing to find
	Scriptable* GetContainer(const ieVariable&) const { return nullptr; }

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
};

} // namespace ie
