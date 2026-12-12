// SPDX-License-Identifier: GPL-2.0-or-later
#include "IEArea.h"

#include "AreaProps.h"
#include "IEActor.h"
#include "Images.h"
#include "Log.h"

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>

#include <algorithm>
#include <unordered_map>

using namespace godot;

namespace {
constexpr int kAtlasCols = 64; // tiles per atlas row (4096 px)

// GemRB TileOverlay::Draw + DrawOverlay as a fragment shader. Pixel-exact via texelFetch.
const char* kShader = R"(
shader_type canvas_item;
render_mode unshaded;

uniform sampler2D atlas : filter_nearest;   // R8 palette indices, 64x64 per tile
uniform sampler2D pal : filter_nearest;     // RGBA8, row = tile, alpha 0 = color key
uniform sampler2D cells : filter_nearest;   // RGBAF: shown tile, secondary tile, overlay mask
uniform int ov_tile[8];                     // current frame of overlay z's single tile, -1 none
uniform bool layered = true;                // GFFlags::LAYERED_WATER_TILES (all but BG1)
uniform vec4 tint : source_color = vec4(1.0);
uniform vec2 area_px;

vec4 tile_px(int idx, ivec2 local) {
	ivec2 a = ivec2((idx % 64) * 64, (idx / 64) * 64) + local;
	int i = int(texelFetch(atlas, a, 0).r * 255.0 + 0.5);
	return texelFetch(pal, ivec2(i, idx), 0);
}

void fragment() {
	ivec2 p = ivec2(floor(UV * area_px));
	ivec2 cell = p / 64;
	ivec2 local = p - cell * 64;
	vec4 c = texelFetch(cells, cell, 0);
	vec4 base = tile_px(int(c.r), local);
	vec3 col = base.a > 0.0 ? base.rgb : vec3(0.0);
	int om = int(c.b + 0.5);
	if (om != 0) {
		for (int z = 1; z < 8; z++) {
			if (((om >> z) & 1) == 0 || ov_tile[z] < 0) continue;
			vec4 w = tile_px(ov_tile[z], local);
			if (w.a > 0.0) col = layered ? mix(col, w.rgb, 127.0 / 255.0) : w.rgb;
			vec4 top = layered ? (c.g >= 0.0 ? tile_px(int(c.g), local) : vec4(0.0)) : base;
			if (top.a > 0.0) col = mix(col, top.rgb, top.a);
		}
	}
	COLOR = vec4(col * tint.rgb, 1.0);
}
)";
} // namespace

// GemRB Animation::NextFrame (gameAnimation = true). Note the quirk kept on purpose:
// starttime resets to "now" on every advance, so the remainder is dropped and the
// real speed depends on how often frames are drawn, as in the original engine.
bool IEArea::AnimClock::Advance(uint64_t time, bool frozen)
{
	uint32_t before = frameIdx;
	uint64_t delta = uint64_t(1000.0f / fps); // tick_t delta = 1000 / fps
	if (delta == 0) delta = 1;
	if (frozen) {
		time = lastTime;
		pausedGap = true;
	} else {
		if (pausedGap) {
			pausedGap = false;
			starttime += time - lastTime;
		}
		lastTime = time;
	}
	if (starttime == 0) starttime = time;
	if (time - starttime >= delta) {
		frameIdx += uint32_t((time - starttime) / delta);
		starttime = time;
	}
	if (frameIdx >= count) frameIdx %= count;
	return frameIdx != before;
}

int IEArea::ClockFor(uint32_t count, float fps)
{
	for (size_t i = 0; i < clocks.size(); ++i) {
		if (clocks[i].count == count && clocks[i].fps == fps) return int(i);
	}
	AnimClock c;
	c.count = count;
	c.fps = fps;
	clocks.push_back(c);
	return int(clocks.size() - 1);
}

