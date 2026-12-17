// SPDX-License-Identifier: GPL-2.0-or-later
// Decodes every BAM, MOS, TIS and BMP reachable through chitin.key.
#include "../src/core/Images.h"
#include "../src/core/Log.h"
#include "../src/core/ResourceManager.h"

#include <chrono>
#include <cstdio>
#include <string>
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
	// image_tests GAME DATA dump=MOSREF OUTDIR: the raw MOS and its decoded RGBA as a PAM
	if (argc >= 5 && std::string(argv[3]).rfind("dump=", 0) == 0) {
		const std::string ref = argv[3] + 5;
		auto s = rm.Get(ResRef(ref), RES_MOS);
		if (!s) return 3;
		std::vector<uint8_t> raw(s->Size());
		s->Read(raw.data(), raw.size());
		FILE* f = std::fopen((std::string(argv[4]) + "/" + ref + ".mos").c_str(), "wb");
		std::fwrite(raw.data(), 1, raw.size(), f);
		std::fclose(f);
		auto s2 = rm.Get(ResRef(ref), RES_MOS);
		MosFile m;
		if (!m.Open(*s2)) return 4;
		Image im = m.GetImage();
		f = std::fopen((std::string(argv[4]) + "/" + ref + ".pam").c_str(), "wb");
		std::fprintf(f, "P7\nWIDTH %d\nHEIGHT %d\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n", im.width, im.height);
		std::fwrite(im.pixels.data(), 1, im.pixels.size(), f);
		std::fclose(f);
		std::printf("%s %dx%d\n", ref.c_str(), im.width, im.height);
		return 0;
	}
	int ok[4] = {}, bad[4] = {};
	size_t frames = 0, tiles = 0, px = 0;
	auto t0 = std::chrono::steady_clock::now();
	for (const auto& [k, loc] : rm.Key()->Resources()) {
		auto s = rm.Get(k.ref, k.type);
		if (!s) continue;
		if (k.type == RES_BAM) {
			BamFile b;
			bool good = b.Open(*s);
			for (size_t i = 0; good && i < b.FrameCount(); ++i) {
				Image im = b.GetFrame(i);
				good = im.pixels.size() == size_t(im.width) * im.height;
				px += im.pixels.size();
				++frames;
			}
			for (size_t c = 0; good && c < b.CycleCount(); ++c)
				for (size_t n = 0; n < b.CycleSize(c); ++n) { int f = b.CycleFrame(c, n); good = good && (f == 0xFFFF || f < int(b.FrameCount())); } // 0xFFFF = empty slot, as in GemRB
			(good ? ok : bad)[0]++;
			if (!good) std::printf("bad BAM %s\n", k.ref.Str().c_str());
		} else if (k.type == RES_MOS) {
			MosFile m;
			bool good = m.Open(*s);
			if (good) px += m.GetImage().pixels.size() / 4;
			(good ? ok : bad)[1]++;
			if (!good) std::printf("bad MOS %s\n", k.ref.Str().c_str());
		} else if (k.type == RES_TIS) {
			TisFile t;
			bool good = t.Open(std::move(s));
			for (uint32_t i = 0; good && i < t.TileCount(); ++i) {
				px += t.GetTile(i).pixels.size();
				++tiles;
			}
			(good ? ok : bad)[2]++;
			if (!good) std::printf("bad TIS %s\n", k.ref.Str().c_str());
		} else if (k.type == RES_BMP) {
			BmpFile b;
			bool good = b.Open(*s);
			(good ? ok : bad)[3]++;
			if (!good) std::printf("bad BMP %s (%s)\n", k.ref.Str().c_str(), s->filename.c_str());
		}
	}
	auto t1 = std::chrono::steady_clock::now();
	std::printf("BAM %d ok %d bad (%zu frames)\nMOS %d ok %d bad\nTIS %d ok %d bad (%zu tiles)\nBMP %d ok %d bad\n%.1f Mpx decoded in %.0f ms\n",
		    ok[0], bad[0], frames, ok[1], bad[1], ok[2], bad[2], tiles, ok[3], bad[3], px / 1e6,
		    std::chrono::duration<double, std::milli>(t1 - t0).count());
	return (bad[0] + bad[1] + bad[2] + bad[3]) ? 1 : 0;
}
