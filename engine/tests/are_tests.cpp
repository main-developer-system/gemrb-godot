// SPDX-License-Identifier: GPL-2.0-or-later
// Loads every area in the game data through GemRB's AREImporter (MapMgr::GetMap) and
// checks that what it built is sane: each object lies on the map, polygons have three
// or more points, every actor stands on the map and every animation's BAM exists.
// Then every door is closed and opened on the area's search map: its impeded cells
// block exactly while it is in that state, and its tiles switch with it.
#include "../src/core/Interface.h"
#include "../src/core/Actor.h"
#include "../src/core/AreaAnimation.h"
#include "../src/core/Container.h"
#include "../src/core/Door.h"
#include "../src/core/GameData.h"
#include "../src/core/InfoPoint.h"
#include "../src/core/Log.h"
#include "../src/core/Map.h"
#include "../src/core/MapMgr.h"
#include "../src/core/PathFinder.h"
#include "../src/core/ie_stats.h"
#include "../src/core/TraversabilityCache.h"
#include "../src/core/ResourceManager.h"
#include "../src/core/SClassID.h"
#include "../src/core/TileMap.h"
#include "../src/core/script/ScriptEngine.h"

#include <cstdio>
#include <memory>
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
	core->config.GamePath = cfg.gamePath;
	core->Init(gd);
	struct StopScheduler {
		~StopScheduler() { core->Shutdown(); }
	} stopScheduler;
	// a start without a tps= setting, as a player's: fades and scripts stand still if this is 0
	if (core->Time.ticksPerSec != 15 || core->GetUpdateInterval() != 66) {
		std::printf("FAILED: the game does not run at its own 15 updates a second\n");
		return 1;
	}
	if (!InitializeIEScript(gd)) return 1;

	int files = 0, failed = 0, noWed = 0, problems = 0;
	long regions = 0, containers = 0, items = 0, doors = 0, actors = 0, anims = 0, animsBad = 0,
	     ambients = 0, entrances = 0, doorToggles = 0, doorStands = 0, standsTried = 0, standsTrapped = 0, standsRefused = 0, farthest = 0;
	auto problem = [&](const ResRef& are, const std::string& what) {
		if (++problems <= 40) std::printf("  %s: %s\n", are.c_str(), what.c_str());
	};
	for (const auto& [k, loc] : rm.Key()->Resources()) {
		if (k.type != RES_ARE) continue;
		if (!rm.Get(k.ref, k.type)) continue; // listed in the KEY but its BIF is not in the demo
		++files;
		// areas whose WED is not in the demo cannot be built (GemRB fails them the same way)
		SetLogLevel(LogLevel::Fatal);
		auto mM = GetImporter<MapMgr>(IE_ARE_CLASS_ID, gd.GetResourceStream(k.ref, RES_ARE));
		std::unique_ptr<Map> map(mM ? mM->GetMap(k.ref, true) : nullptr);
		SetLogLevel(LogLevel::Error);
		if (!mM) { ++failed; problem(k.ref, "failed to open"); continue; }
		if (!map) { ++noWed; continue; }
		const Size size = map->GetSize();
		auto onMap = [&](const Point& p) { return p.x >= -64 && p.y >= -64 && p.x <= size.w + 64 && p.y <= size.h + 64; };
		const TileMap* tm = map->GetTileMap();

		for (size_t i = 0; i < tm->GetInfoPointCount(); ++i) {
			const InfoPoint* ip = tm->GetInfoPoint(i);
			++regions;
			const std::string name = ip->GetScriptName().c_str();
			if (ip->outline && ip->outline->Count() < 3) problem(k.ref, "region " + name + " has a 2-point polygon");
			if (ip->outline) for (const auto& p : ip->outline->vertices) if (!onMap(p)) { problem(k.ref, "region " + name + " off map"); break; }
		}
		for (size_t i = 0; i < tm->GetContainerCount(); ++i) {
			const Container* c = tm->GetContainer(i);
			++containers;
			items += long(c->inventory.GetSlotCount());
			if (!onMap(c->Pos)) problem(k.ref, std::string("container ") + c->GetScriptName().c_str() + " off map");
		}
		for (const Actor* a : map->GetAllActors()) {
			++actors;
			if (!onMap(a->Pos)) problem(k.ref, std::string("actor ") + a->GetScriptName().c_str() + " off map");
		}
		aniIterator ai = map->GetFirstAnimation();
		while (AreaAnimation* an = map->GetNextAnimation(ai)) {
			++anims;
			if (!gd.Exists(an->BAM, RES_BAM, true)) ++animsBad;
			if (!onMap(an->Pos)) problem(k.ref, std::string("animation ") + an->Name.c_str() + " off map");
		}
		ambients += long(map->GetAmbients().size());
		entrances += map->GetEntranceCount();

		// doors on the search map (GemRB Door::SetDoorOpen / UpdateDoor)
		for (size_t i = 0; i < tm->GetDoorCount(); ++i) {
			Door& door = *tm->GetDoor(i);
			++doors;
			const std::string name = door.GetScriptName().c_str();
			auto doorBits = [&](const std::vector<SearchmapPoint>& pts, bool want) {
				for (const auto& p : pts) {
					bool has = bool(map->tileProps.QuerySearchMap(p) & PathMapFlags::DOOR_IMPASSABLE);
					if (has != want) return false;
				}
				return true;
			};
			std::vector<unsigned char> tileState[2];
			for (bool open : { false, true, false }) {
				++doorToggles;
				door.SetDoorOpen(open, false, 0);
				if (bool(door.IsOpen()) != open) problem(k.ref, "door " + name + " did not change state");
				if (!doorBits(open ? door.open_ib : door.closed_ib, true)) problem(k.ref, "door " + name + " does not block its cells");
				// cells shared by both states stay blocked; the rest must be free
				std::vector<SearchmapPoint> other;
				for (const auto& p : open ? door.closed_ib : door.open_ib) {
					bool shared = false;
					for (const auto& q : open ? door.open_ib : door.closed_ib) shared = shared || q == p;
					if (!shared) other.push_back(p);
				}
				if (!doorBits(other, false)) problem(k.ref, "door " + name + " still blocks the other state's cells");
				std::vector<unsigned char> st;
				for (ieWord t : door.tiles) {
					if (door.overlay && t < door.overlay->tiles.size()) st.push_back(door.overlay->tiles[t].tileIndex);
				}
				if (!tileState[open].empty() && tileState[open] != st) problem(k.ref, "door " + name + " tile state not repeatable");
				tileState[open] = st;
			}
			if (!door.tiles.empty() && tileState[0] == tileState[1]) problem(k.ref, "door " + name + " tiles do not switch");
		}
		// whoever stands at a door when it opens or closes is not covered by it, can still get away
		// (walk, or use the door again), and is not put on the other side of a closed door
		std::unique_ptr<Actor> openerCre(gd.GetCreature(ResRef("ddguard1")));
		if (openerCre && tm->GetDoorCount()) {
			Actor& opener = *openerCre;
			opener.Modified[IE_EA] = 2;
			opener.InParty = 1;
			opener.SetPos(Point(8, 6));
			map->AddActor(&opener, true);
			const int r = std::max(2, opener.circleSize) - 2;
			const TraversabilityCache::Data_t nobody(size_t(map->tileProps.GetSize().Area()) + 1, 0);
			ActorPathContext ctx;
			ctx.circleSize = opener.circleSize;
			auto fits = [&](const SearchmapPoint& t) {
				return bool(map->GetBlockedInRadius(t.ToNavmapCenter(), opener.circleSize) & (PathMapFlags::PASSABLE | PathMapFlags::ACTOR));
			};
			auto reach = [&](const Point& a, const Point& b, int circle) {
				ctx.circleSize = circle;
				return bool(PathFinder::FindPath(nobody, map->tileProps, a, b, ctx, 0, 0));
			};
			for (size_t i = 0; i < tm->GetDoorCount(); ++i) {
				Door& door = *tm->GetDoor(i);
				const std::string name = door.GetScriptName().c_str();
				for (bool open : { true, false }) {
					std::set<std::pair<int, int>> spots;
					for (const auto& cells : { door.open_ib, door.closed_ib })
						for (const auto& c : cells)
							for (int dx = -r - 1; dx <= r + 1; ++dx)
								for (int dy = -r - 1; dy <= r + 1; ++dy) spots.insert({ c.x + dx, c.y + dy });
					int tried = 0, trapped = 0, crossed = 0, refused = 0;
					Point example;
					for (const auto& [x, y] : spots) {
						door.SetDoorOpen(!open, false, 0);
						const SearchmapPoint from(x, y);
						map->ClearSearchMapFor(&opener);
						if (x < 0 || y < 0 || !fits(from)) continue;
						const Point start = from.ToNavmapCenter();
						// only places one can walk to or from: a sealed corner was no way out before either
						bool cameFrom = false;
						for (const Point& use : { door.toOpen[0], door.toOpen[1] }) cameFrom = cameFrom || Distance(use, start) < 24 || reach(start, use, opener.circleSize);
						if (!cameFrom) continue;
						opener.MoveTo(start);
						unsigned int before = 0;
						door.GetClosestApproach(&opener, before);
						const bool usable = before <= 40;
						door.SetDoorOpen(open, true, opener.GetGlobalID());
						if (bool(door.IsOpen()) != open) { ++refused; continue; } // someone in the way keeps it open
						++tried;
						map->ClearSearchMapFor(&opener);
						const bool stands = fits(opener.SMPos);
						// and is not shut in a corner behind the door: one of the two places to use it from can be reached
						bool out = false;
						for (const Point& use : { door.toOpen[0], door.toOpen[1] }) out = out || Distance(use, opener.Pos) < 24 || reach(opener.Pos, use, opener.circleSize);
						// within 40 pixels (MAX_OPERATING_DISTANCE) the door can be used again. Whoever stood
						// too far away to use it was shut in by someone else, as in a prison cell
						unsigned int hand = 0;
						door.GetClosestApproach(&opener, hand);
						if (!stands || (!out && usable && hand > 40)) { ++trapped; example = start; }
						farthest = std::max(farthest, long(Distance(start, opener.Pos)));
						if (opener.Pos != start && !open && !reach(start, opener.Pos, 2)) { ++crossed; example = start; }
					}
					++doorStands;
					standsTried += tried; standsTrapped += trapped; standsRefused += refused;
					if (trapped || crossed) {
						problem(k.ref, "door " + name + (open ? " opening" : " closing") + ": of " + std::to_string(tried) + " places, trapped at " + std::to_string(trapped)
							+ ", put on the other side at " + std::to_string(crossed) + ", such as " + std::to_string(example.x) + "," + std::to_string(example.y));
					}
				}
				door.SetDoorOpen(false, false, 0);
			}
			map->RemoveActor(&opener);
		}
		// the importer's own actors belong to the map; only the area goes (Map::~Map
		// deletes them in GemRB)
	}
	std::printf("ARE files: %d read, %d failed, %d without WED\n", files, failed, noWed);
	std::printf("regions %ld, containers %ld (items %ld), doors %ld, actors %ld, animations %ld (%ld BAM missing)\n",
		    regions, containers, items, doors, actors, anims, animsBad);
	std::printf("ambients %ld, entrances %ld\n", ambients, entrances);
	std::printf("door toggles checked on the search map: %ld\n", doorToggles);
	std::printf("standing at a door while it moves: %ld door moves, %ld places, trapped at %ld; door kept as it was for %ld; farthest step aside %ld pixels\n", doorStands, standsTried, standsTrapped, standsRefused, farthest);
	std::printf("problems: %d\n", problems);
	return failed || problems ? 1 : 0;
}
