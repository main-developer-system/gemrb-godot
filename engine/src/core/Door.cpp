// SPDX-License-Identifier: GPL-2.0-or-later
// Port of GemRB core/Scriptable/Door.cpp (state, tiles, walls, impeded blocks) and the
// door half of AREImporter::GetDoor.
#include "Door.h"
#include "Movable.h"

#include "Map.h"

namespace ie {

DoorTrigger::DoorTrigger(std::shared_ptr<Gem_Polygon> openTrigger_, WallPolygonGroup openWalls_,
			 std::shared_ptr<Gem_Polygon> closedTrigger_, WallPolygonGroup closedWalls_)
	: openWalls(std::move(openWalls_)), closedWalls(std::move(closedWalls_)),
	  openTrigger(std::move(openTrigger_)), closedTrigger(std::move(closedTrigger_))
{}

void DoorTrigger::SetState(bool open)
{
	isOpen = open;
	for (const auto& wp : openWalls) {
		wp->SetDisabled(!isOpen);
	}
	for (const auto& wp : closedWalls) {
		wp->SetDisabled(isOpen);
	}
	// GemRB also resets the Map stencil viewport here; our object stencils compare
	// their wall lists every frame, so a toggled wall is noticed without it
}

Door::Door(const AreDoor& d, bool baseClosed, std::vector<uint16_t> tiles_, DoorTrigger trigger, bool reverse)
	: Scriptable(ST_DOOR), ID(d.shortName), Flags(d.flags), OpenBBox(d.openBBox), ClosedBBox(d.closedBBox),
	  open_ib(d.openImpeded), closed_ib(d.closedImpeded), KeyResRef(d.key),
	  Cursor(d.cursor), LockedStrRef(d.lockedStrRef), NameStrRef(d.nameStrRef), DiscoveryDiff(d.discoveryDiff),
	  LockDifficulty(d.lockDifficulty), hp(d.hp), ac(d.ac), TrapDetectionDiff(d.trapDetect), TrapRemovalDiff(d.trapRemoval),
	  Trapped(d.trapped), TrapDetected(d.trapDetected), TrapLaunch(d.trapLaunch), LinkedInfo(d.linkedInfo),
	  tiles(std::move(tiles_)), doorTrigger(std::move(trigger)), closedIndex(baseClosed), reverseDoor(reverse)
{
	// AREImporter::GetDoor: the long name is the script name
	SetScriptName(ieVariable(d.longName));
	SetScript(d.script, 0);
	SetDialog(d.dialog);
	toOpen[0] = d.toOpen[0];
	toOpen[1] = d.toOpen[1];
	// GetDoor: the area's sounds, else the defaults (DEF_OPEN/DEF_CLOSE, or the hidden
	// ones for secret doors) that the audio stage resolves from defsound.2da
	OpenSound = d.openSound;
	CloseSound = d.closeSound;
}

void Door::ImpedeBlocks(const std::vector<SearchmapPoint>& points, PathMapFlags value) const
{
	for (const SearchmapPoint& point : points) {
		PathMapFlags tmp = area->tileProps.QuerySearchMap(point) & PathMapFlags::NOTDOOR;
		area->tileProps.PaintSearchMap(point, tmp | value);
	}
}

void Door::UpdateDoor()
{
	doorTrigger.SetState(Flags & DOOR_OPEN);
	outline = doorTrigger.StatePolygon();

	if (outline) {
		// update the Scriptable position
		Pos.x = outline->BBox.x + outline->BBox.w / 2;
		Pos.y = outline->BBox.y + outline->BBox.h / 2;
	}

	if (!area) return;
	PathMapFlags pmdflags;
	if (Flags & DOOR_TRANSPARENT) {
		pmdflags = PathMapFlags::DOOR_IMPASSABLE;
	} else {
		// both door flags are needed here, one for transparency the other
		// is for passability
		pmdflags = PathMapFlags::DOOR_OPAQUE | PathMapFlags::DOOR_IMPASSABLE;
	}
	if (Flags & DOOR_OPEN) {
		ImpedeBlocks(closed_ib, PathMapFlags::IMPASSABLE);
		ImpedeBlocks(open_ib, pmdflags);
	} else {
		ImpedeBlocks(open_ib, PathMapFlags::IMPASSABLE);
		ImpedeBlocks(closed_ib, pmdflags);
	}
	// TODO(stage 7): the linked info point gets INFO_DOOR while the door is closed
}

void Door::ToggleTiles(bool open)
{
	// TODO(stage 12): play OpenSound / CloseSound at toOpen[0] when asked to
	tileState = open ? uint8_t(!closedIndex) : uint8_t(closedIndex);
	// set door_open as state
	Flags = (Flags & ~DOOR_OPEN) | (open == !reverseDoor ? DOOR_OPEN : 0);
}

// also mark actors to fix position
bool Door::BlockedOpen(bool open, bool forceOpen) const
{
	const std::vector<SearchmapPoint>& points = open ? open_ib : closed_ib;
	bool blocked = false;

	// getting all impeded actors flagged for jump
	Region rgn;
	rgn.w = SEARCHMAP_TILE_WIDTH;
	rgn.h = SEARCHMAP_TILE_HEIGHT;
	for (const SearchmapPoint& p : points) {
		rgn.origin = p.ToNavmapOrigin();
		PathMapFlags tmp = area->tileProps.QuerySearchMap(p) & PathMapFlags::ACTOR;
		if (tmp != PathMapFlags::IMPASSABLE) {
			auto actors = area->GetActorsInRect(rgn, GA_NO_DEAD | GA_NO_UNSCHEDULED);
			for (Movable* actor : actors) {
				if (actor->Modified[IE_DONOTJUMP]) {
					continue;
				}
				actor->Modified[IE_DONOTJUMP] = DNJ_JUMP;
				blocked = true;
			}
		}
	}

	if ((Flags & DOOR_SLIDE) || forceOpen) {
		return false;
	}
	return blocked;
}

bool Door::SetDoorOpen(bool open, bool playsound)
{
	if (playsound && area) {
		// the door cannot be blocked when opening,
		// but the actors will be pushed
		// BlockedOpen will mark actors to be pushed
		if (BlockedOpen(open, false) && !open) {
			// clear up the blocking actors
			area->JumpActors(false);
			return false;
		}
		area->JumpActors(true);
	}
	if (open) {
		// TODO(stage 7): the Opened / HarmlessOpened trigger
		// in PS:T, opening a door does not unlock it; nor in IWD2 (3rd edition rules)
		if (!reverseDoor && Ticks > 0) {
			Flags &= ~DOOR_LOCKED; // SetDoorLocked(false, playsound)
		}
	}
	// TODO(stage 7): the Closed / HarmlessClosed trigger
	ToggleTiles(open);
	// synchronising other data with the door state
	UpdateDoor();
	return true;
}

int Door::IsOpen() const
{
	int ret = reverseDoor;
	if (Flags & DOOR_OPEN) {
		ret = !ret;
	}
	return ret;
}

bool Door::HitTest(const Point& p) const
{
	if (Flags & DOOR_HIDDEN) {
		return false;
	}
	auto doorpoly = doorTrigger.StatePolygon();
	if (doorpoly) {
		if (!doorpoly->PointIn(p)) return false;
	} else if (Flags & DOOR_OPEN) {
		if (!OpenBBox.PointInside(p)) return false;
	} else {
		if (!ClosedBBox.PointInside(p)) return false;
	}
	return true;
}

bool Door::Visible() const
{
	return (!(Flags & DOOR_SECRET) || (Flags & DOOR_FOUND)) && !(Flags & DOOR_HIDDEN);
}

} // namespace ie

namespace ie {

std::string Door::dump() const
{
	return std::format("Debugdump of Door {} ({}):\nDoor Open: {}\nDoor Locked: {}\nDoor Trapped: {}\n", GetScriptName().view(),
			   ID.Str(), IsOpen() ? "Yes" : "No", (Flags & DOOR_LOCKED) ? "Yes" : "No", Trapped ? "Yes" : "No");
}

const Point* Door::GetClosestApproach(const Scriptable* src, unsigned int& distance) const
{
	const Point* p = &toOpen[0];
	unsigned int dist1 = Distance(toOpen[0], src);
	unsigned int dist2 = Distance(toOpen[1], src);
	distance = dist1;
	if (dist1 > dist2) {
		p = &toOpen[1];
		distance = dist2;
	}
	return p;
}

} // namespace ie
