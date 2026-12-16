// SPDX-License-Identifier: GPL-2.0-or-later
// Builds every avatar animation in every stance and orientation through the
// CharAnimations port and checks that each part resolves to a real BAM cycle.
#include "../src/core/CharAnimations.h"
#include "../src/core/GameData.h"
#include "../src/core/Log.h"

#include <chrono>
#include <cstdio>
#include <map>

using namespace ie;

int main(int argc, char** argv)
{
	if (argc < 3) return 2;
	int fatal = 0, loadErr = 0;
	std::map<std::string, int> missing;
	SetLogLevel(LogLevel::Error);
	SetLogSink([&](LogLevel l, const std::string& o, const std::string& m) {
		// GemRB error()s (and aborts) on stances an animation type has no file for; the
		// engine never asks for those, this test asks for all 19 in every type.
		if (l == LogLevel::Fatal) ++fatal;
		else if (m.rfind("Couldn't load animation: ", 0) == 0) ++loadErr; // empty cycle, GemRB logs it too
		else if (m.rfind("Couldn't create animationfactory: ", 0) == 0) missing[m.substr(34, m.find(' ', 34) - 34)]++;
		else if (l <= LogLevel::Error) std::printf("%s: %s\n", o.c_str(), m.c_str());
	});
	ResourceConfig cfg;
	cfg.gamePath = argv[1];
	cfg.gemrbDataPath = argv[2];
	ResourceManager rm;
	if (!rm.Init(cfg)) return 1;
	GameData gd(rm, cfg.gamePath, cfg.gameType);
	std::printf("palettes: MPALETTE gradient 0 color 0 = %02x%02x%02x\n", gd.GetPalette16(0)[0].r, gd.GetPalette16(0)[0].g, gd.GetPalette16(0)[0].b);

	auto t0 = std::chrono::steady_clock::now();
	size_t rows = CharAnimations::GetAvatarsCount();
	CharAnimations probe(gd, 0x6000, 0); // loads the table
	rows = CharAnimations::GetAvatarsCount();
	int full = 0, partial = 0, none = 0, parts = 0, badCycle = 0;
	ieDword colors[7] = { 30, 31, 32, 33, 34, 35, 36 };
	for (size_t r = 0; r < rows; ++r) {
		const auto& av = CharAnimations::GetAvatarStruct(r);
		for (int armour = 0; armour < 4; ++armour) {
			if (armour > 0 && av.Prefixes[armour] == av.Prefixes[armour - 1]) continue;
			CharAnimations ca(gd, av.AnimID, armour);
			ca.SetColors(colors);
			int ok = 0, tried = 0;
			for (unsigned char st = 0; st < MAX_ANIMS; ++st) {
				for (int o = 0; o < MAX_ORIENT; ++o) {
					++tried;
					const auto* pa = ca.GetAnimation(st, orient_t(o));
					if (!pa) continue;
					++ok;
					for (const auto& a : *pa) {
						if (!a) continue;
						++parts;
						if (!a->CurrentFrame()) { ++badCycle; }
					}
				}
			}
			if (ok == tried) ++full;
			else if (ok) ++partial;
			else ++none;
		}
	}
	double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	std::printf("avatars rows %zu: complete %d, partial %d, absent %d; %d parts, %d with an invalid frame lookup entry; %.0f ms\n", rows, full, partial, none, parts, badCycle, ms);
	std::printf("distinct missing BAMs %zu (data not in the demo's BIFs)\n", missing.size());
	int shown = 0;
	for (auto& [k, v] : missing) {
		if (rm.Get(ResRef(k), RES_BAM)) std::printf("  present but failed: %s\n", k.c_str());
		else if (shown++ < 0) std::printf("  %s\n", k.c_str());
	}
	std::printf("unsupported stance requests %d, empty cycles %d\n", fatal, loadErr);
	return 0;
}
