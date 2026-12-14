// SPDX-License-Identifier: GPL-2.0-or-later
#include "Interface.h"

#include "GameData.h"
#include "Tables.h"


namespace ie {

static Interface theCore;
Interface* core = &theCore;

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
}

} // namespace ie

namespace ie {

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
