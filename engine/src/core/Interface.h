// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Interface: the global `core` the game objects reach for. Only the parts
// the ported code reads so far: features from gemrb.ini, the game, the time constants
// and the bits of GameControl/DialogHandler state (viewport, cutscene, dialog, fades)
// that script scheduling depends on. It always exists, so tests without a UI run.
#pragma once

#include "Audio.h"
#include "DataStream.h"
#include "GameTime.h"
#include "ResRef.h"
#include "StringMap.h"

#include <unordered_map>
#include <vector>
#include "GFFlags.h"
#include "Game.h"
#include "Region.h"

#include <bitset>
#include <memory>
#include <vector>
#include <cstdint>

namespace ie {

class Actor;
class Container;
class CREItem;

class ItemList {
public:
	std::vector<ResRef> ResRefs;
	//if count is odd and the column titles start with 2, the random roll should be 2d((c+1)/2)-1
	bool WeightOdds;

	ItemList(std::vector<ResRef> refs, int label)
		: ResRefs(std::move(refs))
	{
		if ((ResRefs.size() & 1) && label == 2) {
			WeightOdds = true;
		} else {
			WeightOdds = false;
		}
	}
};

//events that are called out of drawwindow
//they wait until the condition is right
#define EF_CONTROL     1 //updates the game window statuses
#define EF_SHOWMAP     2 //starts worldmap
#define EF_PORTRAIT    4 //updates portraits
#define EF_ACTION      8 //updates the actions bar
#define EF_UPDATEANIM  16 //updates avatar animation
#define EF_SEQUENCER   32 //starts sequencer/contingency creation
#define EF_IDENTIFY    64 //starts identify screen
#define EF_SELECTION   128 //selection changed
#define EF_OPENSTORE   256 //open store window
#define EF_EXPANSION   512 //upgrade game request
#define EF_CREATEMAZE  1024 //call the maze generator
#define EF_RESETTARGET 2048 //reset the mouse cursor
#define EF_TARGETMODE  4096 //update the mouse cursor
#define EF_TEXTSCREEN  8192 //start a textscreen

class GameData;

// GemRB InterfaceConfig.h
using variables_t = StringMap<int32_t>;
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
		const unsigned int hour_sec = GameTime::hour_sec;
		const unsigned int hour_size = GameTime::hour_size;
		const unsigned int day_sec = GameTime::day_sec;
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
	// Interface: the container the GUI shows (CurrentContainer, UseContainer)
	Container* CurrentContainer = nullptr;
	bool UseContainer = false;
	Container* GetCurrentContainer() { return CurrentContainer; }
	int CloseCurrentContainer();
	void SetCurrentContainer(const Actor* actor, Container* arg, bool flag = false);
	Actor* GetFirstSelectedPC(bool forced);
	Actor* GetFirstSelectedActor();

	// Interface: the random item tables and item reading (InterfaceItems.cpp)
	int Roll(int dice, int size, int add) const;
	bool ReadItemTable(const ResRef& TableName, const std::string& Prefix);
	bool ReadRandomItems();
	CREItem* ReadItem(DataStream* str) const;
	CREItem* ReadItem(DataStream* str, CREItem* itm) const;
	void SanitizeItem(CREItem* item) const;
	bool ResolveRandomItem(CREItem* itm) const;
	std::unordered_map<ResRef, ItemList, ResRefHash> RtRows;
	ResRef GoldResRef; // MISC07 in bg2

	// InterfaceConfig: the port always runs as the game, never as a conversion library
	struct {
		bool UseAsLibrary = false;
	} config;

	// Interface::SetEventFlag: GUI updates waiting for the next frame (EF_*)
	void SetEventFlag(int flag) { EventFlag |= flag; }
	int EventFlag = 0;

	// Interface::GetAudioPlayback (sounds play from stage 12)
	AudioPlayback& GetAudioPlayback() { return audioPlayback; }
	AudioPlayback audioPlayback;

	bool HasFeature(GFFlags flag) const { return gameFlags[size_t(flag)]; }
	void SetFeature(GFFlags flag, bool set = true) { gameFlags[size_t(flag)] = set; }
	// Interface::GetDictionary: the engine variables (gemrb.cfg, baldur.ini and the GUI's)
	variables_t& GetDictionary();
	Game* GetGame() { return &game; }
	const Game* GetGame() const { return &game; }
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
