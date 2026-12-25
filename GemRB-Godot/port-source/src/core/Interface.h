// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Interface: the global `core` the game objects reach for. Only the parts
// the ported code reads so far: features from gemrb.ini, the game, the time constants
// and the bits of GameControl/DialogHandler state (viewport, cutscene, dialog, fades)
// that script scheduling depends on. It always exists, so tests without a UI run.
#pragma once

#include "SaveGameIterator.h"
#include "SaveGameAREExtractor.h"
#include "Calendar.h"
#include "DataFileMgr.h"
#include "IniFile.h"

#include "Plugin.h"
#include "ResourceSource.h"
#include "StringMgr.h"
#include "TlkFile.h"
#include "Tables.h"
#include "Audio.h"
#include "Orientation.h"
#include "DataStream.h"
#include "GameTime.h"
#include "GlobalTimer.h"
#include "ProjectileServer.h"
#include "ResRef.h"
#include "StringMap.h"

#include <functional>
#include <map>
#include <unordered_map>
#include <array>
#include <vector>
#include "GFFlags.h"
#include "ScriptEngine.h"
#include "Timer.h"
#include "Video.h"
#include "EventMgr.h"
#include <deque>
#include "Game.h"
#include "GameData.h" // as in GemRB Interface.h
#include "Region.h"
#include "Control.h" // as in GemRB Interface.h (ItemDragOp)

#include <bitset>
#include <memory>
#include <vector>
#include <cstdint>

namespace ie {

class Store;

class KeyMap;

class WorldMap;
class WorldMapArray;

class TlkFile;

class Actor;
class Item;
class Map;
class EffectQueue;
class Effect;
class GameControl;
class WindowManager;
class Tooltip;
class Font;
class ScriptEngine;
class MusicMgr;
class Container;
class CREItem;
class Label;
class TextArea;

// GemRB Interface.h: an item held by the mouse (inventory, containers, stores)
struct ItemDragOp : public Control::ControlDragOp {
	CREItem* item;

	explicit ItemDragOp(CREItem* item);
	~ItemDragOp() override;

private:
	static Control dragDummy;
};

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

// GemRB Interface.h
//quitflags
#define QF_NORMAL       0
#define QF_QUITGAME     1 // Quit current game
#define QF_EXITGAME     2 // Quit current game and then set QF_KILL
#define QF_CHANGESCRIPT 4
#define QF_LOADGAME     8
#define QF_ENTERGAME    16
#define QF_KILL         32 // Exit GemRB

//events that are called out of drawwindow
//they wait until the condition is right

//autopause
enum class AUTOPAUSE : ieDword {
	UNUSABLE = 0,
	ATTACKED = 1,
	HIT = 2,
	WOUNDED = 3,
	DEAD = 4,
	NOTARGET = 5,
	ENDROUND = 6,
	ENEMY = 7,
	TRAP = 8,
	SPELLCAST = 9,
	GENERIC = 10 //needed for Android stuff
};

//pause flags
#define PF_QUIET  1 //no feedback
#define PF_FORCED 2 //pause even in cutscene/dialog

/** ea relations (derivated from 2 actor's EA value) */
#define EAR_FRIEND  0
#define EAR_NEUTRAL 1
#define EAR_HOSTILE 2

/** Max size of actor's ground circle (PST) */
#define MAX_CIRCLE_SIZE 3

/** Summoning */
#define EAM_SOURCEALLY  0
#define EAM_SOURCEENEMY 1
#define EAM_ENEMY       2
#define EAM_ALLY        3
#define EAM_NEUTRAL     4
#define EAM_DEFAULT     5
//
#define STAT_CON_HP_NORMAL  0
#define STAT_CON_HP_WARRIOR 1
#define STAT_CON_HP_MIN     2
#define STAT_CON_HP_REGEN   3
#define STAT_CON_FATIGUE    4
#define STAT_CON_TNO_REGEN  4

#define STAT_DEX_REACTION 0
#define STAT_DEX_MISSILE  1
#define STAT_DEX_AC       2

#define STAT_INT_LEARN     0
#define STAT_INT_MAXLEVEL  1
#define STAT_INT_MAXNUMBER 2


enum class PauseState {
	Off = 0,
	On = 1,
	Toggle = 2
};

enum RESOURCE_DIRECTORY {
	DIRECTORY_CHR_PORTRAITS,
	DIRECTORY_CHR_SOUNDS,
	DIRECTORY_CHR_EXPORTS,
	DIRECTORY_CHR_SCRIPTS
};

enum FeedbackType {
	FT_TOHIT = 1,
	FT_COMBAT = 2,
	FT_ACTIONS = 4, // handled by Actor::CommandActor
	FT_STATES = 8,
	FT_SELECTION = 16, // handled by Actor::PlaySelectionSound
	FT_MISC = 32,
	FT_CASTING = 64,

