// SPDX-License-Identifier: GPL-2.0-or-later
// Renders an area's tile map (GemRB core/TileMap + TileOverlay::Draw) in one draw call.
//
// All tiles of the base and overlay tilesets go into one 8-bit index atlas plus one
// palette texture (256 colors per tile, the color key stored as alpha 0). A per-cell
// texture holds each cell's current tile, secondary tile and overlay mask; a fragment
// shader applies GemRB's layering rules. Animations run on the CPU with GemRB's exact
// frame-advance algorithm and only touch the small cell texture.
#pragma once

#include "AreFile.h"
#include "Map.h"
#include "Interface.h"
#include "AreaFog.h"
#include "AreaWalls.h"
#include "Door.h"
#include "GameSprite.h"
#include "GameTime.h"
#include "IEResources.h"
#include "WedFile.h"

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/shader_material.hpp>

#include <cstdint>
#include <memory>
#include <vector>

namespace godot {

class IEArea : public Node2D {
	GDCLASS(IEArea, Node2D)

public:
	~IEArea() override;
	bool load_area(const Ref<IEResources>& res, const String& wed_resref, bool layered_water);
	// GemRB AREImporter::GetMap: the WED, then the area's creatures, animations, doors
	// and the rest of its objects. Returns false if the ARE or its WED is missing.
	bool load_are(const Ref<IEResources>& res, const String& are_resref);
	String get_are_name() const { return areName; }
	Array get_area_actors() const; // the IEActors the ARE placed
	Dictionary get_are_info() const; // counts and header values, for tools
	// game time in ticks (GemRB Game::GameTime): schedules and the day/night tint read it
	void set_game_time(int ticks)
	{
		gameTime = unsigned(ticks);
		ie::core->GetGame()->GameTime = gameTime;
	}
	int get_game_time() const { return int(gameTime); }
	void set_hour(int hour)
	{
		gameTime = unsigned(((hour % 24) + 24) % 24) * ie::GameTime::hour_size + ie::GameTime::hour_size / 2;
		ie::core->GetGame()->GameTime = gameTime;
	}
	int get_hour() const { return ie::GameTime::GetHour(gameTime); }
	Vector2i get_area_size() const { return Vector2i(width * 64, height * 64); }
	int get_tile_count() const { return int(atlasTiles); }
	PackedStringArray get_door_names() const;
	// GemRB Door::SetDoorOpen as in play: creatures in the way are pushed aside, and a
	// door they block does not close (returns false then)
	bool set_door_open(const String& name, bool open);
	bool is_door_open(const String& name) const;
	String get_door_at(const Vector2i& pos) const; // Door::HitTest; "" if none
	Array get_doors() const; // {name, open, pos, secret, locked} per ARE door
	// debug outlines of doors, containers and regions (GemRB DEBUG_SHOW_DOORS etc.)
	void set_show_objects(bool show);
	// fog of war (on once an ARE is loaded); off shows the whole area, like GemRB's
	// DEBUG_SHOW_FOG_ALL
	void set_show_fog(bool show);
	bool get_show_fog() const { return showFog; }
	void explore_all(bool explored); // Map::FillExplored
	// Game::JoinParty: the creature explores (IE_EXPLORE) and is in the party
	void join_party(Node* actor);
	bool is_visible_at(const Vector2i& pos) const;
	bool is_explored_at(const Vector2i& pos) const;
	double get_fog_build_ms() const { return fogBuildMs; }
	// game updates a second: GemRB's 15; tests raise it to play faster than real time
	void set_ticks_per_second(int tps) { ticksPerSecond = tps; }
	int get_ticks_per_second() const { return ticksPerSecond; }
	bool get_show_objects() const { return showObjects; }
	void set_paused(bool p) { paused = p; } // GemRB freezes gameAnimation tiles while paused
	bool is_paused() const { return paused; }
	void set_tint(const Color& c);
	// debug: overwrite the ARE header's area type / flags (the demo has no outdoor
	// day/night area, so this is how the night and dusk tints are checked)
	void set_area_type(int type, int flags);
	void set_show_walls(bool show);
	bool get_show_walls() const { return showWalls; }