bool IEArea::load_area(const Ref<IEResources>& res, const String& wed_resref, bool layered_water)
{
	const ie::ResourceManager* rm = res.is_valid() ? res->manager() : nullptr;
	if (!rm) return false;
	ie::ResRef wedRef(std::string(wed_resref.utf8().get_data()));
	ie::WedFile wed;
	if (!wed.Open(rm->Get(wedRef, ie::RES_WED))) return false;
	const auto& overlays = wed.Overlays();
	if (overlays.empty()) return false;

	cells.clear();
	clocks.clear();
	overlayClock.assign(8, -1);
	overlayFrames.assign(8, {});
	width = overlays[0].width;
	height = overlays[0].height;

	// Atlas assembly: tiles from each tileset go in once, remapped to atlas indices.
	std::vector<uint8_t> atlasPx;
	std::vector<uint8_t> palPx;
	atlasTiles = 0;
	auto loadTileset = [&](const ie::ResRef& tis, std::unordered_map<uint32_t, uint16_t>& remap,
			       const std::vector<uint16_t>& wanted) -> bool {
		ie::TisFile t;
		if (!t.Open(rm->Get(tis, ie::RES_TIS))) return false;
		for (uint16_t idx : wanted) {
			if (remap.count(idx)) continue;
			ie::Image im = t.GetTile(idx);
			uint32_t a = atlasTiles++;
			remap[idx] = uint16_t(a);
			size_t row = a / kAtlasCols, col = a % kAtlasCols;
			size_t atlasW = size_t(kAtlasCols) * 64;
			size_t needRows = (row + 1) * 64;
			if (atlasPx.size() < needRows * atlasW) atlasPx.resize(needRows * atlasW, 0);
			for (int y = 0; y < 64; ++y) {
				std::memcpy(&atlasPx[(row * 64 + y) * atlasW + col * 64], &im.pixels[size_t(y) * 64], 64);
			}
			for (int i = 0; i < 256; ++i) {
				ie::Color c = im.palette->colors[i];
				bool keyed = im.hasColorKey && i == im.colorKey;
				palPx.push_back(c.r);
				palPx.push_back(c.g);
				palPx.push_back(c.b);
				palPx.push_back(keyed ? 0 : 255);
			}
		}
		return true;
	};

	// Base overlay 0: GemRB WEDImporter::AddOverlay. TODO(port): rain and BG1 extended-night variants.
	std::vector<ie::TileCell> raw = wed.ReadCells(0);
	std::vector<uint16_t> wanted;
	int usedOverlays = 0;
	for (const auto& c : raw) {
		wanted.insert(wanted.end(), c.primary.begin(), c.primary.end());
		if (c.secondary >= 0) wanted.push_back(uint16_t(c.secondary));
		usedOverlays |= c.overlayMask;
	}
	std::unordered_map<uint32_t, uint16_t> baseMap;
	if (!loadTileset(overlays[0].tileset, baseMap, wanted)) return false;
	cells.resize(raw.size());
	for (size_t i = 0; i < raw.size(); ++i) {
		Cell& c = cells[i];
		for (uint16_t t : raw[i].primary) c.frames.push_back(baseMap[t]);
		if (c.frames.empty()) c.frames.push_back(0);
		c.secondary = raw[i].secondary >= 0 ? baseMap[uint32_t(raw[i].secondary)] : -1;
		c.om = raw[i].overlayMask;
		if (c.frames.size() > 1) c.clock = ClockFor(uint32_t(c.frames.size()), raw[i].fps);
	}
	// Additional overlays (water, lava...): only the ones some cell uses; only tile 0 is drawn.
	for (size_t z = 1; z < overlays.size() && z < 8; ++z) {
		if (!(usedOverlays & (1 << z))) continue;
		auto ovCells = wed.ReadCells(z);
		if (ovCells.empty() || ovCells[0].primary.empty()) continue;
		std::unordered_map<uint32_t, uint16_t> m;
		if (!loadTileset(overlays[z].tileset, m, ovCells[0].primary)) continue;
		for (uint16_t t : ovCells[0].primary) overlayFrames[z].push_back(m[t]);
		if (overlayFrames[z].size() > 1) overlayClock[z] = ClockFor(uint32_t(overlayFrames[z].size()), ovCells[0].fps);
	}

	doors = wed.Doors();
	polygons = wed.Polygons();
	wallCount = wed.WallPolygonCount();

	// Upload textures.
	int atlasRows = int((atlasTiles + kAtlasCols - 1) / kAtlasCols);
	PackedByteArray a;
	a.resize(int64_t(atlasPx.size()));
	std::memcpy(a.ptrw(), atlasPx.data(), atlasPx.size());
	atlasTex = ImageTexture::create_from_image(Image::create_from_data(kAtlasCols * 64, atlasRows * 64, false, Image::FORMAT_R8, a));
	PackedByteArray p;
	p.resize(int64_t(palPx.size()));
	std::memcpy(p.ptrw(), palPx.data(), palPx.size());
	paletteTex = ImageTexture::create_from_image(Image::create_from_data(256, int(atlasTiles), false, Image::FORMAT_RGBA8, p));
	cellImage = Image::create_empty(width, height, false, Image::FORMAT_RGBAF);
	for (int i = 0; i < int(cells.size()); ++i) WriteCell(i);
	cellTex = ImageTexture::create_from_image(cellImage);

	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code(kShader);
	material.instantiate();
	material->set_shader(shader);
	material->set_shader_parameter("atlas", atlasTex);
	material->set_shader_parameter("pal", paletteTex);
	material->set_shader_parameter("cells", cellTex);
	material->set_shader_parameter("layered", layered_water);
	material->set_shader_parameter("area_px", Vector2(width * 64, height * 64));
	// Tiles draw on their own canvas item below this node's own drawing (debug walls).
	RenderingServer* rs = RenderingServer::get_singleton();
	if (!tileItem.is_valid()) {
		tileItem = rs->canvas_item_create();
		rs->canvas_item_set_parent(tileItem, get_canvas_item());
		rs->canvas_item_set_draw_behind_parent(tileItem, true);
	}
	rs->canvas_item_clear(tileItem);
	rs->canvas_item_set_material(tileItem, material->get_rid());
	rs->canvas_item_add_rect(tileItem, Rect2(0, 0, width * 64, height * 64), Color(1, 1, 1));
	dirty = true;
	UploadCells();

	// GemRB AREImporter: the search/height/light maps; actors draw y-sorted above the tiles
	DetachActors();
	nav.reset();
	if (auto props = ie::MakeTileProps(*res->game_data(), wedRef, ie::Size(width * 64, height * 64), true)) {
		nav = std::make_unique<ie::AreaNav>(std::move(*props));
		lastGameUpdate = Time::get_singleton()->get_ticks_msec();
	}
	set_y_sort_enabled(true);

	queue_redraw();
	set_process(true);
	return true;
}

