// SPDX-License-Identifier: GPL-2.0-or-later
// Builds the search maps of every area in the game data and checks FindPath on random
// walkable pairs: a path is found exactly when the two tiles are connected, every leg of
// it is walkable in a straight line, and it ends where it was asked to.
#include "../src/core/AreaProps.h"
#include "../src/core/Common.h"
#include "../src/core/GameData.h"
#include "../src/core/Log.h"
#include "../src/core/PathFinder.h"
#include "../src/core/ResourceManager.h"
#include "../src/core/WedFile.h"

#include <chrono>
#include <cstdio>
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

	std::mt19937 rng(1234);
	int areas = 0, missing = 0, bad = 0;
	long found = 0, unreachable = 0, falseNeg = 0, falsePos = 0, badLegs = 0, badEnds = 0;
	double totalMs = 0, worstMs = 0;
	for (const auto& [k, loc] : rm.Key()->Resources()) {
		if (k.type != RES_WED) continue;
		WedFile w;
		if (!w.Open(rm.Get(k.ref, k.type))) continue;
		const Size mapPixels(w.Overlays()[0].width * 64, w.Overlays()[0].height * 64);
		auto props = MakeTileProps(gd, k.ref, mapPixels, true);
		if (!props) { ++missing; continue; }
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
		if (walkable.empty()) { std::printf("%-8s no walkable tiles\n", k.ref.Str().c_str()); continue; }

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
		std::printf("%-8s %3dx%-3d walkable %6zu regions %3d%s\n", k.ref.Str().c_str(), sz.w, sz.h, walkable.size(), ncomp,
			    areaBad ? "  PROBLEMS" : "");
		bad += areaBad != 0;
	}
	std::printf("areas %d (missing maps %d), paths %ld found, %ld correctly unreachable\n", areas, missing, found, unreachable);
	std::printf("missed %ld, impossible %ld, bad legs %ld, wrong ends %ld; %.2f ms average, %.1f ms worst\n",
		    falseNeg, falsePos, badLegs, badEnds, totalMs / std::max(1L, found + unreachable + falseNeg), worstMs);
	return bad ? 1 : 0;
}