	// GemRB Map actors and movement: add_actor places a creature on the search map;
	// the area then runs game ticks (15 a second, GemRB's default) that move it.
	bool add_actor(Node* actor, const Vector2i& pos, bool adjust = true);
	void remove_actor(Node* actor);
	int get_search_flags(const Vector2i& pos) const; // PathMapFlags at a navmap point
	int get_material(const Vector2i& pos) const;     // searchmap material 0-15
	Color get_lighting(const Vector2i& pos) const;   // GemRB Map::GetLighting
	int get_game_ticks() const { return nav ? int(ie::core->GetGame()->Ticks) : 0; }
	bool has_navigation() const { return bool(nav); }

	void _process(double delta) override;
	void _draw() override;

protected:
	static void _bind_methods();

private:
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

	// GemRB AreaAnimation: the cycles it shows, drawn as one y-sorted group
	struct AreaAnim {
		ie::AreAnimation def;
		uint32_t flags = 0; // AreaAnimation::flags (StaticSequence and friends change it)
		std::vector<std::shared_ptr<ie::Animation>> cycles;
		std::shared_ptr<const ie::Palette> palette;
		RID group;
		std::vector<std::unique_ptr<GameSprite>> sprites;
		StencilTexture stencil;
		int GetHeight() const { return (flags & ie::A_ANI_BACKGROUND) ? -9999 : def.height; }
		ie::Region DrawingRegion() const;
	};
	void InitAnimation(AreaAnim& a);
	void DrawAnimations();
	void DrawActors();
	void ClearAreObjects();
	void ApplyDoorTiles(const ie::Door& d);
	void DrawWallDebug();
	void DrawObjectDebug();
	void UpdateFog();
	bool AnimVisibleInFog(const struct AreaAnim& a) const;
	const ie::Color* GlobalTint() const;
	void UpdateTileTint();
	Color tileTint = Color(1, 1, 1);
	int tileGrey = 0;
	ie::Color GetLighting(const ie::Point& p) const;

	int ClockFor(uint32_t count, float fps);
	void WriteCell(int i);
	void UploadCells();

	int width = 0, height = 0;
	uint32_t atlasTiles = 0;
	std::vector<Cell> cells;
	std::vector<AnimClock> clocks;
	std::vector<int> overlayClock;            // per overlay z: clock id, -1 if none
	std::vector<std::vector<uint16_t>> overlayFrames;
	std::vector<ie::WedDoor> doors;
	std::vector<std::shared_ptr<ie::WallPolygon>> polygons;
	size_t wallCount = 0;
	Ref<Image> cellImage;
	Ref<ImageTexture> cellTex, atlasTex, paletteTex;
	Ref<ShaderMaterial> material;
	RID tileItem, debugItem, objectItem;
	bool paused = false, showWalls = false, dirty = false;
	std::unique_ptr<ie::Map> nav;
	ie::AreaWalls walls;
	std::unique_ptr<ie::AreData> are;
	String areName;
	std::vector<std::unique_ptr<AreaAnim>> anims;
	std::vector<ObjectID> areActors;
	std::shared_ptr<ie::TileOverlay> tileOverlay; // door tile states (GemRB overlays[0])
	std::vector<ie::Door*> areDoors; // owned by nav->TMap, in area order
	bool showObjects = false;
	std::unique_ptr<ie::AreaFog> fog;
	ie::FogMesh fogMesh;
	std::vector<uint8_t> fogShownExplored, fogShownVisible;
	RID fogItem;
	bool showFog = true;
	bool fogDirty = true;
	double fogBuildMs = 0;
	int ticksPerSecond = 15;
	unsigned gameTime = 0;
	Ref<IEResources> resources;
	std::vector<ObjectID> actorIds;
	uint64_t lastGameUpdate = 0;
	void DetachActors();
};

} // namespace godot
