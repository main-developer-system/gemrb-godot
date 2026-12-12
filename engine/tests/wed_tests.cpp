// SPDX-License-Identifier: GPL-2.0-or-later
// Parses every WED reachable through chitin.key and checks references stay in range.
#include "../src/core/Images.h"
#include "../src/core/Log.h"
#include "../src/core/ResourceManager.h"
#include "../src/core/WedFile.h"

#include <cstdio>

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
	int ok = 0, bad = 0;
	for (const auto& [k, loc] : rm.Key()->Resources()) {
		if (k.type != RES_WED) continue;
		auto s = rm.Get(k.ref, k.type);
		if (!s) continue;
		WedFile w;
		if (!w.Open(std::move(s))) { ++bad; std::printf("bad WED %s\n", k.ref.Str().c_str()); continue; }
		TisFile t;
		bool good = t.Open(rm.Get(w.Overlays()[0].tileset, RES_TIS));
		uint32_t tiles = good ? t.TileCount() : 0;
		int used = 0, outOfRange = 0;
		auto cells = w.ReadCells(0);
		for (const auto& c : cells) {
			used |= c.overlayMask;
			for (auto i : c.primary) outOfRange += i >= tiles;
			if (c.secondary >= 0 && uint32_t(c.secondary) >= tiles) ++outOfRange;
		}
		size_t polys = 0;
		for (const auto& p : w.Polygons()) polys += p != nullptr;
		auto groups = w.WallGroups();
		size_t doorCells = 0;
		for (const auto& d : w.Doors()) {
			doorCells += d.cells.size();
			for (auto c : d.cells) outOfRange += c >= cells.size();
		}
		std::printf("%-8s %3dx%-3d tiles %5u overlays %zu used 0x%02x doors %2zu (%3zu cells) polys %4zu groups %4zu%s\n",
			    k.ref.Str().c_str(), w.Overlays()[0].width, w.Overlays()[0].height, tiles, w.Overlays().size(), used,
			    w.Doors().size(), doorCells, polys, groups.size(), outOfRange ? "  OUT-OF-RANGE" : "");
		(good && !outOfRange ? ok : bad)++;
	}
	std::printf("WED %d ok %d bad\n", ok, bad);
	return bad ? 1 : 0;
}
