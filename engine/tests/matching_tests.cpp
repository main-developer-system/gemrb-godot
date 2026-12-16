// SPDX-License-Identifier: GPL-2.0-or-later
// Object matching on a real area: a party member, an enemy and a neutral stand in AR0602
// and the script object selectors must find them as GemRB does (by name, by IDS, by
// filter, by nearest enemy, through walls or not).
#include "../src/core/Actor.h"
#include "../src/core/AreaProps.h"
#include "../src/core/GameData.h"
#include "../src/core/Interface.h"
#include "../src/core/Log.h"
#include "../src/core/Map.h"
#include "../src/core/ResourceManager.h"
#include "../src/core/Tables.h"
#include "../src/core/SClassID.h"
#include "../src/core/TileMapMgr.h"
#include "../src/core/ie_stats.h"
#include "../src/core/script/Matching.h"
#include "../src/core/script/GSUtils.h"
#include "../src/core/script/ScriptEngine.h"

#include <cstdio>

using namespace ie;

static int failures = 0;
static void Check(bool ok, const char* what)
{
	std::printf("  %-58s %s\n", what, ok ? "ok" : "FAILED");
	if (!ok) ++failures;
}

static Holder<Object> Obj(int ea = 0, const char* filter = nullptr, const char* name = nullptr, int nested = 0)
{
	auto o = MakeHolder<Object>();
	o->objectFields[0] = ea; // EA is the first IDS field in BG2's script.2da
	if (filter) o->objectFilters[0] = objectsTable->GetValue(filter);
	if (nested) o->objectFilters[1] = nested; // compiled innermost first: NearestEnemyOf(Myself) is [Myself, NearestEnemyOf]
	if (name) o->objectName = name;
	return o;
}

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
		~StopScheduler() { core->Shutdown(); } // worker threads must be joined on every way out
	} stopScheduler;
	if (!InitializeIEScript(gd)) return 1;

	// the area's tile map and search map as GemRB's AREImporter makes them, without its
	// creatures, so only the test's own actors are on it
	auto tmm = GetImporter<TileMapMgr>(IE_WED_CLASS_ID, gd.GetResourceStream(ResRef("ar0602"), RES_WED));
	if (!tmm) return 1;
	TileMap* tm = tmm->GetTileMap(nullptr);
	if (!tm) return 1;
	auto props = MakeAreaTileProps(gd, ResRef("ar0602"), tm->GetMapSize(), true);
	if (!props) return 1;
	// the game owns its maps (Game::~Game deletes them), as an area loaded by Game::LoadMap
	Map& map = *new Map(tm, std::move(*props), nullptr);
	map.SetScriptName(ieVariable("AR0602"));
	core->GetGame()->AddMap(&map);

	// the party member belongs to the game once it joins (Game::~Game deletes the party)
	// creatures as GemRB makes them (an Actor always comes from a CRE): a guard of the
	// demo, renamed and re-allied for each role
	auto cre = [&]() -> Actor& { return *gd.GetCreature(ResRef("ddguard1")); };
	Actor& pc = cre();
	Actor& enemy = cre();
	Actor& neutral = cre();
	Actor& farEnemy = cre();
	pc.SetScriptName("hero");
	enemy.SetScriptName("goblin");
	neutral.SetScriptName("villager");
	farEnemy.SetScriptName("faraway");
	pc.Modified[IE_EA] = EA_PC;
	enemy.Modified[IE_EA] = 255; // ENEMY
	farEnemy.Modified[IE_EA] = 255;
	neutral.Modified[IE_EA] = 128; // NEUTRAL
	for (Actor* a : { &pc, &enemy, &neutral, &farEnemy }) {
		a->Modified[IE_VISUALRANGE] = 30;
		a->appearance = 0xffffff;
		a->BaseStats = a->Modified;
	}
	core->GetGame()->JoinParty(&pc, JP_JOIN);
	// open floor in the Irenicus dungeon's entry room
	auto place = [&](Actor& a, Point p) {
		a.SetPos(p);
		map.AddActor(&a, true); // GemRB: init sets the actor's map
	};
	place(pc, Point(1600, 1200));
	place(enemy, Point(1700, 1200));
	place(neutral, Point(1500, 1250));
	place(farEnemy, Point(200, 200)); // far outside visual range
	map.UpdateFog(); // what the party sees (GemRB runs this every tick in Map::UpdateScripts)

	std::printf("object matching on AR0602 (%d actors)\n", map.GetActorCount(true));
	Check(GetScriptableFromObject(&pc, Obj(0, nullptr, "goblin").get()) == &enemy, "by script name");
	Check(GetScriptableFromObject(&pc, Obj(0, nullptr, "nobody").get()) == nullptr, "unknown name finds nothing");
	Check(GetScriptableFromObject(&enemy, Obj(0, "Myself").get()) == &enemy, "Myself");
	Check(GetScriptableFromObject(&enemy, Obj(0, "Player1").get()) == &pc, "Player1");
	Check(GetScriptableFromObject(&enemy, Obj(0, "Player2").get()) == nullptr, "Player2 with a party of one");
	Check(GetScriptableFromObject(&pc, Obj(255).get()) == &enemy, "[ENEMY] sees the nearer enemy only");
	Check(GetScriptableFromObject(&enemy, Obj(EA_PC).get()) == &pc, "[PC] from the enemy");
	Check(GetObjectCount(&pc, Obj(255).get()) == 1, "[ENEMY] count is 1 (one out of range)");
	Check(GetScriptableFromObject(&pc, Obj(0, "Myself", nullptr, objectsTable->GetValue("NearestEnemyOf")).get()) == &enemy,
	      "NearestEnemyOf(Myself)");
	Check(GetScriptableFromObject(&enemy, Obj(0, "Myself", nullptr, objectsTable->GetValue("NearestEnemyOf")).get()) == &pc,
	      "NearestEnemyOf(Myself) for the enemy");
	Check(GetScriptableFromObject(&neutral, Obj(0, "Myself", nullptr, objectsTable->GetValue("NearestEnemyOf")).get()) == nullptr,
	      "neutrals have no enemies");
	Check(MatchActor(&pc, enemy.GetGlobalID(), Obj(255).get()), "MatchActor [ENEMY]");
	Check(!MatchActor(&pc, neutral.GetGlobalID(), Obj(255).get()), "MatchActor rejects a neutral for [ENEMY]");
	enemy.Modified[IE_STATE_ID] = STATE_DEAD;
	Check(GetScriptableFromObject(&pc, Obj(255).get()) == nullptr, "dead enemies are not [ENEMY]");
	Check(GetScriptableFromObject(&pc, Obj(0, nullptr, "goblin").get()) == &enemy, "but are found by name");
	enemy.Modified[IE_STATE_ID] = 0;
	enemy.Modified[IE_STATE_ID] = STATE_INVISIBLE;
	Check(GetScriptableFromObject(&pc, Obj(255).get()) == nullptr, "invisible enemies are not seen");
	pc.Modified[IE_SEEINVISIBLE] = 1;
	Check(GetScriptableFromObject(&pc, Obj(255).get()) == &enemy, "unless the viewer sees invisible");

	pc.Modified[IE_SEEINVISIBLE] = 0;
	enemy.Modified[IE_STATE_ID] = 0;

	// triggers, through the compiled form a BCS uses
	std::printf("triggers\n");
	auto Tr = [&](const char* text, Scriptable* who) {
		Holder<Trigger> t = GenerateTrigger(text);
		return t && t->Evaluate(who) != 0;
	};
	Check(!Tr("Global(\"TESTVAR\",\"GLOBAL\",1)", &pc), "Global unset is 0");
	SetVariable(&pc, "TESTVAR", 1, "GLOBAL");
	Check(Tr("Global(\"TESTVAR\",\"GLOBAL\",1)", &pc), "Global after SetVariable");
	Check(Tr("GlobalGT(\"TESTVAR\",\"GLOBAL\",0)", &pc), "GlobalGT");
	SetVariable(&enemy, "SEEN", 3, "LOCALS");
	Check(Tr("Global(\"SEEN\",\"LOCALS\",3)", &enemy) && !Tr("Global(\"SEEN\",\"LOCALS\",3)", &pc),
	      "LOCALS belong to one creature");
	SetVariable(&pc, "AREAVAR", 2, "MYAREA");
	Check(Tr("Global(\"AREAVAR\",\"AR0602\",2)", &enemy), "MYAREA is the area's own scope");
	Check(Tr("See([ENEMY])", &pc), "See([ENEMY])");
	Check(!Tr("See(\"faraway\")", &pc), "See fails out of range");
	Check(Tr("!See(\"faraway\")", &pc), "negated trigger");
	Check(Tr("Allegiance(Myself,ENEMY)", &enemy), "Allegiance(Myself,ENEMY)");
	Check(Tr("InParty(\"hero\")", &enemy) && !Tr("InParty(\"goblin\")", &pc), "InParty");
	Check(Tr("Range(\"goblin\",8)", &pc) && !Tr("Range(\"faraway\",8)", &pc), "Range");
	Check(Tr("True()", &pc) && !Tr("False()", &pc), "True and False");

	for (Actor* a : { &pc, &enemy, &neutral, &farEnemy }) map.RemoveActor(a);
	std::printf("%s (%d failures)\n", failures ? "FAILED" : "ALL PASSED", failures);
	core->Shutdown();
	return failures ? 1 : 0;
}
