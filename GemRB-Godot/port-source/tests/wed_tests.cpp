// SPDX-License-Identifier: GPL-2.0-or-later
// Builds the tile map of every WED reachable through chitin.key with GemRB's WED
// importer and checks every tile names a tile its TIS has, and every door's tiles lie
// on the map.
#include "../src/core/Interface.h"
#include "../src/core/Door.h"
#include "../src/core/GameData.h"
#include "../src/core/Log.h"
#include "../src/core/ResourceManager.h"
#include "../src/core/SClassID.h"
#include "../src/core/TISImporter.h"
#include "../src/core/TileMap.h"
#include "../src/core/TileMapMgr.h"

#include <cstdio>
#include <memory>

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
	core->Init(gd);
	struct StopScheduler {
		~StopScheduler() { core->Shutdown(); }
	} stopScheduler;
	int ok = 0, bad = 0;
	for (const auto& [k, loc] : rm.Key()->Resources()) {
		if (k.type != RES_WED) continue;
		if (!rm.Get(k.ref, k.type)) continue;
		auto tmm = GetImporter<TileMapMgr>(IE_WED_CLASS_ID, gd.GetResourceStream(k.ref, RES_WED));
		std::unique_ptr<TileMap> tm(tmm ? tmm->GetTileMap(nullptr) : nullptr);
		if (!tm) { ++bad; std::printf("bad WED %s\n", k.ref.c_str()); continue; }
		const auto& overlays = tm->GetOverlays();
		int outOfRange = 0;
		size_t tiles = 0;
		for (const auto& ov : overlays) {
			if (!ov) continue;
			for (const auto& t : ov->tiles) {
				for (int i = 0; i < 2; ++i) {
					const Animation* a = t.GetAnimation(i);
					if (!a) continue;
					for (size_t f = 0; f < a->GetFrameCount(); ++f) {
						++tiles;
						const auto& s = a->GetFrame(Animation::index_t(f));
						if (!s || s->frame == TISImporter::BadTileIndex || s->source.IsEmpty()) ++outOfRange;
					}
				}
			}
		}
		size_t doorCells = 0;
		const size_t cells = overlays.empty() || !overlays[0] ? 0 : overlays[0]->tiles.size();
		for (const auto& d : tm->GetDoors()) {
			doorCells += d->tiles.size();
			for (auto c : d->tiles) outOfRange += c >= cells;
		}
		const Size sz = tm->GetMapSize();
		std::printf("%-8s %5dx%-5d tile frames %6zu overlays %zu doors %2zu (%3zu cells)%s\n", k.ref.c_str(), sz.w, sz.h, tiles,
			    overlays.size(), tm->GetDoorCount(), doorCells, outOfRange ? "  OUT-OF-RANGE" : "");
		(!outOfRange ? ok : bad)++;
	}
	std::printf("WED %d ok %d bad\n", ok, bad);
	return bad ? 1 : 0;
}