void IEArea::DetachActors()
{
	for (ObjectID id : actorIds) {
		if (auto* a = Object::cast_to<IEActor>(ObjectDB::get_instance(id))) {
			if (nav) nav->RemoveActor(&a->Mover());
		}
	}
	actorIds.clear();
}

bool IEArea::add_actor(Node* node, const Vector2i& pos)
{
	auto* actor = Object::cast_to<IEActor>(node);
	if (!actor || !nav) return false;
	ie::Point p(pos.x, pos.y);
	// GemRB Map::AddActor / MoveTo: settle on the nearest free spot
	if (!(nav->GetBlockedInRadius(p, unsigned(actor->get_circle_size())) & ie::PathMapFlags::PASSABLE)) {
		nav->AdjustPositionNavmap(p);
	}
	nav->AddActor(&actor->Mover(), p);
	actorIds.push_back(ObjectID(actor->get_instance_id()));
	if (actor->get_parent() != this) {
		if (actor->get_parent()) actor->get_parent()->remove_child(actor);
		add_child(actor);
	}
	actor->SyncPosition();
	return true;
}

void IEArea::remove_actor(Node* node)
{
	auto* actor = Object::cast_to<IEActor>(node);
	if (!actor || !nav) return;
	nav->RemoveActor(&actor->Mover());
	actorIds.erase(std::remove(actorIds.begin(), actorIds.end(), ObjectID(actor->get_instance_id())), actorIds.end());
}

int IEArea::get_search_flags(const Vector2i& pos) const
{
	return nav ? int(nav->GetBlocked(ie::Point(pos.x, pos.y))) : 0;
}

int IEArea::get_material(const Vector2i& pos) const
{
	return nav ? int(nav->tileProps.QueryMaterial(ie::SearchmapPoint(ie::Point(pos.x, pos.y)))) : 0;
}

void IEArea::WriteCell(int i)
{
	const Cell& c = cells[i];
	const AnimClock* clk = c.clock >= 0 ? &clocks[c.clock] : nullptr;
	int primary = c.frames[clk ? clk->frameIdx % c.frames.size() : 0];
	// GemRB Tile::GetAnimation(): tileIndex picks the secondary animation if there is one.
	int shown = (c.tileIndex && c.secondary >= 0) ? c.secondary : primary;
	// Overlays are skipped for cells showing their alternate (door) state.
	float om = c.tileIndex ? 0.0f : float(c.om);
	cellImage->set_pixel(i % width, i / width, Color(float(shown), float(c.secondary), om, 0.0f));
}

void IEArea::UploadCells()
{
	PackedInt32Array ov;
	ov.resize(8);
	for (int z = 0; z < 8; ++z) {
		if (overlayFrames[z].empty()) {
			ov.set(z, -1);
		} else {
			int clk = overlayClock[z];
			ov.set(z, overlayFrames[z][clk >= 0 ? clocks[clk].frameIdx % overlayFrames[z].size() : 0]);
		}
	}
	material->set_shader_parameter("ov_tile", ov);
	if (dirty) {
		cellTex->update(cellImage);
		dirty = false;
	}
}