	FT_ANY = 0xffff
};

//sloteffects (querysloteffect returns it)
#define SLOT_EFFECT_NONE    0
#define SLOT_EFFECT_ITEM    1 //normal equipped item
#define SLOT_EFFECT_FIST    2 //fist slot
#define SLOT_EFFECT_MAGIC   3 //magic weapon slot
#define SLOT_EFFECT_MELEE   4 //normal weapon slot
#define SLOT_EFFECT_MISSILE 5 //quiver slots
#define SLOT_EFFECT_LEFT    6 //shield (left hand) slot
#define SLOT_EFFECT_HEAD    7 //head slot
#define SLOT_EFFECT_ALIAS   100 // marker for aliased slots

struct DamageInfoStruct {
	ieStrRef strref;
	unsigned int resist_stat;
	unsigned int value;
	int iwd_mod_type;
	int reduction;
	int chunking;
	// maybe also add the ac bonus and/or the DL_ constants
};

struct TimeStruct {
	const unsigned int defaultTicksPerSec = 15;
	unsigned int ticksPerSec;
	unsigned int round_sec;
	unsigned int turn_sec;
	unsigned int round_size; // in ticks
	unsigned int rounds_per_turn;
	unsigned int attack_round_size;
	unsigned int hour_sec;
	unsigned int hour_size;
	unsigned int day_sec;
	unsigned int day_size;
	unsigned int fade_default = 20;
	unsigned int fade_reset;

	int GetHour(unsigned int time) const { return (time / defaultTicksPerSec) % day_sec / hour_sec; }
	tick_t Ticks2Ms(unsigned int ticks) const { return ticks * 1000 / defaultTicksPerSec; }
};

struct SlotType {
	ieDword slot;
	ieDword slotType;
	ieDword slotTip;
	ieDword slotID;
	ieDword slotEffects = 100; // SLOT_EFFECT_ALIAS
	ieDword slotFlags;
	ResRef slotResRef;
};

class MoviePlayer;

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

	TimeStruct Time {};

	GameData* gamedata = nullptr;
	Game* game = nullptr; // Interface::LoadGame makes it; ours is made at the end of Init
	std::bitset<size_t(GFFlags::count)> gameFlags;

