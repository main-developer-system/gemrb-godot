// SPDX-License-Identifier: GPL-2.0-or-later
// Shows one of GemRB's areas: its background tiles (TileOverlay::Draw) and its fog
// (FogRenderer); what stands between them Map::DrawMap draws itself, on the map layers of
// GodotVideo. All of it over the ie::Map that GemRB's Game::GetMap loaded (the ARE importer made
// its doors, containers, regions, animations and creatures; the WED importer its tiles
// and walls). The game runs GemRB's own tick (GlobalTimer::Update) on it.
//
// Tiles: every tile frame of the base and overlay tilesets goes into one 8-bit index
// atlas plus one palette texture (256 colors per tile, the color key stored as alpha 0).
// A per-cell texture holds each cell's current tile, secondary tile and overlay mask; a
// fragment shader applies GemRB's layering rules. Tile animations run on the CPU with
// GemRB's frame-advance algorithm and only touch the small cell texture; door tile
// states come from the Map's own TileOverlay (Door::ToggleTiles).
#pragma once

#include "Interface.h"
#include "FogMesh.h"
#include "IEResources.h"
#include "Map.h"

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/shader_material.hpp>

#include <cstdint>
#include <map>
#include <memory>
#include <vector>

namespace godot {

class IEActor;

class IEArea : public Node2D {
	GDCLASS(IEArea, Node2D)

public:
	~IEArea() override;
	// GemRB Game::GetMap(area, true): the area becomes the game's current one
	bool load_are(const Ref<IEResources>& res, const String& are_resref);
	// the WED's area: in the original games an area and its WED share the resref
	bool load_area(const Ref<IEResources>& res, const String& wed_resref, bool layered_water);
	String get_are_name() const { return areName; }
	Array get_area_actors() const; // an IEActor for each creature the area holds
	Dictionary get_are_info() const; // counts and header values, for tools
	// game time in ticks (GemRB Game::GameTime): schedules and the day/night tint read it
	void set_game_time(int ticks);
	int get_game_time() const;
	void set_hour(int hour);
	void make_outdoor(); // for tests: the demo has no area with weather
	int get_hour() const;
	Vector2i get_area_size() const { return Vector2i(width * 64, height * 64); }
	int get_tile_count() const { return int(atlasTiles); }
	PackedStringArray get_door_names() const;
	// GemRB Door::SetDoorOpen as in play: creatures in the way are pushed aside, and a
	// door they block does not close (returns false then)
	bool set_door_open(const String& name, bool open);
	bool is_door_open(const String& name) const;
	String get_door_at(const Vector2i& pos) const; // Door::HitTest; "" if none
	Array get_doors() const; // {name, open, pos, secret, locked} per door
	Array get_containers() const; // {script_name, pos, click, items, flags, trapped, pile}
	String get_open_container() const; // the container an actor opened, or ""
	Dictionary get_dialog_state() const; // in_dialog, message (the message window's text)
	// GemRB's GemRB.LoadWindow (GUIScript): a window from a CHU pack, shown and focused
	int open_window(const String& pack, int id, int position);
	// GemRB's start: the main menu (Start.OnLoad), with no game loaded
	bool start_menu(const Ref<IEResources>& res);
	Ref<Image> get_shown_picture() const;
	void RecordFrame();
	void start_recorder(); // the bug recorder (Recorder.h)
	String save_bug_report(const String& dir);
	bool is_saving_report() const;
	void fit_picture(); // before each frame: the picture fills the window
	Vector2 get_control_position(const String& pack, int window, int control) const;
	godot::String describe_screen() const;
	PackedStringArray describe_windows() const;
	String get_engine_state(const String& store) const; // the tests': loaded areas, the fade, a store's stock
	PackedStringArray get_selected_names() const; // the game's own selection
	void heal_party(); // tests: full hit points for everyone, without touching what they are doing
	void run_gui_function(const String& module, const String& function); // a GemRB GUI script function by name
	String describe_actor(const String& name) const; // the tests': where it is, and GemRB's own dump
	void set_script_debug(int modes); // GemRB's DebugMode bits: 2 cutscenes, 8 actions, 16 triggers
	int evaluate_trigger(const String& trigger, int slot, const String& name = String()); // the tests': 1, 0, or -1 if it does not parse
	bool run_action(const String& action, int slot);
	Array get_regions() const; // {script_name, type, pos, click, destination, trapped, flags}
	// debug outlines of doors, containers and regions (GemRB DEBUG_SHOW_DOORS etc.)
	void set_show_objects(bool show);
	bool get_show_objects() const { return showObjects; }
	// fog of war; off shows the whole area, like GemRB's DEBUG_SHOW_FOG_ALL
	void set_show_fog(bool show);
	bool get_show_fog() const { return showFog; }
	void explore_all(bool explored); // Map::FillExplored
	// Game::JoinParty: the creature explores and is in the party
	void join_party(Node* actor);
	bool is_visible_at(const Vector2i& pos) const;
	bool is_explored_at(const Vector2i& pos) const;
	double get_fog_build_ms() const { return fogBuildMs; }
	// game updates a second: GemRB's 15; tests raise it to play faster than real time
	void set_ticks_per_second(int tps);
	int get_ticks_per_second() const { return ticksPerSecond; }
	// GemRB Interface::SetPause (DF_FREEZE_SCRIPTS): scripts, movement and game animations stop
	void set_paused(bool p);
	bool is_paused() const;
	void set_tint(const Color& c);
	// debug: overwrite the area type / flags (the demo has no outdoor day/night area, so
	// this is how the night and dusk tints are checked)
	void set_area_type(int type, int flags);
	void set_show_walls(bool show);
	bool get_show_walls() const { return showWalls; }

