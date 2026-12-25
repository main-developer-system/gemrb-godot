// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Interface.cpp and core/GameData.cpp: what the start screen and character
// creation ask of the core (UpdateMasterScript, WriteCharacter, LoadProgress, LoadCreature).
#include "Interface.h"

#include "Actor.h"
#include "ActorMgr.h"
#include "Control.h"
#include "FileStream.h"
#include "Game.h"
#include "GameData.h"
#include "GUIScriptInterface.h"
#include "Log.h"
#include "SClassID.h"
#include "VFS.h"
#include "Video.h"
#include "WindowManager.h"
#include "WorldMapMgr.h"
#include "ie_stats.h"

#include <array>

namespace ie {

void Interface::UpdateMasterScript()
{
	if (game) {
		game->SetScript(GlobalScript, 0);
	}

	PluginHolder<WorldMapMgr> wmp_mgr = MakePluginHolder<WorldMapMgr>(IE_WMP_CLASS_ID);
	if (!wmp_mgr) return;

	if (worldmap) {
		DataStream* wmp_str1 = gamedata->GetResourceStream(WorldMapName[0], IE_WMP_CLASS_ID);
		DataStream* wmp_str2 = WorldMapName[1].IsEmpty() ? nullptr : gamedata->GetResourceStream(WorldMapName[1], IE_WMP_CLASS_ID);

		if (!wmp_mgr->Open(wmp_str1, wmp_str2)) {
			delete wmp_str1;
			delete wmp_str2;
		}

		worldmap = wmp_mgr->GetWorldMapArray();
	}
}

/* replace the current world map but sync areas available in old and new */
void Interface::UpdateWorldMap(const ResRef& wmResRef)
{
	DataStream* wmp_str = gamedata->GetResourceStream(wmResRef, IE_WMP_CLASS_ID);
	PluginHolder<WorldMapMgr> wmp_mgr = MakePluginHolder<WorldMapMgr>(IE_WMP_CLASS_ID);

	if (!wmp_str || !wmp_mgr || !wmp_mgr->Open(wmp_str, nullptr)) {
		Log(LogLevel::Error, "Core", "Could not update world map {}", wmResRef);
		return;
	}

	std::unique_ptr<WorldMapArray> new_worldmap = wmp_mgr->GetWorldMapArray();
	WorldMap* wm = worldmap->GetWorldMap(0);
	WorldMap* nwm = new_worldmap->GetWorldMap(0);

	unsigned int ec = wm->GetEntryCount();
	//update status of the previously existing areas
	for (unsigned int i = 0; i < ec; i++) {
		const WMPAreaEntry* ae = wm->GetEntry(i);
		WMPAreaEntry* nae = nwm->GetArea(ae->AreaResRef);
		if (nae) {
			nae->SetAreaStatus(ae->GetAreaStatus(), BitOp::SET);
		}
	}

	worldmap = std::move(new_worldmap);
	WorldMapName[0] = wmResRef;
}

void Interface::LoadProgress(int percent)
{
	if (config.UseAsLibrary) return;
	loadProgress = percent;
	// without a loading window GemRB redraws the same picture: nothing to do
	Control* prog = winmgr ? GetControl<Control>("LOAD_PROG", 0) : nullptr;
	if (!prog) return;

	prog->SetValue(Control::value_t(percent));
	WindowManager::CursorFeedback cur = winmgr->SetCursorFeedback(WindowManager::MOUSE_NONE);
	winmgr->DrawWindows();
	winmgr->SetCursorFeedback(cur);
	// ensure the EndLoadScreen callback runs only once per each started load screen
	if (percent == 100) {
		prog->SetDisabled(true);
	}
	VideoDriver->SwapBuffers(0);
	if (presentFrame) presentFrame();
}

int Interface::WriteCharacter(StringView name, const Actor* actor) const
{
	if (!actor) {
		return -1;
	}
	auto gm = GetImporter<ActorMgr>(IE_CRE_CLASS_ID);
	if (gm == nullptr) {
		return -1;
	}

	const std::string file(name);
	// the game's folder, else the folder the saves go to (GemRB's profile folder)
	path_t path = PathJoin(config.GamePath, config.GameCharactersPath);
	std::array<path_t, 2> chrPaths { path, PathJoin(config.SavePath, config.GameCharactersPath) };
	if (HasFeature(GFFlags::HAS_EE_EFFECTS)) {
		chrPaths[0] = "";
	}
	bool saved = false;
	for (const auto& chrPath : chrPaths) {
		if (chrPath.empty()) continue;
		FileStream str;
		if (!str.Create(chrPath, file, IE_CHR_CLASS_ID)) continue;
		if (gm->PutActor(&str, actor, true) < 0) continue;
		if (!str.Close()) continue;
		saved = true;
		path = chrPath;
		break;
	}
	if (!saved) {
		Log(LogLevel::Warning, "Core", "Character cannot be saved: {}", file);
		return -1;
	}

	//write the BIO string
	if (!HasFeature(GFFlags::NO_BIOGRAPHY)) {
		FileStream str;
		if (!str.Create(path, file, IE_BIO_CLASS_ID)) return -1;
		//never write the string reference into this string
		std::string mbstr = GetMBString(actor->GetVerbalConstant(Verbal::Bio), STRING_FLAGS::STRREFOFF);
		str.Write(mbstr.data(), mbstr.length());
	}
	return 0;
}

int GameData::LoadCreature(const ResRef& creature, unsigned int PartySlot, bool character, CREVersion versionOverride)
{
	Actor* actor;
	if (character) {
		path_t file = std::string(creature.c_str()) + ".chr";
		path_t nPath = PathJoin(core->config.SavePath, core->config.GameCharactersPath, file);
		if (!FileExists(nPath)) {
			nPath = PathJoin(core->config.GamePath, core->config.GameCharactersPath, file);
		}

		DataStream* stream = FileStream::OpenFile(nPath);
		auto actormgr = GetImporter<ActorMgr>(IE_CRE_CLASS_ID, stream);
		if (!actormgr) {
			return -1;
		}
		actor = actormgr->GetActor(PartySlot);
	} else {
		actor = GetCreature(creature, PartySlot);
	}

	if (!actor) {
		return -1;
	}

	if (versionOverride != CREVersion::GemRB) {
		actor->creVersion = versionOverride;
	}

	actor->AreaName = core->GetGame()->CurrentArea;
	if (actor->BaseStats[IE_STATE_ID] & STATE_DEAD) {
		actor->SetStance(IE_ANI_TWITCH);
	} else {
		actor->SetStance(IE_ANI_AWAKE);
	}
	actor->SetOrientation(S, false);

	if (PartySlot == 0) {
		return core->GetGame()->AddNPC(actor);
	} else {
		return core->GetGame()->JoinParty(actor, JP_JOIN | JP_INITPOS);
	}
}

}
