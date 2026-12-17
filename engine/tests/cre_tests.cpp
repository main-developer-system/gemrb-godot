// SPDX-License-Identifier: GPL-2.0-or-later
// Loads every CRE through GemRB's creature importer (GameData::GetCreature) and checks
// its animation builds.
#include "Spellbook.h"
#include "../src/core/Interface.h"
#include "../src/core/Actor.h"
#include "../src/core/ie_stats.h"
#include "../src/core/CharAnimations.h"
#include "../src/core/GameData.h"
#include "../src/core/Log.h"
#include "../src/core/ResourceManager.h"
#include "../src/core/script/ScriptEngine.h"

#include <cstdio>
#include <map>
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
	core->config.GamePath = cfg.gamePath;
	core->Init(gd);
	struct StopScheduler {
		~StopScheduler() { core->Shutdown(); }
	} stopScheduler;
	if (!InitializeIEScript(gd)) return 1;
	int ok = 0, bad = 0, absent = 0, animOk = 0, animBad = 0;
	std::map<uint32_t, int> anims;
	for (const auto& [k, loc] : rm.Key()->Resources()) {
		if (k.type != RES_CRE) continue;
		if (!rm.Get(k.ref, k.type)) { ++absent; continue; }
		std::unique_ptr<Actor> a(gd.GetCreature(k.ref));
		if (!a) { ++bad; std::printf("bad %s\n", k.ref.c_str()); continue; }
		++ok;
		const ieDword animID = a->GetBase(IE_ANIMATION_ID);
		anims[animID]++;
		CharAnimations* ca = a->GetAnims();
		if (ca && ca->GetAnimation(IE_ANI_AWAKE, S)) ++animOk; else ++animBad;
		if (argc > 3 && k.ref == ResRef(argv[3])) {
			std::printf("%s: anim 0x%04x hp %u/%u ea %u class %u race %u items %d fx %zu dialog %s script %s colors",
				    k.ref.c_str(), animID, a->GetBase(IE_HITPOINTS), a->GetBase(IE_MAXHITPOINTS), a->GetBase(IE_EA),
				    a->GetBase(IE_CLASS), a->GetBase(IE_RACE), a->inventory.GetSlotCount(), size_t(a->fxqueue.GetEffectsCount()),
				    a->GetDialog().c_str(), a->GetScriptName().c_str());
			for (int i = 0; i < 7; ++i) std::printf(" %u", a->GetBase(IE_COLORS + i) & 0xff);
			std::printf("\n");
			for (unsigned int s = 0; s < a->inventory.GetSlotCount(); ++s) {
				if (const CREItem* it = a->inventory.GetSlotItem(s)) std::printf("  slot %u: %s\n", s, it->ItemResRef.c_str());
			}
			for (int type = 0; type < 3; ++type) {
				for (unsigned int lvl = 0; lvl < 9; ++lvl) {
					const unsigned known = a->spellbook.GetKnownSpellsCount(type, lvl);
					const unsigned memo = a->spellbook.GetMemorizedSpellsCount(type, lvl, false);
					const int slots = a->spellbook.GetMemorizableSpellsCount(ieSpellType(type), lvl, false);
					if (known || memo || slots) std::printf("  spells type %d level %u: known %u memorized %u slots %d\n", type, lvl + 1, known, memo, slots);
				}
			}
		}
	}
	std::printf("CRE %d ok, %d bad, %d in absent BIFs; %zu distinct animations; idle animation built for %d, missing for %d\n",
		    ok, bad, absent, anims.size(), animOk, animBad);
	return bad ? 1 : 0;
}