	// GemRB Map::AddActor + Actor::SetPosition: a creature joins the area and the game
	// tick moves it from then on
	bool add_actor(Node* actor, const Vector2i& pos, bool adjust = true);
	void remove_actor(Node* actor);
	int get_search_flags(const Vector2i& pos) const; // PathMapFlags at a navmap point
	int get_material(const Vector2i& pos) const;     // searchmap material 0-15
	Color get_lighting(const Vector2i& pos) const;   // GemRB Map::GetLighting
	int get_game_ticks() const;
	bool has_navigation() const { return map != nullptr; }

	ie::Map* GetMap() const { return map; }
	// the game view goes before the game and core shut down (GemRB ~Interface: winmgr first)
	static void release_shared();

	void _process(double delta) override;

	// Godot's mouse to GemRB: a motion or button event in viewport pixels becomes GemRB's
	// mouse event and goes through its EventMgr to the WindowManager, the game window and
	// GameControl (OnMouseOver/OnMouseDown/OnMouseUp), as SDL events do in GemRB. True if
	// GemRB took it.
	bool gemrb_mouse(const Ref<InputEvent>& event);
	void gemrb_text(const String& text); // typed text, as SDL_TEXTINPUT
	void gemrb_key(int key, int mod = 0, int part = 3); // a GemRB key code (GEM_RETURN...); part: 1 press, 2 release, 3 both
	bool gemrb_key_event(const Ref<InputEvent>& event); // Godot's keyboard, as SDL's events in GemRB
	// GameControl's cursor (IE_CURSOR_*), as it chose it for the spot under the mouse
	int get_gemrb_cursor() const;
	// where the first selected PC stands (GemRB centres the view there on entering a game)
	Vector2i get_protagonist_position() const;
	// for tests: a party member's stat (GemRB Actor::GetStat, or GetBase)
	int get_pc_stat(int slot, int stat, bool base) const;
	void set_pc_stat(int slot, int stat, int value); // for test runs
	// for tests: the opcodes and source spells of a party member's effects, "op/spell" each
	PackedStringArray get_pc_effects(int slot) const;
	// for tests: a party member's filled inventory slots, "slot:item:count" each
	PackedStringArray get_pc_items(int slot) const;
	// for tests: a TLK string as the game resolves it (GemRB Interface::GetString)
	String get_tlk_string(int strref, int flags) const;
	// for tests: GemRB EffectQueue::CreateEffect (by effects.ids-style name, as EffectRef) + Interface::ApplyEffect on a party member;
	// returns ApplyEffect's FX_* result, or -1 when there is no such member
	int apply_pc_effect(int slot, const String& effect, int param1, int param2, int timing, int duration);

protected:
	void _notification(int what);
	static void _bind_methods();

private:
	// GemRB's viewport follows Godot's camera: the visible rect in area pixels and the zoom
	// (GemRB's scale percent is how much area one screen pixel shows: 100 / Godot's zoom)
	void SyncGameView();
	// and Godot's camera follows GemRB's when the game itself moves the view
	void FollowGameView();
	ie::Point lastView; // the viewport both agreed on last
	unsigned lastScale = 100;
	bool viewKnown = false;

