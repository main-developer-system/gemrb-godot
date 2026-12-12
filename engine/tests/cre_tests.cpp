// SPDX-License-Identifier: GPL-2.0-or-later
// Parses every CRE through the CREImporter port and builds its animation.
#include "../src/core/CharAnimations.h"
#include "../src/core/CreFile.h"
#include "../src/core/Log.h"
#include "../src/core/TlkFile.h"

#include <cstdio>
#include <map>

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
	GameData gd(rm, cfg.gamePath, cfg.gameType);
	int ok = 0, bad = 0, absent = 0, animOk = 0, animBad = 0;
	std::map<uint32_t, int> anims;
	for (const auto& [k, loc] : rm.Key()->Resources()) {
		if (k.type != RES_CRE) continue;
		auto s = rm.Get(k.ref, k.type);
		if (!s) { ++absent; continue; }
		CreData d;
		CreFile f;
		if (!f.Open(*s, gd, d)) { ++bad; std::printf("bad %s\n", k.ref.Str().c_str()); continue; }
		++ok;
		anims[d.BaseStats[IE_ANIMATION_ID]]++;
		CharAnimations ca(gd, d.BaseStats[IE_ANIMATION_ID], 0);
		uint32_t colors[7];
		for (int i = 0; i < 7; ++i) colors[i] = d.BaseStats[IE_COLORS + i];
		ca.SetColors(colors);
		if (ca.GetAnimation(IE_ANI_AWAKE, S)) ++animOk; else ++animBad;
		if (argc > 3 && k.ref == ResRef(argv[3])) {
			std::printf("%s: anim 0x%04x hp %u/%u ea %u class %u race %u items %zu fx %zu spells %zu dialog %s script %s colors",
				    k.ref.Str().c_str(), d.BaseStats[IE_ANIMATION_ID], d.BaseStats[IE_HITPOINTS], d.BaseStats[IE_MAXHITPOINTS],
				    d.BaseStats[IE_EA], d.BaseStats[IE_CLASS], d.BaseStats[IE_RACE], d.items.size(), d.effects.size(), d.spellbook.size(),
				    d.Dialog.Str().c_str(), d.ScriptName.c_str());
			for (auto c : colors) std::printf(" %u", c & 0xff);
			std::printf("\n");
		}
	}
	std::printf("CRE %d ok, %d bad, %d in absent BIFs; %zu distinct animations; idle animation built for %d, missing for %d\n",
		    ok, bad, absent, anims.size(), animOk, animBad);
	return bad ? 1 : 0;
}
