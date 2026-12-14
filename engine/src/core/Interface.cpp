// SPDX-License-Identifier: GPL-2.0-or-later
#include "Interface.h"

#include "GameData.h"
#include "Actor.h"
#include "Container.h"
#include "Map.h"
#include "PathFinderScheduler.h"
#include "TileMap.h"
#include "Tables.h"

#include <algorithm>
#include <thread>


namespace ie {

static Interface theCore;
Interface* core = &theCore;

variables_t& Interface::GetDictionary()
{
	return gamedata->vars;
}

void Interface::Init(GameData& gd)
{
	gamedata = &gd;
	for (size_t i = 0; i < size_t(GFFlags::count); ++i) {
		gameFlags[i] = gd.HasFeature(GameFlagNames[i]);
	}
	deathVarFormat = HasFeature(GFFlags::IWD2_DEATHVARFORMAT) ? "_DEAD{}" : "SPRITE_IS_DEAD{}";
	features.startActive = gd.HasFeature("StartActive");
	features.rules3ed = gd.HasFeature("3EdRules");
	features.pstStateFlags = gd.HasFeature("PSTStateFlags");
	features.efficientOr = gd.HasFeature("EfficientORTrigger");
	features.clearingActionOverride = gd.HasFeature("ClearingActionOverride");
	features.cutsceneAreaScripts = gd.HasFeature("CutsceneAreascripts");
	features.areaOverride = gd.HasFeature("AreaOverride");
	features.charNameIsGabber = gd.HasFeature("CharNameIsGabber");

	// Interface::Init: the path scheduler, with GemRB's default worker count
	// (InterfaceConfig DetectPathfinderThreadsCount) and main thread mode
	PathFinderScheduler::Stop();
	const unsigned int hardwareThreads = std::thread::hardware_concurrency();
	const unsigned int workerThreads = hardwareThreads > 0 ? hardwareThreads - 1 : 0;
	PathFinderScheduler::Start(uint16_t(std::clamp<unsigned int>(workerThreads, 2, 8)), "immediate");

	// Interface::Init
	if (!gd.ReadResRefTable(ResRef("defsound"), gd.defaultSounds)) {
		Log(LogLevel::Error, "Core", "Cannot find defsound.2da.");
	}
	audioPlayback.defaultSounds = gd.defaultSounds;
	ReadRandomItems();

	// Game::Game: loading master areas
	game.mastarea.clear();
	if (auto table = gamedata->LoadTable("mastarea")) {
		auto i = table->GetRowCount();
		game.mastarea.reserve(i);
		while (i--) {
			game.mastarea.push_back(ResRef(table->GetRowName(i)));
		}
	}
}

} // namespace ie

namespace ie {

int Interface::CloseCurrentContainer()
{
	UseContainer = false;
	if (!CurrentContainer) {
		return -1;
	}
	//remove empty ground piles on closeup
	CurrentContainer->GetCurrentArea()->TMap->CleanupContainer(CurrentContainer);
	CurrentContainer = nullptr;
	return 0;
}

void Interface::SetCurrentContainer(const Actor* actor, Container* arg, bool flag)
{
	//abort action if the first selected PC isn't the original actor
	if (actor != GetFirstSelectedPC(false)) {
		CurrentContainer = nullptr;
		return;
	}
	CurrentContainer = arg;
	UseContainer = flag;
}

Actor* Interface::GetFirstSelectedPC(bool forced)
{
	Actor* ret = nullptr;
	int slot = 0;
	int partySize = game.GetPartySize(false);
	if (!partySize) return nullptr;

	for (int i = 0; i < partySize; i++) {
		Actor* actor = game.GetPC(i, false);
		if (!actor->IsSelected()) continue;

		if (actor->InParty < slot || !ret) {
			ret = actor;
			slot = actor->InParty;
		}
	}

	if (forced && !ret) {
		return game.FindPC(1u);
	}
	return ret;
}

Actor* Interface::GetFirstSelectedActor()
{
	if (!game.selected.empty()) {
		return game.selected[0];
	}
	return nullptr;
}

void Interface::Shutdown()
{
	PathFinderScheduler::Stop();
}

int Interface::LoadSymbol(const ResRef& name)
{
	auto table = gamedata->LoadSymbol(name);
	if (!table) return -1;
	for (size_t i = 0; i < symbols.size(); ++i) {
		if (symbols[i] == table) return int(i);
	}
	symbols.push_back(std::move(table));
	return int(symbols.size()) - 1;
}

} // namespace ie
