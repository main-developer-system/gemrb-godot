// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/TileMap: the area's named non-actor scriptables. GemRB keeps the overlays
// here too; ours live in the Godot area. Doors now; containers and info points join
// when their classes are ported (stage 7, region triggers).
#pragma once

#include "Door.h"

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
	Scriptable* GetInfoPoint(const ieVariable&) const { return nullptr; }

private:
	std::vector<std::unique_ptr<Door>> doors;
};

} // namespace ie
