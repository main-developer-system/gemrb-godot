// SPDX-License-Identifier: GPL-2.0-or-later
// Reads every ARE file in the game data and checks that what it points to is sane:
// each object lies on the map, polygons have three or more points, every door
// names a WED door, every actor's creature loads and every animation's BAM exists.
// Then every door is closed and opened on the area's search map: its impeded cells
// block exactly while it is in that state, and its wall polygons switch with it.
#include "../src/core/AreFile.h"
#include "../src/core/Map.h"
#include "../src/core/AreaProps.h"
#include "../src/core/Door.h"
#include "../src/core/GameData.h"
#include "../src/core/Log.h"
#include "../src/core/ResourceManager.h"
#include "../src/core/WedFile.h"

#include <cstdio>
#include <set>

using namespace ie;

int main(int argc, char** argv)
{
	if (argc < 3) return 2;
	SetLogLevel(LogLevel::Error);
	ResourceConfig cfg;
	cfg.gamePath = argv[1];
	cfg.gemrbDataPath = argv[2];
	ResourceManager rm;
	if (!rm.Init(cfg)) return 1;
	GameData gd(rm, cfg.gemrbDataPath, cfg.gameType);

	int files = 0, failed = 0, noWed = 0, problems = 0;
	long regions = 0, containers = 0, items = 0, doors = 0, actors = 0, actorsBad = 0, anims = 0, animsBad = 0,
	     ambients = 0, spawns = 0, entrances = 0, vars = 0, notes = 0, doorToggles = 0;
	auto problem = [&](const ResRef& are, const std::string& what) {
		if (++problems <= 40) std::printf("  %s: %s\n", are.Str().c_str(), what.c_str());
	};
	for (const auto& [k, loc] : rm.Key()->Resources()) {
		if (k.type != RES_ARE) continue;
		auto st = rm.Get(k.ref, k.type);
		if (!st) continue; // listed in the KEY but its BIF is not in the demo
		++files;
		// areas whose WED is not in the demo still parse, but their creatures are missing
		// too, so read those quietly and check only the playable ones
		AreData a;
		SetLogLevel(LogLevel::Fatal);
		bool ok = AreFile().Open(rm.Get(k.ref, k.type), gd, a);
		WedFile w;
		const bool hasWed = ok && w.Open(rm.Get(a.wed, RES_WED));
		SetLogLevel(LogLevel::Error);
		if (hasWed) ok = AreFile().Open(std::move(st), gd, a = AreData());
		if (!ok) { ++failed; problem(k.ref, "failed to open"); continue; }
		if (!hasWed) { ++noWed; continue; }
		const Region map(0, 0, w.Overlays()[0].width * 64, w.Overlays()[0].height * 64);
		auto onMap = [&](const Point& p) { return p.x >= -64 && p.y >= -64 && p.x <= map.w + 64 && p.y <= map.h + 64; };
		std::set<std::string> wedDoors;
		for (const auto& d : w.Doors()) wedDoors.insert(d.name.Str());

		for (const auto& r : a.regions) {
			++regions;
			if (r.poly && r.poly->Count() < 3) problem(k.ref, "region " + r.name + " has a 2-point polygon");
			if (r.poly) for (const auto& p : r.poly->vertices) if (!onMap(p)) { problem(k.ref, "region " + r.name + " off map"); break; }
		}
		for (const auto& c : a.containers) {
			++containers; items += long(c.items.size());
			if (!onMap(c.pos)) problem(k.ref, "container " + c.name + " off map");
			for (const auto& it : c.items) if (it.ItemResRef.IsEmpty()) problem(k.ref, "container " + c.name + " has an empty item");
		}
		for (const auto& d : a.doors) {
			++doors;
			if (!wedDoors.count(d.shortName.Str())) problem(k.ref, "door " + d.shortName.Str() + " not in WED");
			if (d.open && d.open->Count() < 3) problem(k.ref, "door " + d.longName + " open polygon < 3");
			if (d.closed && d.closed->Count() < 3) problem(k.ref, "door " + d.longName + " closed polygon < 3");
		}
		for (const auto& ac : a.actors) {
			++actors;
			if (!ac.cre) { ++actorsBad; continue; }
			if (!onMap(ac.pos)) problem(k.ref, "actor " + ac.name + " off map");
		}
		for (const auto& an : a.animations) {
			++anims;
			if (!gd.Exists(an.bam, RES_BAM, true)) ++animsBad;
			if (!onMap(an.pos)) problem(k.ref, "animation " + an.name + " off map");
		}
		// doors on the search map (GemRB Door::SetDoorOpen / UpdateDoor)
		if (auto props = MakeTileProps(gd, a.wed, Size(map.w, map.h), true)) {
			Map nav(std::move(*props));
			const auto& polys = w.Polygons();
			for (const auto& d : a.doors) {
				const WedDoor* wd = nullptr;
				for (const auto& x : w.Doors()) if (x.name == d.shortName) wd = &x;
				if (!wd) continue;
				WallPolygonGroup ow, cw;
				for (int i : wd->openPolys) ow.push_back(polys[size_t(i)]);
				for (int i : wd->closedPolys) cw.push_back(polys[size_t(i)]);
				auto overlay = std::make_shared<TileOverlay>(size_t(map.w / 64 + 1) * size_t(map.h / 64 + 1));
				WallPolygonGroup owCopy = ow, cwCopy = cw;
				Door& door = *nav.GetTileMap()->AddDoor(overlay, d.shortName, ieVariable(d.longName), d.flags, wd->closed,
									std::vector<ieWord>(wd->cells.begin(), wd->cells.end()),
									DoorTrigger(d.open, std::move(owCopy), d.closed, std::move(cwCopy)));
				door.open_ib = d.openImpeded;
				door.closed_ib = d.closedImpeded;
				door.SetMap(&nav);
				auto doorBits = [&](const std::vector<SearchmapPoint>& pts, bool want) {
					for (const auto& p : pts) {
						bool has = bool(nav.tileProps.QuerySearchMap(p) & PathMapFlags::DOOR_IMPASSABLE);
						if (has != want) return false;
					}
					return true;
				};
				for (bool open : { false, true, false }) {
					++doorToggles;
					door.SetDoorOpen(open, false, 0);
					if (bool(door.IsOpen()) != open) problem(k.ref, "door " + d.longName + " did not change state");
					if (!doorBits(open ? d.openImpeded : d.closedImpeded, true)) problem(k.ref, "door " + d.longName + " does not block its cells");
					// cells shared by both states stay blocked; the rest must be free
					std::vector<SearchmapPoint> other;
					for (const auto& p : open ? d.closedImpeded : d.openImpeded) {
						bool shared = false;
						for (const auto& q : open ? d.openImpeded : d.closedImpeded) shared = shared || q == p;
						if (!shared) other.push_back(p);
					}
					if (!doorBits(other, false)) problem(k.ref, "door " + d.longName + " still blocks the other state's cells");
					for (const auto& wp : ow) if (bool(wp->wallFlag & WF_DISABLED) == open) problem(k.ref, "door " + d.longName + " open walls wrong");
					for (const auto& wp : cw) if (bool(wp->wallFlag & WF_DISABLED) != open) problem(k.ref, "door " + d.longName + " closed walls wrong");
					for (uint16_t cell : wd->cells) {
						if (cell < overlay->tiles.size() && overlay->tiles[cell].tileIndex != uint8_t(open ? !wd->closed : wd->closed)) {
							problem(k.ref, "door " + d.longName + " tile state wrong");
							break;
						}
					}
				}
			}
		}
		ambients += long(a.ambients.size());
		spawns += long(a.spawns.size());
		entrances += long(a.entrances.size());
		vars += long(a.variables.size());
		notes += long(a.notes.size());
	}
	std::printf("ARE files: %d read, %d failed, %d without WED\n", files, failed, noWed);
	std::printf("regions %ld, containers %ld (items %ld), doors %ld, actors %ld (%ld creature missing), animations %ld (%ld BAM missing)\n",
		    regions, containers, items, doors, actors, actorsBad, anims, animsBad);
	std::printf("ambients %ld, spawns %ld, entrances %ld, variables %ld, notes %ld\n", ambients, spawns, entrances, vars, notes);
	std::printf("door toggles checked on the search map: %ld\n", doorToggles);
	std::printf("problems: %d\n", problems);
	return failed || problems ? 1 : 0;
}
