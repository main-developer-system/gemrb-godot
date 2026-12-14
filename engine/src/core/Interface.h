// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Interface: the global `core` the game objects reach for. Only the parts
// the ported code reads so far: features from gemrb.ini, the game, the time constants
// and the bits of GameControl/DialogHandler state (viewport, cutscene, dialog, fades)
// that script scheduling depends on. It always exists, so tests without a UI run.
#pragma once

#include "GFFlags.h"
#include "Game.h"
#include "Region.h"

#include <bitset>
#include <memory>
#include <vector>
#include <cstdint>

namespace ie {

class GameData;
class IdsTable;
class Scriptable;

// GameControl DialogueFlags
#define DF_IN_DIALOG         1
#define DF_TALKCOUNT         2
#define DF_UNBREAKABLE       4
#define DF_FREEZE_SCRIPTS    8
#define DF_INTERACT          16
#define DF_IN_CONTAINER      32
#define DF_OPENCONTINUEWINDOW 64
#define DF_OPENENDWINDOW     128
#define DF_POSTPONE_SCRIPTS  256

class Interface {
public:
	// GFFlags read by the game objects, from gemrb.ini [resources]
	struct Features {
		bool startActive = true;        // StartActive
		bool rules3ed = false;          // 3EdRules
		bool pstStateFlags = false;     // PSTStateFlags
		bool efficientOr = false;       // EfficientORTrigger
		bool clearingActionOverride = true; // ClearingActionOverride
		bool cutsceneAreaScripts = false;   // CutsceneAreascripts
		bool areaOverride = false;          // AreaOverride
		bool charNameIsGabber = false;      // CharnameIsGabber
	} features;

	struct TimeConstants {
		const unsigned int defaultTicksPerSec = 15;
	} Time;

	GameData* gamedata = nullptr;
	Game game;
	std::bitset<size_t(GFFlags::count)> gameFlags;

	// GameControl / DialogHandler / WindowManager state
	Region viewport;              // GameControl::Viewport, in area pixels
	bool cutscene = false;        // ScreenFlags::Cutscene (InCutSceneMode)
	bool inDialog = false;        // GameControl::InDialog
	uint32_t dialogueFlags = 0;   // GameControl::DialogueFlags
	const Scriptable* dialogTarget = nullptr; // DialogHandler::InDialog(scr) holds for the speaker and target
	const Scriptable* dialogSpeaker = nullptr;
	bool fading = false;          // GlobalTimer::IsFading
	Scriptable* cutSceneRunner = nullptr;

	void Init(GameData& gd); // reads the features, starts the path scheduler
	// Interface::~Interface: stops the path scheduler's worker threads
	void Shutdown();
	// Interface::HasFeature
	bool HasFeature(GFFlags flag) const { return gameFlags[size_t(flag)]; }
	void SetFeature(GFFlags flag, bool set = true) { gameFlags[size_t(flag)] = set; }
	Game* GetGame() { return &game; }
	// Interface::LoadSymbol / GetSymbol: IDS tables by index, loaded through GameData
	int LoadSymbol(const ResRef& name);
	IdsTable* GetSymbol(int index) const { return index >= 0 && size_t(index) < symbols.size() ? symbols[size_t(index)].get() : nullptr; }
	std::vector<std::shared_ptr<IdsTable>> symbols;
	// Interface::GetDeathVarFormat: the global a creature's death counts in
	static RuntimeFormat GetDeathVarFormat() { return { deathVarFormat }; }
	static inline const char* deathVarFormat = "SPRITE_IS_DEAD{}";
	bool InCutSceneMode() const { return cutscene; }
	bool DialogInvolves(const Scriptable* s) const { return inDialog && (s == dialogTarget || s == dialogSpeaker); }
};

extern Interface* core;

} // namespace ie
