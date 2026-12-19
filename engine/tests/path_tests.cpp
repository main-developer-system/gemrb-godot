// SPDX-License-Identifier: GPL-2.0-or-later
// Builds the search maps of every area in the game data and checks FindPath on random
// walkable pairs: a path is found exactly when the two tiles are connected, every leg of
// it is walkable in a straight line, and it ends where it was asked to.
#include "GameControl.h"
#include "../src/core/Interface.h"
#include "../src/core/PathFinderScheduler.h"
#include "../src/core/Actor.h"
#include "../src/core/ie_stats.h"
#include "../src/core/Map.h"
#include "../src/core/AreaProps.h"
#include "../src/core/Common.h"
#include "../src/core/GameData.h"
#include "../src/core/Log.h"
#include "../src/core/PathFinder.h"
#include "../src/core/ResourceManager.h"
#include "../src/core/SClassID.h"
#include "../src/core/TileMapMgr.h"
#include "../src/core/TlkFile.h"

#include <chrono>
#include <chrono>
#include <cstdio>
#include <thread>
#include <cstdlib>
#include <random>
#include <vector>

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
	// the walker speaks now and then when it is selected, which needs the game's strings
	TlkFile tlk;
	if (!tlk.Open(DataStream::OpenFile(ResolveCasePath(cfg.gamePath, "dialog.tlk")))) return 1;
	core->strings = &tlk;
	core->Init(gd); // the features and the path scheduler
	// the game view, as the game screen makes it: its viewport drives which actors run scripts
	GameControl gameView(Region(0, 0, core->config.Width, core->config.Height));
	core->SetGameControl(&gameView);
	core->SetPause(PauseState::Off, PF_QUIET); // the game view starts paused, as in GemRB
	if (std::getenv("PATH_DEBUG")) {
		SetLogLevel(LogLevel::Debug);
		SetDebugMode(DebugMode::PATHFINDER);
	}
	struct StopScheduler {
		~StopScheduler() { core->Shutdown(); } // worker threads must be joined on every way out
	} stopScheduler;

	std::mt19937 rng(1234);
	int areas = 0, missing = 0, bad = 0;
	long found = 0, unreachable = 0, falseNeg = 0, falsePos = 0, badLegs = 0, badEnds = 0;
	double totalMs = 0, worstMs = 0;
	for (const auto& [k, loc] : rm.Key()->Resources()) {
		if (k.type != RES_WED) continue;
		// the map size as GemRB's AREImporter gets it: the WED's tile map
		auto tmm = GetImporter<TileMapMgr>(IE_WED_CLASS_ID, gd.GetResourceStream(k.ref, RES_WED));
		if (!tmm) continue;
		TileMap* tm = tmm->GetTileMap(nullptr);
		if (!tm) continue;
		const Size mapPixels = tm->GetMapSize();
		auto props = MakeAreaTileProps(gd, k.ref, mapPixels, true);
		if (!props) { ++missing; delete tm; continue; }
		++areas;
		const Size sz = props->GetSize();

		// 8-connected components of tiles a size-1 actor can stand on
		std::vector<int> comp(size_t(sz.Area()), -1);
		std::vector<SearchmapPoint> walkable;
		auto standable = [&](const SearchmapPoint& p) {
			return bool(PathFinder::GetBlockedInRadiusTile(*props, p, 1) & PathMapFlags::PASSABLE);
		};
		int ncomp = 0;
		for (int y = 0; y < sz.h; ++y) for (int x = 0; x < sz.w; ++x) {
			SearchmapPoint p(x, y);
			if (!standable(p) || comp[y * sz.w + x] >= 0) continue;
			std::vector<SearchmapPoint> stack { p };
			comp[y * sz.w + x] = ncomp;
			while (!stack.empty()) {
				auto c = stack.back(); stack.pop_back();
				walkable.push_back(c);
				for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
					SearchmapPoint n(c.x + dx, c.y + dy);
					if (!sz.PointInside(n) || comp[n.y * sz.w + n.x] >= 0 || !standable(n)) continue;
					comp[n.y * sz.w + n.x] = ncomp;
					stack.push_back(n);
				}
			}
			++ncomp;
		}
		if (walkable.empty()) { std::printf("%-8s no walkable tiles\n", k.ref.c_str()); continue; }

		TraversabilityCache::Data_t empty(size_t(sz.Area()) + 1, 0);
		ActorPathContext ctx;
		ctx.circleSize = 1;
		int areaBad = 0;
		std::uniform_int_distribution<size_t> pick(0, walkable.size() - 1);
		for (int i = 0; i < 200; ++i) {
			auto a = walkable[pick(rng)], b = walkable[pick(rng)];
			if (a == b) continue;
			Point src = a.ToNavmapCenter(), dst = b.ToNavmapCenter();
			auto t0 = std::chrono::steady_clock::now();
			Path path = PathFinder::FindPath(empty, *props, src, dst, ctx, 0, 0);
			double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
			totalMs += ms;
			worstMs = std::max(worstMs, ms);
			bool connected = comp[a.y * sz.w + a.x] == comp[b.y * sz.w + b.x];
			if (!path) {
				if (connected) { ++falseNeg; ++areaBad; } else ++unreachable;
				continue;
			}
			++found;
			if (!connected) { ++falsePos; ++areaBad; }
			Point prev = src;
			for (const auto& n : path.nodes) {
				if (!PathFinder::IsWalkableTo(*props, prev, n.point, false, 1)) { ++badLegs; ++areaBad; break; }
				prev = n.point;
			}
			if (connected && SearchmapPoint(path.GetLastStep().point) != b) { ++badEnds; ++areaBad; }
		}
		std::printf("%-8s %3dx%-3d walkable %6zu regions %3d%s\n", k.ref.c_str(), sz.w, sz.h, walkable.size(), ncomp,
			    areaBad ? "  PROBLEMS" : "");
		bad += areaBad != 0;

		// ---- movement: walk actors to random reachable spots, one at a time with a
		// second actor standing still in the area to be bumped or walked around
		// the game owns its maps (Game::~Game deletes them) and ticks them in UpdateScripts
		Map& nav = *new Map(tm, *props, nullptr); // the map owns the tile map
		nav.SetScriptName(ieVariable(k.ref.c_str()));
		core->GetGame()->AddMap(&nav);
		core->GetGame()->GetMap(ResRef(k.ref.c_str()), true); // the loaded map becomes the current area
		// creatures as GemRB makes them (an Actor always comes from a CRE); the map does not
		// own them, so they go at the end of the area
		std::unique_ptr<Actor> walkerCre(gd.GetCreature(ResRef("ddguard1"))), bystanderCre(gd.GetCreature(ResRef("ddguard1")));
		Actor& walker = *walkerCre;
		Actor& bystander = *bystanderCre;
		walker.SetScriptName("walker");
		bystander.SetScriptName("bystander");
		for (Actor* m : { &walker, &bystander }) {
			m->Modified[IE_MOVEMENTRATE] = 9; // BG2 default
			m->Modified[IE_EA] = 2; // PC: can bump, bumpable
			m->InParty = true;
		}
		std::uniform_int_distribution<size_t> pickW(0, walkable.size() - 1);
		auto mainComp = comp[walkable[0].y * sz.w + walkable[0].x];
		auto pickMain = [&]() {
			for (;;) { auto p = walkable[pickW(rng)]; if (comp[p.y * sz.w + p.x] == mainComp) return p; }
		};
		for (Actor* m : { &walker, &bystander }) {
			m->SetPos(pickMain().ToNavmapCenter());
			nav.AddActor(m, true);
		}
		// the walker is a party member: GemRB ticks only areas that hold the party (Map::UpdateScripts)
		core->GetGame()->JoinParty(&walker, JP_JOIN);
		walkerCre.release(); // the game owns its party members and former members (Game::~Game deletes them)
		int walks = 0, arrived = 0, stuck = 0, wallHits = 0, tooTight = 0;
		long ticks = 0;
		for (int i = 0; i < 30; ++i) {
			Point dest = pickMain().ToNavmapCenter();
			const Point start = walker.Pos;
			// where a creature of the walker's size can get to (GemRB walks to the nearest
			// reachable spot when dest is too tight for it); the pick above is size 1
			ActorPathContext sized;
			sized.circleSize = walker.circleSize;
			const Path sizedPath = PathFinder::FindPath(empty, *props, start, dest, sized, 0, 0);
			const Point goal = sizedPath ? Point(sizedPath.GetLastStep().point) : start;
			if (Distance(goal, dest) > 32) ++tooTight;
			walker.WalkTo(dest, 0, 0, FindPathRequestType::WalkTo);
			++walks;
			int t = 0;
			while ((walker.InMove() || walker.GetRandomBackoff()) && t < 4000) {
				// one game tick as GemRB's GlobalTimer::Update runs it (minus the real-time gate):
				// fog first (it activates what the party sees), then effects, projectiles, time,
				// and the scripts, whose Sync() hands new path requests to the workers
				nav.UpdateFog();
				nav.UpdateEffects();
				nav.UpdateProjectiles();
				core->GetGame()->AdvanceTime(1);
				core->GetGame()->UpdateScripts();
				// A game tick lasts about 66 ms, far longer than a worker needs for a path; this
				// loop runs ticks back to back, so after the sync wait for an in-flight request the
				// way frame time would, or the scheduler would expire it after 60 empty ticks
				for (int spin = 0; spin < 4000 && walker.GetMovementState() == MovementState::FindPathScheduled; ++spin) {
					std::this_thread::sleep_for(std::chrono::microseconds(50));
					PathFinderScheduler::DrainCompletedPathsEarly();
				}
				++t;
				if (!(nav.GetBlocked(walker.Pos) & (PathMapFlags::PASSABLE | PathMapFlags::ACTOR))) ++wallHits;
			}
			ticks += t;
			if (t >= 4000) ++stuck;
			else if (Distance(goal, &walker) <= 32) ++arrived;
			else if (std::getenv("PATH_DEBUG")) {
				std::printf("         short: (%d,%d) to (%d,%d) ended (%d,%d) after %d ticks, %u from the reachable goal (%d,%d)\n",
					    start.x, start.y, dest.x, dest.y, walker.Pos.x, walker.Pos.y, t, Distance(goal, &walker), goal.x, goal.y);
			}
		}
		std::printf("         walks %d (%d to spots too tight for size %d: goal is the nearest reachable), arrived %d, stopped short %d, stuck %d, ticks in a wall %d, %.1f s of game time\n",
			    walks, tooTight, walker.circleSize, arrived, walks - arrived - stuck, stuck, wallHits, ticks / 15.0);
		core->GetGame()->LeaveParty(&walker, false);
		for (Actor* m : { &walker, &bystander }) nav.RemoveActor(m);
		if (stuck || wallHits) ++bad;
	}
	std::printf("areas %d (missing maps %d), paths %ld found, %ld correctly unreachable\n", areas, missing, found, unreachable);
	std::printf("missed %ld, impossible %ld, bad legs %ld, wrong ends %ld; %.2f ms average, %.1f ms worst\n",
		    falseNeg, falsePos, badLegs, badEnds, totalMs / std::max(1L, found + unreachable + falseNeg), worstMs);
	core->Shutdown();
	return bad ? 1 : 0;
}