	// GemRB: the game control (the area view the Godot side shows), the global timer,
	// the projectile server and the cutscene runner
	GameControl* gamectrl = nullptr;
	GlobalTimer timer;
	std::unique_ptr<ProjectileServer> projServer;
	Scriptable* CutSceneRunner = nullptr;
	bool update_scripts = true;
	GameControl* GetGameControl() const { return game ? gamectrl : nullptr; }
	// the port's: the Godot side makes the GameControl and hands it here (GemRB's
	// GUI scripts build it as a window control)
	void SetGameControl(GameControl* gc) { gamectrl = gc; }
	const std::unique_ptr<ProjectileServer>& GetProjectileServer() const noexcept;
	ieStrRef UpdateString(ieStrRef strref, const String& text) const;
	Scriptable* GetCutSceneRunner() const { return CutSceneRunner; };
	void SetCutSceneRunner(Scriptable* runner) { CutSceneRunner = runner; };
	void SetCutSceneMode(bool active);
	// GemRB Interface::GameLoop: one game update (or, paused, the camera and the fades only)
	bool GSUpdate(bool update);
	void GameLoop();
	// the port's: how long an update lasts, when tests run the game faster (0: GemRB's)
	tick_t updateInterval = 0;
	// Not in GemRB: the moment the running game update was due. GemRB's loop relies on a steady
	// 60 frames a second; at other rates every update comes a little late and the global timer,
	// measuring for itself, drops some. The caller keeps the beat and tells the timer.
	tick_t updateDue = 0;
	tick_t GetUpdateTime() const { return updateDue ? updateDue : GetMilliseconds(); }
	tick_t GetUpdateInterval() const { return updateInterval ? updateInterval : 1000 / Time.ticksPerSec; }
	void AskAndExit();
	void DisableGameControl(bool disable) const;
	bool InCutSceneMode(bool checkDialog = true) const;
	void ApplySpell(const ResRef& spellRef, Actor* target, Scriptable* caster, int level) const;
	void ApplySpellPoint(const ResRef& spellRef, Map* area, const Point& pos, Scriptable* caster, int level) const;
	int ApplyEffect(std::unique_ptr<Effect> fx, Actor* target, Scriptable* caster) const;
	int ApplyEffectQueue(EffectQueue* fxqueue, Actor* actor, Scriptable* caster) const;
	int ApplyEffectQueue(EffectQueue* fxqueue, Actor* actor, Scriptable* caster, Point p) const;
	PauseState TogglePause() const;
	bool SetPause(PauseState pause, int flags = 0) const;
	bool Autopause(AUTOPAUSE flag, Scriptable* target) const;
	bool IsFreezed() const;
	// the window manager's view groups (GUI port, stage 10): reported until then
	void ToggleViewsVisible(bool visible, const ScriptingGroup_t& group);
	// GemRB Interface::Main's per-frame GUI pass (InterfaceGUI.cpp)
	void HandleEvents();
	void HandleGUIBehaviour(GameControl* gc);
	// GemRB Interface::InitAudio and what it makes (InterfaceAudio.cpp). The device is whoever
	// calls AudioMixer::Mix; without one set before Init the sounds go nowhere (NullSound).
	void InitAudio();
	void ShutdownAudio();
	bool ReadMusicTable(const ResRef& name, int col);
	bool ReadSoundChannelsTable();
	// the parts GemRB runs on threads of their own: ambients and music, once a frame
	void UpdateAudio();
	PluginHolder<AudioBackend> AudioDriver = std::make_shared<NullSound>();
	const PluginHolder<AudioBackend>& GetAudioDrv() const { return AudioDriver; }
	AmbientMgr& GetAmbientManager();
	MusicLoop& GetMusicLoop();
	SpatialMonitor& GetAudioSpatialMonitor();
	AudioPlayback& GetAudioPlayback();
	const PluginHolder<MusicMgr>& GetMusicMgr() const { return music; }
	const ieVariable& GetMusicPlaylist(size_t SongType) const;
	void DisableMusicPlaylist(size_t SongType);
	std::unique_ptr<AmbientMgr> ambientManager;
	std::unique_ptr<MusicLoop> musicLoop;
	std::unique_ptr<SpatialMonitor> audioSpatialMonitor;
	std::unique_ptr<AudioPlayback> audioPlayback;
	PluginHolder<MusicMgr> music;
	std::vector<ieVariable> musiclist;
	// GemRB Interface::PlayMovie: plays to its end or until a key or click, then returns 0;
	// -1 when there is no such movie
	int PlayMovie(const ResRef& movieRef);
	bool PlayingMovie() const;
	void StopMovie() const;
	std::shared_ptr<MoviePlayer> moviePlayer;
	void ToggleViewsEnabled(bool enabled, const ScriptingGroup_t& group) const;

