// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Scriptable/Door: a door's state and what it changes on the map when it
// opens or closes (its WED tiles, its wall polygons, the impeded search map cells,
// creatures in the way). Scripts, traps, locks and sounds use the fields kept here
// and arrive with the stages that run them.
#pragma once

#include "AreFile.h"
#include "Polygon.h"
#include "Region.h"
#include "ResRef.h"
#include "Scriptable.h"
#include "TileProps.h"

#include <memory>
#include <vector>

namespace ie {

class Map;

class DoorTrigger {
public:
	DoorTrigger() = default;
	DoorTrigger(std::shared_ptr<Gem_Polygon> openTrigger, WallPolygonGroup openWalls,
		    std::shared_ptr<Gem_Polygon> closedTrigger, WallPolygonGroup closedWalls);
	void SetState(bool open);
	std::shared_ptr<Gem_Polygon> StatePolygon() const { return StatePolygon(isOpen); }
	std::shared_ptr<Gem_Polygon> StatePolygon(bool open) const { return open ? openTrigger : closedTrigger; }

private:
	WallPolygonGroup openWalls, closedWalls;
	std::shared_ptr<Gem_Polygon> openTrigger, closedTrigger;
	bool isOpen = false;
};

class Door : public Scriptable {
public:
	// AREImporter::GetDoor + TileMap::AddDoor
	Door(const AreDoor& def, bool baseClosed, std::vector<uint16_t> tiles, DoorTrigger trigger, bool reverseDoor);

	// Door::GetClosestApproach: the nearer of the two spots to open it from
	const Point* GetClosestApproach(const Scriptable* src, unsigned int& distance) const;
	ResRef ID;              // the WED door name (Door::SetName)
	uint32_t Flags = 0;
	Region OpenBBox, ClosedBBox;
	std::vector<SearchmapPoint> open_ib, closed_ib;
	std::shared_ptr<Gem_Polygon> outline;
	Point toOpen[2];
	ResRef OpenSound, CloseSound, KeyResRef;
	uint32_t Cursor = 0, LockedStrRef = 0xffffffff, NameStrRef = 0xffffffff;
	uint32_t DiscoveryDiff = 0, LockDifficulty = 0;
	uint16_t hp = 0, ac = 0, TrapDetectionDiff = 0, TrapRemovalDiff = 0, Trapped = 0, TrapDetected = 0;
	Point TrapLaunch;
	std::string LinkedInfo;

	// the WED cells this door animates and the tile index they show (Tile::tileIndex)
	const std::vector<uint16_t>& Tiles() const { return tiles; }
	uint8_t TileState() const { return tileState; }

	// Door::SetDoorOpen. playsound is set for doors opened in play (not on load): then
	// creatures in the way are pushed aside, and a closing door they block stays open.
	// Returns false if the door could not close.
	bool SetDoorOpen(bool open, bool playsound);
	int IsOpen() const;
	bool HitTest(const Point& p) const;
	bool Visible() const; // not secret, or a found secret door
	std::string dump() const override;
	std::shared_ptr<Gem_Polygon> OpenTriggerArea() const { return doorTrigger.StatePolygon(true); }
	std::shared_ptr<Gem_Polygon> ClosedTriggerArea() const { return doorTrigger.StatePolygon(false); }

private:
	void ToggleTiles(bool open);
	void UpdateDoor();
	void ImpedeBlocks(const std::vector<SearchmapPoint>& points, PathMapFlags value) const;
	bool BlockedOpen(bool open, bool forceOpen) const;

	std::vector<uint16_t> tiles;
	DoorTrigger doorTrigger;
	bool closedIndex = false;
	bool reverseDoor = false;
	uint8_t tileState = 0;
};

} // namespace ie
