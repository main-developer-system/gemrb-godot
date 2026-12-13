// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Interface: the global `core` the game objects reach for. Only the parts
// the ported code reads so far: features from gemrb.ini, the game, the time constants
// and the bits of GameControl/DialogHandler state (viewport, cutscene, dialog, fades)
// that script scheduling depends on. It always exists, so tests without a UI run.
#pragma once

#include "Game.h"
#include "Region.h"

#include <cstdint>

namespace ie {

class GameData;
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

	// GameControl / DialogHandler / WindowManager state
	Region viewport;              // GameControl::Viewport, in area pixels
	bool cutscene = false;        // ScreenFlags::Cutscene (InCutSceneMode)
	bool inDialog = false;        // GameControl::InDialog
	uint32_t dialogueFlags = 0;   // GameControl::DialogueFlags
	const Scriptable* dialogTarget = nullptr; // DialogHandler::InDialog(scr) holds for the speaker and target
	const Scriptable* dialogSpeaker = nullptr;
	bool fading = false;          // GlobalTimer::IsFading
	Scriptable* cutSceneRunner = nullptr;

	void Init(GameData& gd); // reads the features
	Game* GetGame() { return &game; }
	bool InCutSceneMode() const { return cutscene; }
	bool DialogInvolves(const Scriptable* s) const { return inDialog && (s == dialogTarget || s == dialogSpeaker); }
};

extern Interface* core;

} // namespace ie
