// SPDX-License-Identifier: GPL-2.0-or-later
#include "Interface.h"

#include "GameData.h"

namespace ie {

static Interface theCore;
Interface* core = &theCore;

void Interface::Init(GameData& gd)
{
	gamedata = &gd;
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