void IEArea::_process(double)
{
	if (cells.empty()) return;
	uint64_t now = Time::get_singleton()->get_ticks_msec();

	// GemRB Interface::Main: a game update every 1000 / ticksPerSec ms ("Maximum Frame Rate"
	// 30 halved: 15 a second); lastGameUpdate is set to now, so a late frame does not catch up
	if (nav) {
		static const uint64_t oneTick = 1000 / 15;
		if (now - lastGameUpdate >= oneTick) {
			if (!paused) nav->Tick();
			lastGameUpdate = now;
			for (ObjectID id : actorIds) {
				if (auto* a = Object::cast_to<IEActor>(ObjectDB::get_instance(id))) a->SyncPosition();
			}
		}
	}

	std::vector<bool> changed(clocks.size(), false);
	bool any = false;
	for (size_t i = 0; i < clocks.size(); ++i) {
		changed[i] = clocks[i].Advance(now, paused);
		any = any || changed[i];
	}
	if (!any) return;
	for (int i = 0; i < int(cells.size()); ++i) {
		if (cells[i].clock >= 0 && changed[cells[i].clock]) {
			WriteCell(i);
			dirty = true;
		}
	}
	UploadCells();
}

void IEArea::_draw()
{
	if (cells.empty() || !showWalls) return;
	// Debug view of WED wall polygons (GemRB debug flag DEBUG_SHOW_WALLS draws these).
	for (size_t i = 0; i < polygons.size(); ++i) {
		const auto& wp = polygons[i];
		if (!wp) continue;
		PackedVector2Array pts;
		for (const auto& v : wp->points) pts.push_back(Vector2(v.x, v.y));
		pts.push_back(pts[0]);
		// door polygons come after the wall polygons in the table
		Color col = i >= wallCount ? Color(1, 0.4, 0.1) : (wp->flags & ie::WF_DITHER ? Color(0.6, 0.6, 1.0) : Color(0.2, 0.9, 1.0));
		draw_polyline(pts, col, 2.0);
		if (wp->hasBaseline) draw_line(Vector2(wp->base0.x, wp->base0.y), Vector2(wp->base1.x, wp->base1.y), Color(1, 1, 0), 2.0);
	}
}

PackedStringArray IEArea::get_door_names() const
{
	PackedStringArray out;
	for (const auto& d : doors) out.push_back(String(d.name.Str().c_str()));
	return out;
}

bool IEArea::set_door_open(const String& name, bool open)
{
	ie::ResRef ref(std::string(name.utf8().get_data()));
	for (const auto& d : doors) {
		if (d.name != ref) continue;
		// GemRB Door::ToggleTiles: open shows !closedIndex, closed shows closedIndex.
		uint8_t state = open ? uint8_t(!d.closed) : uint8_t(d.closed);
		for (uint16_t cell : d.cells) {
			if (cell >= cells.size()) continue;
			cells[cell].tileIndex = state;
			WriteCell(cell);
		}
		dirty = true;
		UploadCells();
		return true;
	}
	return false;
}

void IEArea::set_tint(const Color& c)
{
	if (material.is_valid()) material->set_shader_parameter("tint", c);
}

void IEArea::set_show_walls(bool show)
{
	showWalls = show;
	queue_redraw();
}

void IEArea::_bind_methods()
{
	ClassDB::bind_method(D_METHOD("load_area", "resources", "wed_resref", "layered_water"), &IEArea::load_area, DEFVAL(true));
	ClassDB::bind_method(D_METHOD("get_area_size"), &IEArea::get_area_size);
	ClassDB::bind_method(D_METHOD("get_tile_count"), &IEArea::get_tile_count);
	ClassDB::bind_method(D_METHOD("get_door_names"), &IEArea::get_door_names);
	ClassDB::bind_method(D_METHOD("set_door_open", "name", "open"), &IEArea::set_door_open);
	ClassDB::bind_method(D_METHOD("set_paused", "paused"), &IEArea::set_paused);
	ClassDB::bind_method(D_METHOD("is_paused"), &IEArea::is_paused);
	ClassDB::bind_method(D_METHOD("set_tint", "color"), &IEArea::set_tint);
	ClassDB::bind_method(D_METHOD("set_show_walls", "show"), &IEArea::set_show_walls);
	ClassDB::bind_method(D_METHOD("get_show_walls"), &IEArea::get_show_walls);
	ClassDB::bind_method(D_METHOD("add_actor", "actor", "pos"), &IEArea::add_actor);
	ClassDB::bind_method(D_METHOD("remove_actor", "actor"), &IEArea::remove_actor);
	ClassDB::bind_method(D_METHOD("get_search_flags", "pos"), &IEArea::get_search_flags);
	ClassDB::bind_method(D_METHOD("get_material", "pos"), &IEArea::get_material);
	ClassDB::bind_method(D_METHOD("get_game_ticks"), &IEArea::get_game_ticks);
	ClassDB::bind_method(D_METHOD("has_navigation"), &IEArea::has_navigation);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "paused"), "set_paused", "is_paused");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_walls"), "set_show_walls", "get_show_walls");
}

IEArea::~IEArea()
{
	DetachActors();
	if (tileItem.is_valid()) RenderingServer::get_singleton()->free_rid(tileItem);
}