	void Init(GameData& gd); // reads the features, starts the path scheduler
	// Interface::~Interface: stops the path scheduler's worker threads
	void Shutdown();
	// Interface::HasFeature
	// Interface: the container the GUI shows (CurrentContainer, UseContainer)
	Container* CurrentContainer = nullptr;
	bool UseContainer = false;
	Container* GetCurrentContainer() { return CurrentContainer; }
	// GemRB Interface: the store the GUI shows (stores, bags)
	Store* CurrentStore = nullptr;
	Store* GetCurrentStore();
	void CloseCurrentStore();
	Store* SetCurrentStore(const ResRef& resName, ieDword owner);
	ieStrRef GetRumour(const ResRef& dlgref);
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
		int SaveAsOriginal = 1; // if true, saves files in compatible mode
		std::string GamePath; // the game's install folder (set by the Godot side)
		std::string CachePath = "Cache2"; // InterfaceConfig: relative to the working folder, as GemRB
		std::string SavePath; // InterfaceConfig: defaults to GamePath
		std::string GameCharactersPath = "characters"; // InterfaceConfig, as the three below
		std::string GamePortraitsPath = "portraits";
		std::string GameSoundsPath = "sounds";
		std::string GameScriptsPath = "scripts";
		bool KeepCache = false;
		bool MultipleQuickSaves = false; // InterfaceConfig
		std::string GameType = "auto";
		int Width = 640; // InterfaceConfig: the game window (the viewer sets its own)
		int Height = 480;
		int GUIEnhancements = 23;
		int MaxPartySize = 6; // InterfaceConfig: 1 to 10
		int8_t EdgeScrollOffset = 5; // InterfaceConfig
		int MouseFeedback = 0;
		int GamepadSupport = 1;
		bool CheatFlag = false;
	} config;
	/** CheatKey support */
	void EnableCheatKeys(int Flag) { config.CheatFlag = Flag > 0; }
	bool CheatEnabled() const { return config.CheatFlag; }

	// Interface::SetEventFlag: GUI updates waiting for the next frame (EF_*)
	void SetEventFlag(int flag) { EventFlag |= flag; }
	void ResetEventFlag(int flag) { EventFlag &= ~flag; }
	// GemRB Interface::LoadSprites: the cursors (MainCursorsImage's cycles) and the PST
	// ground circle bitmaps; the Godot side draws them
	ResRef MainCursorsImage;
	ResRef ScrollCursorBam;
	ResRef TextCursorBam;
	std::deque<Timer> timers;
	ResRef TextFontResRef, ButtonFontResRef;
	ResRef TooltipFontResRef, tooltipBG; // GemRB Interface: the tooltip font and TooltipBack BAM
	std::unique_ptr<class TooltipBackground> TooltipBG;
	// GemRB Interface fonts: LoadFonts fills this from fonts.2da in the text stage; until then
	// every lookup finds nothing, as GemRB's GetFont does for an unknown font
	std::map<ResRef, Holder<Font>> fonts;
	Holder<Font> GetFont(const ResRef& ref) const
	{
		auto i = fonts.find(ref);
		return i != fonts.end() ? i->second : nullptr;
	}
	Holder<Font> GetTextFont() const { return GetFont(TextFontResRef); }
	Holder<Font> GetButtonFont() const { return GetFont(ButtonFontResRef); }
	// GemRB Interface::GetScrollCursorSprite: the edge-scroll arrow for a direction
	Holder<Sprite2D> GetScrollCursorSprite(orient_t orient, int spriteNum) const;
	Holder<Sprite2D> GetCursorSprite() const;
	// GemRB Interface: the palettes of gemrb.ini (GameData loads them here)
	const ColorPal<16>& GetPalette16(uint8_t idx) const { return gamedata->GetPalette16(idx); }
	const ColorPal<32>& GetPalette32(uint8_t idx) const { return gamedata->GetPalette32(idx); }
	const ColorPal<256>& GetPalette256(uint8_t idx) const { return gamedata->GetPalette256(idx); }
	// GemRB Interface: the message window's controls (the "MsgSys" group MessageWindow sets up)
	Label* GetMessageLabel() const;
	TextArea* GetMessageTextArea(int which = 0) const;
	// GemRB Interface: the GUI hotkeys of keymap.2da and keymap.ini
	std::unique_ptr<KeyMap> keyMap;
	const std::unique_ptr<KeyMap>& GetKeyMap() const { return keyMap; }
	// GemRB Interface: the item on the mouse
	const ItemDragOp* GetDraggedItem() const { return DraggedItem.get(); }
	void ReleaseDraggedItem();
	void DragItem(CREItem* item, const ResRef& Picture);
	int CanMoveItem(const CREItem* item) const;
	std::unique_ptr<ItemDragOp> DraggedItem;
	void LoadFonts();
	Timer& SetTimer(const EventHandler&, tick_t interval, int repeats = -1);
	// GemRB Interface::GameLoop's timer pass, run by the Godot side each frame
	void UpdateTimers(tick_t time);
	ResRef GroundCircleBam[MAX_CIRCLE_SIZE];
	int GroundCircleScale[MAX_CIRCLE_SIZE] {};
	std::vector<Holder<Sprite2D>> Cursors;
	std::array<std::array<Holder<Sprite2D>, 6>, MAX_CIRCLE_SIZE> GroundCircles;
	void LoadSprites();
	// GemRB Interface mouse scroll speed (the options' "Mouse Scroll Speed" sets it)
	int mousescrollspd = 10;
	void SetMouseScrollSpeed(int speed) { mousescrollspd = speed * 2; }
	int GetMouseScrollSpeed() const { return mousescrollspd; }
	// GemRB Interface::HasCurrentArea
	bool HasCurrentArea() const;
	// GemRB Interface::winmgr: the screen's windows; the Godot side makes it with its video driver
	std::unique_ptr<WindowManager> winmgr;
	WindowManager* GetWindowManager() const { return winmgr.get(); }
	// GemRB Interface::CreateTooltip: fonts, the tooltip colours (DisplayMessage) and its
	// background come with the text stage; until then the tooltip has no font and draws nothing
	Tooltip CreateTooltip();
	// GemRB Interface::StartGameControl
	GameControl* StartGameControl();
	// GemRB Interface::ResetActionBar
	void ResetActionBar()
	{
		GetDictionary().Set("ActionLevel", 0);
		SetEventFlag(EF_ACTION);
	}
	int EventFlag = 0;

	const AudioSettings& GetAudioSettings() const { return audioSettings; }
	// Interface's world map (WMP), loaded with the game (Interface::LoadGame)
	std::unique_ptr<WorldMapArray> worldmap;
	ResRef WorldMapName[2] = { "WORLDMAP", "" };
	/** Gets the WorldMap class, returns the current worldmap or the first worldmap containing the area*/
	WorldMap* GetWorldMap() const;
	WorldMap* GetWorldMap(const ResRef& area) const;
	/** Get the Save game manager */
	const std::unique_ptr<SaveGameIterator>& GetSaveGameIterator() const { return sgIterator; }
	// GemRB Interface: the base name of GAM and SAV files (the INIConfig without its extension)
	ResRef GameNameResRef = "baldur";
	// GemRB Interface::saveGameAREExtractor: the save the game was loaded from
	SaveGameAREExtractor saveGameAREExtractor;
	// GemRB Interface::INIbeasts (pst's beast.ini)
	const DataFileMgr* GetBeastsINI() const { return INIbeasts.get(); }
	PluginHolder<DataFileMgr> INIbeasts;
	// GemRB Interface::GetCalendar (months.2da), made in Interface::Init
	std::unique_ptr<Calendar> calendar;
	const std::unique_ptr<Calendar>& GetCalendar() const { return calendar; }
	// GemRB Interface::GetResDataINI: resdata.ini (PST) or sounds.ini (IWD), monster sounds
	DataFileMgr* GetResDataINI() const { return INIresdata.get(); }
	PluginHolder<DataFileMgr> INIresdata;
	/** GemRB Interface::SavedExtension: 2 for a file saved first, 1 for one saved last, 0 for others */
	int SavedExtension(const path_t& filename) const;
	std::unique_ptr<SaveGameIterator> sgIterator = std::make_unique<SaveGameIterator>();
	AudioSettings audioSettings;

	// Interface::GetString / GetMBString: dialog.tlk text. The Godot side opens the
	// string table (IEResources) and lends it here.
	const TlkFile* strings = nullptr;
	String GetString(ieStrRef strref, STRING_FLAGS options = STRING_FLAGS::NONE) const;
	String GetString(HCStrings idx, STRING_FLAGS options = STRING_FLAGS::NONE) const;
	std::string GetMBString(ieStrRef strref, STRING_FLAGS options = STRING_FLAGS::NONE) const;

	// Interface::LoadInitialValues: an area's starting locals from PST's var.var
	void LoadInitialValues(const ResRef& name, ieVarsMap& map) const;
	// Interface: the item type and slot tables (InterfaceSlots.cpp)
	void InitItemTypes();
	ieDword FindSlot(unsigned int idx) const;
	ieDword QuerySlot(unsigned int idx) const;
	ieDword QuerySlotType(unsigned int idx) const;
	ieDword QuerySlottip(unsigned int idx) const;
	ieDword QuerySlotID(unsigned int idx) const;
	ieDword QuerySlotFlags(unsigned int idx) const;
	ieDword QuerySlotEffects(unsigned int idx) const;
	const ResRef& QuerySlotResRef(unsigned int idx) const;
	int GetArmorFailure(unsigned int itemtype) const;
	int GetShieldPenalty(unsigned int itemtype) const;
	int GetCriticalMultiplier(unsigned int itemtype) const;
	int GetCriticalRange(unsigned int itemtype) const;
	int CanUseItemType(int slottype, const Item* item, const Actor* actor = nullptr, bool feedback = false, bool equipped = false) const;
	size_t GetInventorySize() const { return SlotTypes - 1; }
	std::vector<ieDword> slotmatrix; // itemtype vs slottype
	std::vector<std::vector<int>> itemtypedata; //armor failure, critical multiplier, critical range
	std::vector<SlotType> slotTypes;
	TableMgr::index_t ItemTypes = 0;
	size_t SlotTypes = 0; // this is the same as the inventory size

	// Interface: rule tables and queries (InterfaceRules.cpp, ported by name)
	using tokens_t = std::unordered_map<ieVariable, String, CstrHashCI>;
	tokens_t tokens;
	tokens_t& GetTokenDictionary();
	const String& GetToken(const ieVariable& key, const String& fallback = {}) const;
	// GemRB Interface: saving
	// GemRB Interface::LoadGameData, SetupLoadGame, LoadGame and QuitGame (Interface.cpp).
	// The main loop's QF_ flags are handled by the host (godot/IEArea, as Interface::Main).
	struct LoadGameData {
		Holder<SaveGame> save;
		GAMVersion versionOverride = GAMVersion::GemRB;
	};
	LoadGameData gameToLoad;
	// GemRB Interface::SetNextScript: the GUI script whose OnLoad runs on the next frame
	std::string nextScript;
	void SetNextScript(const std::string& script) { nextScript = script; QuitFlag |= QF_CHANGESCRIPT; }
	void SetupLoadGame(Holder<SaveGame> save, GAMVersion verOverride);
	void LoadGame(Holder<SaveGame> save, GAMVersion verOverride);
	void QuitGame(int backtomain);
	// GemRB Interface.cpp (InterfaceRules.cpp): used by the effect opcodes
	Actor* SummonCreature(const ResRef& resource, const ResRef& animRes, Scriptable* Owner, const Actor* target, const Point& position, int eamod, int level, std::unique_ptr<Effect> fx, bool sexmod = true);
	std::unique_ptr<Effect> GetEffect(const ResRef& resname, int level, const Point& p);
	void GetResRefFrom2DA(const ResRef& resref, ResRef& resource1, ResRef& resource2, ResRef& resource3) const;
	const std::vector<ieDword>* GetListFrom2DA(const ResRef& resref);
	std::vector<ieDword> GetListFrom2DAInternal(const ResRef& resref) const;
	int ResolveStatBonus(const Actor* actor, const ResRef& tableName, ieDword flags = 0, int value = 0);
	StringMap<std::vector<ieDword>> lists;
	int SwapoutArea(Map* map) const;
	void UpdateWorldMap(const ResRef& wmResRef);
	int WriteGame(const path_t& folder);
	int WriteWorldMap(const path_t& folder);
	int CompressSave(const path_t& folder, bool overrideRunning);
	std::multimap<ieDword, DamageInfoStruct> DamageInfoMap;
	int MaximumAbility = 25; // gemrb.ini [resources] MaximumAbility
	int GetMaximumAbility() const { return MaximumAbility; }
	int FeedbackLevel = 0;
	ResRef GlobalScript = "BALDUR";
	bool DitherSprites = true;
	bool ReadDamageTypeTable();
	bool ReadGameTimeTable();
	int GetArmorPenalty(unsigned int itemtype) const;
	int CheckItemType(const Item* item, int slotType) const;
	void SetFeedbackLevel(int level);
	/** returns true if the passed feedback type is enabled */
	bool HasFeedback(int type) const;
	int GetStrengthBonus(int column, int value, int ex) const;
	int GetIntelligenceBonus(int column, int value) const;
	int GetDexterityBonus(int column, int value) const;
	int GetConstitutionBonus(int column, int value) const;
	int GetCharismaBonus(int column, int value) const;
	int GetLoreBonus(int column, int value) const;
	int GetWisdomBonus(int column, int value) const;
	void InitAbilityTables(); // the abilityTables line of Interface::Init
	ieDword TranslateStat(const std::string& statName);
	// GemRB's GUI scripts (Python there) become C++ with the GUI port (stage 10). Until
	// then the engine below answers every call by reporting it, so the game logic that
	// opens a window (the death window, party reform, load screens) runs as GemRB's.
	PluginHolder<ScriptEngine> GetGUIScriptEngine() const;

	// Interface::IsAvailable: whether an importer for the resource class is linked in
	// (GemRB asks its plugin manager; the port links its importers statically)
	bool IsAvailable(int filetype) const;
	// Interface::LoadProgress: moves the loading window's bar and redraws it. Loading runs
	// inside one Godot frame, so presentFrame (set by the Godot side) shows the drawing at once.
	void LoadProgress(int percent);
	int loadProgress = 0;
	std::function<void()> presentFrame;
	std::function<void()> pollInput; // likewise for the input, while a movie plays

	// InterfaceCharacters.cpp: the start screen and character creation's calls
	void UpdateMasterScript();
	/** saves an exported character (CHR and BIO) in the characters folder */
	int WriteCharacter(StringView name, const Actor* actor) const;

	bool HasFeature(GFFlags flag) const { return gameFlags[size_t(flag)]; }
	void SetFeature(GFFlags flag, bool set = true) { gameFlags[size_t(flag)] = set; }
	// Interface::GetDictionary: the engine variables (gemrb.cfg, baldur.ini and the GUI's)
	/** GemRB Interface::ApplyTooltipDelay: the "Tooltips" variable to the window manager's delay */
	void ApplyTooltipDelay() const;
	/** GemRB Interface::SaveConfig */
	bool SaveConfig();
	/** GemRB Interface::QuitFlag: the main loop's QF_ bits (handled by the host) */
	int QuitFlag = QF_NORMAL;
	variables_t& GetDictionary();
	const variables_t& GetDictionary() const;
	Game* GetGame() const { return game; }
	// Interface::LoadSymbol / GetSymbol: IDS tables by index, loaded through GameData
	int LoadSymbol(const ResRef& name);
	PluginHolder<SymbolMgr> GetSymbol(int index) const { return index >= 0 && size_t(index) < symbols.size() ? symbols[size_t(index)] : nullptr; }
	std::vector<std::shared_ptr<IdsTable>> symbols;
	// GemRB Interface::DelSymbol: frees an IDS table loaded with LoadSymbol
	bool DelSymbol(unsigned int index)
	{
		if (index >= symbols.size() || !symbols[index]) return false;
		symbols[index].reset();
		return true;
	}
	// Interface::GetDeathVarFormat: the global a creature's death counts in
	static RuntimeFormat GetDeathVarFormat() { return { deathVarFormat }; }
	static inline const char* deathVarFormat = "SPRITE_IS_DEAD{}";
};

extern Interface* core;

template<typename T>
void SetTokenAsString(const ieVariable& key, T&& newValue)
{
	core->GetTokenDictionary()[key] = StringFromUtf8(std::format("{}", std::forward<T>(newValue)));
}

// Strings/StringConversion.h StringFromTLK: text stored in the game's TLK encoding
String StringFromTLK(std::string_view tlkview);
// TlkTokens.cpp: GemRB TLKImporter's built-in and tokentxt.2da tokens, for the string table
void InstallTlkTokens(class TlkFile& tlk);
// StringConversion.h TLKStringFromString: text in the game's TLK encoding, cut at a NUL
std::string TLKStringFromString(const String& string);
template<size_t N>
String StringFromTLK(const FixedString<N>& tlkview)
{
	return StringFromTLK(tlkview.view());
}
template<typename T>
	requires std::same_as<T, ResRef>
String StringFromTLK(const T& tlkview)
{
	return StringFromTLK(std::string_view(tlkview.c_str()));
}

} // namespace ie
