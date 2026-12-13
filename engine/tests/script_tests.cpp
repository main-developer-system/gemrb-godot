// SPDX-License-Identifier: GPL-2.0-or-later
// Script engine start-up and the BCS reader on the demo: every compiled script the demo
// ships is parsed; each trigger and action id must name a function in trigger.ids /
// action.ids, and the report lists which of those the demo uses that are not ported yet.
#include "../src/core/GameData.h"
#include "../src/core/Log.h"
#include "../src/core/ResourceManager.h"
#include "../src/core/Tables.h"
#include "../src/core/script/ScriptEngine.h"
#include "../src/core/script/ScriptTables.h"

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
	GameData gd(rm, cfg.gemrbDataPath, cfg.gameType);
	if (!InitializeIEScript(gd)) {
		std::printf("InitializeIEScript failed\n");
		return 1;
	}
	int nT = 0, nA = 0, nO = 0;
	for (auto f : triggers) nT += f != nullptr;
	for (auto f : actions) nA += f != nullptr;
	for (auto f : objects) nO += f != nullptr;
	std::printf("engine: %d trigger ids, %d action ids, %d object ids have functions; object fields %d nesting %d\n",
		    nT, nA, nO, ObjectFieldsCount, MaxObjectNesting);

	if (getenv("SCRIPT_IDS")) {
		int v = atoi(getenv("SCRIPT_IDS"));
		int i = actionsTable->FindValue(v);
		std::printf("action %d: %s\n", v, i >= 0 ? actionsTable->GetStringIndex(size_t(i)).c_str() : "(not in action.ids)");
	}
	auto stubFor = [&](const std::string& idsName) {
		std::string n = idsName.substr(0, idsName.find('('));
		for (auto& ch : n) ch = char(tolower((unsigned char) ch));
		return n;
	};

	// an id whose GemRB table entry exists but has no function (multiplayer deathmatch
	// actions): GemRB does nothing for it either
	auto gemrbHasNone = [&](const std::string& idsName) {
		std::string n = idsName.substr(0, idsName.find('('));
		for (int i = 0; actionnames[i].Name; i++) if (n == actionnames[i].Name) return actionnames[i].Function == nullptr;
		for (int i = 0; triggernames[i].Name; i++) if (n == triggernames[i].Name) return triggernames[i].Function == nullptr;
		return false;
	};
	int empty = 0, gemrbNone = 0;
	int files = 0, failed = 0, blocks = 0, trig = 0, acts = 0, problems = 0;
	std::map<std::string, int> usedTriggers, usedActions;
	for (const auto& [k, loc] : rm.Key()->Resources()) {
		if (k.type != RES_BCS) continue;
		auto st = rm.Get(k.ref, k.type);
		if (!st) continue;
		++files;
		if (st->Size() == 0) { // empty in the data; GemRB gets no script either
			++empty;
			continue;
		}
		auto s = LoadScript(k.ref);
		if (!s) {
			++failed;
			auto raw = rm.Get(k.ref, k.type);
			std::string head;
			for (int i = 0; i < 3 && raw->ReadLine(head, 40); ++i) {}
			std::printf("  %s: failed (%zu bytes, line 3: '%s')\n", k.ref.Str().c_str(), size_t(rm.Get(k.ref, k.type)->Size()), head.c_str());
			continue;
		}
		for (const auto& rb : s->responseBlocks) {
			++blocks;
			for (const auto& t : rb->condition->triggers) {
				++trig;
				int idx = triggersTable->FindValue(t->triggerID | 0x4000);
				if (idx < 0) idx = triggersTable->FindValue(t->triggerID);
				if (!triggers[t->triggerID] || idx < 0) {
					if (++problems < 20) std::printf("  %s: trigger %d has no function\n", k.ref.Str().c_str(), t->triggerID);
					continue;
				}
				usedTriggers[stubFor(triggersTable->GetStringIndex(size_t(idx)))]++;
			}
			for (const auto& r : rb->responseSet->responses) {
				for (const auto& a : r->actions) {
					++acts;
					int idx = actionsTable->FindValue(a->actionID);
					if (!actions[a->actionID] && idx >= 0 && gemrbHasNone(actionsTable->GetStringIndex(size_t(idx)))) {
						++gemrbNone;
						continue;
					}
					if (!actions[a->actionID] || idx < 0) {
						if (++problems < 20) std::printf("  %s: action %d has no function\n", k.ref.Str().c_str(), a->actionID);
						continue;
					}
					usedActions[stubFor(actionsTable->GetStringIndex(size_t(idx)))]++;
				}
			}
		}
	}
	std::printf("empty files %d; uses of ids GemRB also leaves without a function %d\n", empty, gemrbNone);
	std::printf("BCS files %d, failed %d; blocks %d, triggers %d, actions %d; ids without a function %d\n",
		    files, failed, blocks, trig, acts, problems);
	std::printf("distinct triggers used %zu, distinct actions used %zu\n", usedTriggers.size(), usedActions.size());
	return failed || problems ? 1 : 0;
}