	// GemRB Animation::NextFrame timing state, shared by every cell with the same
	// (frame count, fps): they all start at frame 0 together and stay in lockstep.
	struct AnimClock {
		uint32_t count = 1;
		float fps = 15.0f;
		uint64_t starttime = 0, lastTime = 0;
		uint32_t frameIdx = 0;
		bool pausedGap = false;
		bool Advance(uint64_t nowMs, bool frozen); // true if the frame changed
	};
	struct Cell {
		std::vector<uint16_t> frames; // atlas indices
		int secondary = -1;           // atlas index
		uint8_t om = 0;
		uint8_t tileIndex = 0;        // 0 primary, 1 secondary (doors)
		int clock = -1;
	};
	bool BuildTiles(bool layered);
	int AtlasIndex(const ie::Sprite& tile);
	void SyncTileStates();
	void SyncActors();
	bool ShowMap(ie::Map* m);
	void FollowGameArea();
	// GemRB Interface::Main's QuitFlag handling (quit, load and enter a game, next script)
	void HandleQuitFlags();
	// every creature view goes: the game that held the creatures is about to be deleted
	void DropGameViews();
	// the GUI's frame without an area (between quitting a game and entering the next)
	void GUIFrame();
	void FollowActors();
	void DrawWallDebug();
	void DrawObjectDebug();
	void UpdateFogMesh();
	void UpdateTileTint();
	void Clear();
	IEActor* ViewFor(ie::Actor* actor);

	int ClockFor(uint32_t count, float fps);
	void WriteCell(int i);
	void UploadCells();

	Ref<IEResources> resources;
	ie::Map* map = nullptr; // the game owns it
	String areName;

	int width = 0, height = 0;
	uint32_t atlasTiles = 0;
	std::map<std::pair<uint64_t, uint16_t>, uint16_t> atlasIndex; // (TIS, tile) -> atlas
	std::map<uint64_t, ie::TisFile> openTis; // the tilesets, open while the atlas is made
	std::vector<uint8_t> atlasPx, palPx;
	std::vector<Cell> cells;
	std::vector<AnimClock> clocks;
	std::vector<int> overlayClock; // per overlay z: clock id, -1 if none
	std::vector<std::vector<uint16_t>> overlayFrames;
	Ref<Image> cellImage;
	Ref<ImageTexture> cellTex, atlasTex, paletteTex;
	Ref<ShaderMaterial> material;
	RID tileItem, debugItem, objectItem, fogItem;
	bool showWalls = false, showObjects = false, showFog = true, dirty = false;
	Color tileTint = Color(1, 1, 1);
	int tileGrey = 0;
	Vector2 tileGamma = Vector2(1, 1);

	std::map<const ie::Actor*, ObjectID> actorViews; // the IEActor showing each creature
	std::vector<ObjectID> ownViews;                  // views this area made (and frees)

	ie::FogMesh fogMesh;
	std::vector<uint8_t> fogShownExplored, fogShownVisible;
	bool fogDirty = true;
	double fogBuildMs = 0;

	int ticksPerSecond = 15;
	uint64_t lastGameUpdate = 0;
};

} // namespace godot
