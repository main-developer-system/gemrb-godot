#include "MapMgr.h"
#include "SClassID.h"

// replaces: int Game::LoadMap(
// GemRB Game::LoadMap. The load screen needs a screen: the core's tests have none.
int Game::LoadMap(const ResRef& resRef, bool loadscreen)
{
	int index = FindMap(resRef);
	if (index >= 0) {
		return index;
	}

	if (loadscreen && core->winmgr) {
		core->GetGUIScriptEngine()->RunFunction("LoadScreen", "StartLoadScreen");
		// LoadScreen.SetLoadScreen is empty in every GemRB game
	}

	if (core->saveGameAREExtractor.extractARE(resRef) != GEM_OK) {
		core->LoadProgress(100);
		return GEM_ERROR;
	}

	DataStream* ds = core->gamedata->GetResourceStream(resRef, IE_ARE_CLASS_ID);
	auto mM = GetImporter<MapMgr>(IE_ARE_CLASS_ID, ds);
	if (!mM) {
		core->LoadProgress(100);
		return GEM_ERROR;
	}

	Map* newMap = mM->GetMap(resRef, IsDay());
	if (!newMap) {
		core->LoadProgress(100);
		return GEM_ERROR;
	}

	int ret = AddMap(newMap);

	// spawn creatures on a map already in the game
	for (auto pc : PCs) {
		if (pc->AreaName == resRef) {
			newMap->AddActor(pc, false);
		}
	}

	PlacePersistents(newMap, resRef);
	newMap->InitActors();

	//this feature exists in all blackisle games but not in bioware games
	// make sure to do it after other actors, so UpdateFog can run and
	// the ignore_can_see key actually filters spawns
	if (core->HasFeature(GFFlags::SPAWN_INI)) {
		newMap->UpdateFog();
		newMap->LoadIniSpawn();
	}

	core->GetAudioDrv()->SetReverbProperties(newMap->GetReverbProperties());

	core->LoadProgress(100);
	return ret;
}

// replaces: Map* Game::GetMap(const ResRef& areaName, bool change)
// GemRB Game::GetMap. PST's area customization runs the GUI script Maze.CustomizeArea;
// the GUI scripts are ported to C++ in the GUI stage, which calls it from here.
Map* Game::GetMap(const ResRef& areaName, bool change)
{
	int index = LoadMap(areaName, change);
	if (index < 0) {
		return nullptr;
	}

	if (!change) {
		return GetMap(index);
	}

	MapIndex = index;
	area = GetMap(index);
	CurrentArea = areaName;
	if (area->MasterArea) LastMasterArea = areaName;
	// change the tileset if needed
	area->ChangeMap(IsDay());
	area->SetupAmbients();
	ChangeSong(false, true);
	Infravision();

	return area;
}
