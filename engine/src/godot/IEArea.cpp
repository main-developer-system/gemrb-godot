// SPDX-License-Identifier: GPL-2.0-or-later
#include "Interface.h"
#include "IEArea.h"

#include "defsounds.h"
#include "ie_cursors.h"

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
uniform vec4 tint : source_color = vec4(1.0);  // debug tint (set_tint)
uniform vec4 global_tint : source_color = vec4(1.0); // Game::GetGlobalTint, COLOR_MOD
uniform int grey_mode = 0;                  // BlitRGBA u_greyMode: 1 grey (time stop), 2 sepia (dream)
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
	col *= global_tint.rgb * tint.rgb;
	if (grey_mode != 0) {
		float grey = (col.r + col.g + col.b) * 0.333333;
		col = grey_mode == 1 ? vec3(grey) : vec3(grey + 21.0 / 256.0, grey, max(0.0, grey - 32.0 / 256.0));
	}
	COLOR = vec4(col, 1.0);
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
	walls = ie::AreaWalls(polygons, wed.WallGroups(), ie::Size(width * 64, height * 64));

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
	ClearAreObjects();
	DetachActors();
	areDoors.clear();
	nav.reset();
	if (auto props = ie::MakeTileProps(*res->game_data(), wedRef, ie::Size(width * 64, height * 64), true)) {
		nav = std::make_unique<ie::Map>(std::move(*props));
		lastGameUpdate = Time::get_singleton()->get_ticks_msec();
	}
	set_y_sort_enabled(true);
	DrawWallDebug();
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

bool IEArea::add_actor(Node* node, const Vector2i& pos, bool adjust)
{
	auto* actor = Object::cast_to<IEActor>(node);
	if (!actor || !nav) return false;
	ie::Point p(pos.x, pos.y);
	// GemRB Map::AddActor / MoveTo: settle on the nearest free spot (the ARE loader
	// places its creatures exactly where the file says)
	if (adjust && !(nav->GetBlockedInRadius(p, unsigned(actor->get_circle_size())) & ie::PathMapFlags::PASSABLE)) {
		nav->AdjustPositionNavmap(p);
	}
	nav->AddActor(&actor->Mover(), p);
	actorIds.push_back(ObjectID(actor->get_instance_id()));
	if (actor->get_parent() != this) {
		if (actor->get_parent()) actor->get_parent()->remove_child(actor);
		add_child(actor);
	}
	actor->SyncPosition();
	actor->SetAreaDriven(true);
	return true;
}

void IEArea::remove_actor(Node* node)
{
	auto* actor = Object::cast_to<IEActor>(node);
	if (!actor || !nav) return;
	nav->RemoveActor(&actor->Mover());
	actor->SetAreaDriven(false);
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

Color IEArea::get_lighting(const Vector2i& pos) const
{
	ie::Color c = GetLighting(ie::Point(pos.x, pos.y));
	return Color(c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f);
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
		const uint64_t oneTick = 1000 / uint64_t(std::max(1, ticksPerSecond));
		if (now - lastGameUpdate >= oneTick) {
			if (!paused) {
				ie::core->GetGame()->UpdateScripts();
				++gameTime; // GemRB Game::AdvanceTime(1) once per game update
				ie::core->GetGame()->GameTime = gameTime;
				UpdateFog(); // GlobalTimer::Update: map->UpdateFog() every game update
			}
			lastGameUpdate = now;
			for (ObjectID id : actorIds) {
				if (auto* a = Object::cast_to<IEActor>(ObjectDB::get_instance(id))) a->SyncPosition();
			}
		}
	}

	UpdateTileTint();
	DrawAnimations();
	DrawActors();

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

void IEArea::_draw() {}

// Debug view of WED wall polygons (GemRB debug flag DEBUG_SHOW_WALLS draws these), on
// their own canvas item above everything else in the area.
void IEArea::DrawWallDebug()
{
	RenderingServer* rs = RenderingServer::get_singleton();
	if (!debugItem.is_valid()) {
		debugItem = rs->canvas_item_create();
		rs->canvas_item_set_parent(debugItem, get_canvas_item());
		rs->canvas_item_set_z_index(debugItem, 1);
	}
	rs->canvas_item_clear(debugItem);
	if (cells.empty() || !showWalls) return;
	for (size_t i = 0; i < polygons.size(); ++i) {
		const auto& wp = polygons[i];
		if (!wp) continue;
		PackedVector2Array pts;
		for (const auto& v : wp->vertices) pts.push_back(Vector2(v.x, v.y));
		pts.push_back(pts[0]);
		// door polygons come after the wall polygons in the table
		Color col = i >= wallCount ? Color(1, 0.4, 0.1) : (wp->wallFlag & WF_DITHER ? Color(0.6, 0.6, 1.0) : Color(0.2, 0.9, 1.0));
		if (wp->wallFlag & WF_DISABLED) col = Color(0.5, 0.5, 0.5);
		rs->canvas_item_add_polyline(debugItem, pts, PackedColorArray({ col }), 2.0);
		if (wp->wallFlag & WF_BASELINE) {
			rs->canvas_item_add_line(debugItem, Vector2(wp->base0.x, wp->base0.y), Vector2(wp->base1.x, wp->base1.y), Color(1, 1, 0), 2.0);
		}
	}
}

PackedStringArray IEArea::get_door_names() const
{
	PackedStringArray out;
	for (const auto& d : doors) out.push_back(String(d.name.Str().c_str()));
	return out;
}

void IEArea::ApplyDoorTiles(const ie::Door& d)
{
	// Door::ToggleTiles set the door's cells in the overlay; show them
	for (uint16_t cell : d.tiles) {
		if (cell >= cells.size()) continue;
		cells[cell].tileIndex = d.overlay->tiles[cell].tileIndex;
		WriteCell(cell);
	}
	dirty = true;
	UploadCells();
}

bool IEArea::set_door_open(const String& name, bool open)
{
	ie::ResRef ref(std::string(name.utf8().get_data()));
	for (auto& d : areDoors) {
		if (d->ID != ref) continue;
		d->SetDoorOpen(open, true, 0);
		const bool ok = bool(d->IsOpen()) == open; // a closing door creatures block stays open
		ApplyDoorTiles(*d);
		for (ObjectID id : actorIds) { // pushed creatures
			if (auto* a = Object::cast_to<IEActor>(ObjectDB::get_instance(id))) a->SyncPosition();
		}
		DrawObjectDebug();
		return ok;
	}
	// a WED without its ARE: just the tiles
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

bool IEArea::is_door_open(const String& name) const
{
	ie::ResRef ref(std::string(name.utf8().get_data()));
	for (const auto& d : areDoors) {
		if (d->ID == ref) return d->IsOpen() != 0;
	}
	return false;
}

String IEArea::get_door_at(const Vector2i& pos) const
{
	for (const auto& d : areDoors) {
		if (d->Visible() && d->HitTest(ie::Point(pos.x, pos.y))) return String(d->ID.Str().c_str());
	}
	return String();
}

Array IEArea::get_doors() const
{
	Array out;
	for (const auto& d : areDoors) {
		Dictionary e;
		e["name"] = String(d->ID.Str().c_str());
		e["script_name"] = String(d->GetScriptName().c_str());
		e["open"] = d->IsOpen() != 0;
		e["pos"] = Vector2i(d->Pos.x, d->Pos.y);
		e["secret"] = (d->Flags & DOOR_SECRET) != 0;
		e["locked"] = (d->Flags & DOOR_LOCKED) != 0;
		out.push_back(e);
	}
	return out;
}

// Map::GetNextAreaAnimation: an animation shows once any corner of its drawing box
// (and the edge midpoints, for big ones) is explored, or visible for NotInFog ones
bool IEArea::AnimVisibleInFog(const AreaAnim& a) const
{
	if (!fog || !showFog) return true;
	ie::Region bbox = a.DrawingRegion();
	std::vector<ie::Point> verts { bbox.origin, bbox.Maximum(), ie::Point(bbox.x + bbox.w, bbox.y), ie::Point(bbox.x, bbox.y + bbox.h) };
	if (bbox.w > 150 || bbox.h > 150) {
		verts.emplace_back(bbox.x, bbox.y + bbox.h / 2);
		verts.emplace_back(bbox.x + bbox.w, bbox.y + bbox.h / 2);
		verts.emplace_back(bbox.x + bbox.w / 2, bbox.y);
		verts.emplace_back(bbox.x + bbox.w / 2, bbox.y + bbox.h);
	}
	for (const auto& point : verts) {
		if ((a.flags & ie::A_ANI_NOT_IN_FOG) ? fog->IsVisible(point) : fog->IsExplored(point)) return true;
	}
	return false;
}

// Map::UpdateFog for the creatures that explore, then FogRenderer's geometry, rebuilt
// only when a bitmap changed
void IEArea::UpdateFog()
{
	if (!fog || !nav) return;
	std::vector<ie::FogViewer> viewers;
	for (ObjectID id : actorIds) {
		auto* actor = Object::cast_to<IEActor>(ObjectDB::get_instance(id));
		if (!actor || !actor->HasAnims()) continue; // !actor->GetAnims()
		const ie::Movable& m = actor->Mover();
		if (!m.Modified[IE_EXPLORE]) continue;
		const ie::ieDword state = m.Modified[IE_STATE_ID];
		if (state & STATE_CANTSEE) continue;
		ie::FogViewer v;
		v.SMPos = m.SMPos;
		v.visualRange = int(m.Modified[IE_VISUALRANGE]);
		v.circleSize = actor->get_circle_size();
		v.blind = (state & STATE_BLIND) != 0;
		viewers.push_back(v);
	}
	fog->UpdateFog(nav->tileProps, viewers);

	RenderingServer* rs = RenderingServer::get_singleton();
	if (!fogItem.is_valid()) {
		fogItem = rs->canvas_item_create();
		rs->canvas_item_set_parent(fogItem, get_canvas_item());
		rs->canvas_item_set_z_index(fogItem, 1); // over every creature and animation
	}
	const bool same = !fogDirty
		&& std::equal(fog->ExploredBitmap.begin(), fog->ExploredBitmap.end(), fogShownExplored.begin(), fogShownExplored.end())
		&& std::equal(fog->VisibleBitmap.begin(), fog->VisibleBitmap.end(), fogShownVisible.begin(), fogShownVisible.end());
	if (same) return;
	fogDirty = false;
	fogShownExplored.assign(fog->ExploredBitmap.begin(), fog->ExploredBitmap.end());
	fogShownVisible.assign(fog->VisibleBitmap.begin(), fog->VisibleBitmap.end());

	rs->canvas_item_clear(fogItem);
	if (!showFog) return;
	const uint64_t t0 = Time::get_singleton()->get_ticks_usec();
	ie::BuildFogMesh(&fog->ExploredBitmap, &fog->VisibleBitmap, fog->FogMapSize(),
			 ie::Size(int(width) * 64, int(height) * 64), fog->explore.LargeFog, fogMesh);
	const size_t n = fogMesh.alpha.size();
	PackedVector2Array pts;
	PackedColorArray cols;
	pts.resize(int64_t(n));
	cols.resize(int64_t(n));
	Vector2* pw = pts.ptrw();
	Color* cw = cols.ptrw();
	for (size_t i = 0; i < n; ++i) {
		pw[i] = Vector2(fogMesh.xy[i * 2], fogMesh.xy[i * 2 + 1]);
		cw[i] = Color(0, 0, 0, fogMesh.alpha[i] / 255.0f);
	}
	if (n) rs->canvas_item_add_triangle_array(fogItem, PackedInt32Array(), pts, cols);
	fogBuildMs = double(Time::get_singleton()->get_ticks_usec() - t0) / 1000.0;
}

void IEArea::set_show_fog(bool show)
{
	showFog = show;
	fogDirty = true;
	UpdateFog();
}

void IEArea::explore_all(bool explored)
{
	if (!fog) return;
	fog->FillExplored(explored);
	fogDirty = true;
	UpdateFog();
}

void IEArea::join_party(Node* node)
{
	auto* actor = Object::cast_to<IEActor>(node);
	if (!actor) return;
	actor->Mover().Modified[IE_EXPLORE] = 1;
	// Game::JoinParty: the next party slot
	ie::Game* game = ie::core->GetGame();
	if (game->InParty(&actor->Mover()) < 0) game->PCs.push_back(&actor->Mover());
	actor->Mover().InParty = ie::ieByte(game->InParty(&actor->Mover()) + 1);
	actor->Mover().Modified[IE_EA] = EA_PC; // Game::JoinParty: SetBase(IE_EA, EA_PC)
	UpdateFog();
}

bool IEArea::is_visible_at(const Vector2i& pos) const
{
	return !fog || fog->IsVisible(ie::Point(pos.x, pos.y));
}

bool IEArea::is_explored_at(const Vector2i& pos) const
{
	return !fog || fog->IsExplored(ie::Point(pos.x, pos.y));
}

void IEArea::set_show_objects(bool show)
{
	showObjects = show;
	DrawObjectDebug();
}

// Outlines of the area's doors (open or closed polygon by state), containers and
// regions, in the spirit of GemRB's DEBUG_SHOW_DOORS / CONTAINERS / INFOPOINTS.
void IEArea::DrawObjectDebug()
{
	RenderingServer* rs = RenderingServer::get_singleton();
	if (!objectItem.is_valid()) {
		objectItem = rs->canvas_item_create();
		rs->canvas_item_set_parent(objectItem, get_canvas_item());
		rs->canvas_item_set_z_index(objectItem, 1);
	}
	rs->canvas_item_clear(objectItem);
	if (!showObjects || !are) return;
	auto outline = [&](const std::shared_ptr<ie::Gem_Polygon>& poly, const ie::Region& box, const Color& col) {
		PackedVector2Array pts;
		if (poly) {
			for (const auto& v : poly->vertices) pts.push_back(Vector2(v.x, v.y));
		} else {
			pts.push_back(Vector2(box.x, box.y));
			pts.push_back(Vector2(box.x + box.w, box.y));
			pts.push_back(Vector2(box.x + box.w, box.y + box.h));
			pts.push_back(Vector2(box.x, box.y + box.h));
		}
		if (pts.is_empty()) return;
		pts.push_back(pts[0]);
		rs->canvas_item_add_polyline(objectItem, pts, PackedColorArray({ col }), 2.0);
	};
	for (const auto& r : are->regions) {
		// trap (0), info (1), travel (2) regions
		Color col = r.type == 2 ? Color(0.2, 0.6, 1.0) : (r.type == 0 ? Color(1, 0.2, 0.2) : Color(1, 1, 0.3));
		outline(r.poly, r.bbox, col);
	}
	for (const auto& ct : are->containers) outline(ct.poly, ct.bbox, Color(0.3, 1.0, 0.3));
	for (const auto& d : areDoors) {
		if (!d->Visible() && !(d->Flags & DOOR_SECRET)) continue;
		Color col = (d->Flags & DOOR_SECRET) ? Color(1, 0, 1) : Color(1, 0.6, 0.1);
		outline(d->IsOpen() ? d->OpenTriggerArea() : d->ClosedTriggerArea(), d->IsOpen() ? d->OpenBBox : d->ClosedBBox, col);
	}
}

// GemRB TileOverlay::Draw blits every tile with the global tint (COLOR_MOD), and
// Map::DrawMap asks for SEPIA in dream areas (GREY under time stop, stage 10)
void IEArea::UpdateTileTint()
{
	if (!material.is_valid()) return;
	const ie::Color* gt = GlobalTint();
	const Color want = gt ? Color(gt->r / 255.0f, gt->g / 255.0f, gt->b / 255.0f) : Color(1, 1, 1);
	const int grey = (are && (are->areaFlags & ie::AREA_FLAG_DREAM)) ? 2 : 0;
	if (want == tileTint && grey == tileGrey) return;
	tileTint = want;
	tileGrey = grey;
	material->set_shader_parameter("global_tint", want);
	material->set_shader_parameter("grey_mode", grey);
}

void IEArea::set_area_type(int type, int flags)
{
	if (!are) return;
	are->areaType = uint16_t(type);
	are->areaFlags = uint32_t(flags);
}

void IEArea::set_tint(const Color& c)
{
	if (material.is_valid()) material->set_shader_parameter("tint", c);
}

void IEArea::set_show_walls(bool show)
{
	showWalls = show;
	DrawWallDebug();
}

void IEArea::_bind_methods()
{
	ClassDB::bind_method(D_METHOD("load_area", "resources", "wed_resref", "layered_water"), &IEArea::load_area, DEFVAL(true));
	ClassDB::bind_method(D_METHOD("get_area_size"), &IEArea::get_area_size);
	ClassDB::bind_method(D_METHOD("get_tile_count"), &IEArea::get_tile_count);
	ClassDB::bind_method(D_METHOD("get_door_names"), &IEArea::get_door_names);
	ClassDB::bind_method(D_METHOD("set_door_open", "name", "open"), &IEArea::set_door_open);
	ClassDB::bind_method(D_METHOD("is_door_open", "name"), &IEArea::is_door_open);
	ClassDB::bind_method(D_METHOD("get_door_at", "pos"), &IEArea::get_door_at);
	ClassDB::bind_method(D_METHOD("get_doors"), &IEArea::get_doors);
	ClassDB::bind_method(D_METHOD("set_show_fog", "show"), &IEArea::set_show_fog);
	ClassDB::bind_method(D_METHOD("get_show_fog"), &IEArea::get_show_fog);
	ClassDB::bind_method(D_METHOD("explore_all", "explored"), &IEArea::explore_all);
	ClassDB::bind_method(D_METHOD("join_party", "actor"), &IEArea::join_party);
	ClassDB::bind_method(D_METHOD("is_visible_at", "pos"), &IEArea::is_visible_at);
	ClassDB::bind_method(D_METHOD("is_explored_at", "pos"), &IEArea::is_explored_at);
	ClassDB::bind_method(D_METHOD("get_fog_build_ms"), &IEArea::get_fog_build_ms);
	ClassDB::bind_method(D_METHOD("set_show_objects", "show"), &IEArea::set_show_objects);
	ClassDB::bind_method(D_METHOD("get_show_objects"), &IEArea::get_show_objects);
	ClassDB::bind_method(D_METHOD("set_paused", "paused"), &IEArea::set_paused);
	ClassDB::bind_method(D_METHOD("is_paused"), &IEArea::is_paused);
	ClassDB::bind_method(D_METHOD("set_tint", "color"), &IEArea::set_tint);
	ClassDB::bind_method(D_METHOD("set_area_type", "type", "flags"), &IEArea::set_area_type);
	ClassDB::bind_method(D_METHOD("set_show_walls", "show"), &IEArea::set_show_walls);
	ClassDB::bind_method(D_METHOD("get_show_walls"), &IEArea::get_show_walls);
	ClassDB::bind_method(D_METHOD("add_actor", "actor", "pos", "adjust"), &IEArea::add_actor, DEFVAL(true));
	ClassDB::bind_method(D_METHOD("load_are", "resources", "are_resref"), &IEArea::load_are);
	ClassDB::bind_method(D_METHOD("get_are_name"), &IEArea::get_are_name);
	ClassDB::bind_method(D_METHOD("get_area_actors"), &IEArea::get_area_actors);
	ClassDB::bind_method(D_METHOD("get_are_info"), &IEArea::get_are_info);
	ClassDB::bind_method(D_METHOD("set_game_time", "ticks"), &IEArea::set_game_time);
	ClassDB::bind_method(D_METHOD("get_game_time"), &IEArea::get_game_time);
	ClassDB::bind_method(D_METHOD("set_hour", "hour"), &IEArea::set_hour);
	ClassDB::bind_method(D_METHOD("get_hour"), &IEArea::get_hour);
	ClassDB::bind_method(D_METHOD("remove_actor", "actor"), &IEArea::remove_actor);
	ClassDB::bind_method(D_METHOD("get_search_flags", "pos"), &IEArea::get_search_flags);
	ClassDB::bind_method(D_METHOD("get_material", "pos"), &IEArea::get_material);
	ClassDB::bind_method(D_METHOD("get_lighting", "pos"), &IEArea::get_lighting);
	ClassDB::bind_method(D_METHOD("get_game_ticks"), &IEArea::get_game_ticks);
	ClassDB::bind_method(D_METHOD("has_navigation"), &IEArea::has_navigation);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "paused"), "set_paused", "is_paused");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_walls"), "set_show_walls", "get_show_walls");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_objects"), "set_show_objects", "get_show_objects");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_fog"), "set_show_fog", "get_show_fog");
	ClassDB::bind_method(D_METHOD("set_ticks_per_second", "tps"), &IEArea::set_ticks_per_second);
	ClassDB::bind_method(D_METHOD("get_ticks_per_second"), &IEArea::get_ticks_per_second);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "ticks_per_second"), "set_ticks_per_second", "get_ticks_per_second");
}

IEArea::~IEArea()
{
	ClearAreObjects();
	DetachActors();
	if (tileItem.is_valid()) RenderingServer::get_singleton()->free_rid(tileItem);
	if (debugItem.is_valid()) RenderingServer::get_singleton()->free_rid(debugItem);
	if (objectItem.is_valid()) RenderingServer::get_singleton()->free_rid(objectItem);
	if (fogItem.is_valid()) RenderingServer::get_singleton()->free_rid(fogItem);
}

// ---- ARE objects ----

void IEArea::ClearAreObjects()
{
	RenderingServer* rs = RenderingServer::get_singleton();
	for (auto& a : anims) {
		a->sprites.clear();
		if (a->group.is_valid() && rs) rs->free_rid(a->group);
	}
	anims.clear();
	for (ObjectID id : areActors) {
		if (auto* a = Object::cast_to<IEActor>(ObjectDB::get_instance(id))) {
			remove_actor(a);
			a->queue_free();
		}
	}
	areActors.clear();
	areDoors.clear();
	if (nav) nav->GetTileMap()->ClearDoors();
	if (nav) nav->GetTileMap()->ClearInfoPoints();
	if (nav) nav->fog = nullptr;
	fog.reset();
	fogMesh.Clear();
	fogShownExplored.clear();
	fogShownVisible.clear();
	if (fogItem.is_valid()) RenderingServer::get_singleton()->canvas_item_clear(fogItem);
	are.reset();
	areName = String();
}

bool IEArea::load_are(const Ref<IEResources>& res, const String& are_resref)
{
	const ie::ResourceManager* rm = res.is_valid() ? res->manager() : nullptr;
	if (!rm || !res->game_data()) return false;
	ie::GameData& gd = *res->game_data();
	const ie::ResRef areRef(std::string(are_resref.utf8().get_data()));
	auto data = std::make_unique<ie::AreData>();
	if (!ie::AreFile().Open(rm->Get(areRef, ie::RES_ARE), gd, *data)) return false;
	// GemRB: the tile map (BG1 has no layered water; the ini feature decides)
	const bool layered = gd.HasFeature("LayeredWaterTiles");
	if (!load_area(res, String(data->wed.Str().c_str()), layered)) return false;
	resources = res;
	are = std::move(data);
	areName = are_resref.to_lower();
	if (nav) {
		nav->SetAreaRef(areRef); // the area resref is the Map's script name in GemRB
		// AREImporter: the area script runs in the Map's last script slot
		if (!are->script.IsEmpty()) nav->SetScript(are->script, MAX_SCRIPTS - 1);
	}

	// GetActor: creatures stand exactly where the area puts them
	for (auto& ac : are->actors) {
		if (!ac.cre) continue;
		IEActor* actor = memnew(IEActor);
		// a creature whose animation is missing still exists (GemRB keeps it; it is
		// just not drawn), so only a failed CRE drops it
		actor->LoadCreData(res, std::move(ac.cre));
		if (!actor->HasCreature()) {
			memdelete(actor);
			continue;
		}
		// AF_NAME_OVERRIDE copies the area's name into the script name
		if (ac.flags & AF_NAME_OVERRIDE) actor->Mover().SetScriptName(ie::ieVariable(ac.name));
		// AREImporter::GetActor: the area's dialog and non-empty scripts replace the CRE's
		actor->Mover().SetDialog(ac.dialog);
		for (int j = 0; j < MAX_SCRIPTS; ++j) {
			if (!ac.scripts[j].IsEmpty()) actor->Mover().SetScript(ac.scripts[j], j);
		}
		actor->Mover().appearance = ac.schedule;
		actor->Mover().Destination = ac.destination;
		actor->set_orientation(int(ie::ClampToOrientation(int(ac.orientation))));
		if (!add_actor(actor, Vector2i(ac.pos.x, ac.pos.y), false)) {
			memdelete(actor);
			continue;
		}
		areActors.push_back(ObjectID(actor->get_instance_id()));
	}

	// GetAreaAnimation + Map::AddAnimation (kept in height order)
	for (const auto& def : are->animations) {
		auto a = std::make_unique<AreaAnim>();
		a->def = def;
		a->flags = def.flags;
		if (gd.HasFeature("ImplicitAreaAnimBackground")) {
			a->def.height += -9999; // ANI_PRI_BACKGROUND
			a->flags |= ie::A_ANI_NO_WALL;
		}
		InitAnimation(*a);
		if (a->cycles.empty()) continue;
		auto it = anims.begin();
		while (it != anims.end() && (*it)->GetHeight() < a->GetHeight()) ++it;
		anims.insert(it, std::move(a));
	}

	// AREImporter::GetDoor: each ARE door animates the WED door of the same name
	tileOverlay = std::make_shared<ie::TileOverlay>(cells.size());
	for (size_t i = 0; i < cells.size(); ++i) tileOverlay->tiles[i].tileIndex = cells[i].tileIndex;
	const auto& defaultSounds = gd.defaultSounds;
	auto defaultSound = [&](size_t idx) { return idx < defaultSounds.size() ? defaultSounds[idx] : ie::ResRef(); };
	for (const auto& d : are->doors) {
		const ie::WedDoor* wd = nullptr;
		for (const auto& w : doors) {
			if (w.name == d.shortName) wd = &w;
		}
		// Getting Door Information from the WED File
		bool baseClosed = wd ? wd->closed : false;
		if (ie::core->HasFeature(ie::GFFlags::REVERSE_DOOR)) {
			baseClosed = !baseClosed;
		}
		uint32_t doorFlags = d.flags;
		uint16_t trapDetect = d.trapDetect, trapDetected = d.trapDetected;
		// iwd2 workaround: two ar6051 doors, acting as switches have detectable traps in the original, yet are missing the bit
		const ie::ieVariable longName(d.longName);
		if (longName == ie::ieVariable("AR6051_Lava_Switch") || longName == ie::ieVariable("AR6051_Acid_Switch")) {
			doorFlags |= DOOR_DETECTABLE;
			trapDetect = 30;
			trapDetected = 0;
		}
		ie::WallPolygonGroup openWalls, closedWalls;
		if (wd) {
			for (int i : wd->openPolys) openWalls.push_back(polygons[size_t(i)]);
			for (int i : wd->closedPolys) closedWalls.push_back(polygons[size_t(i)]);
		}
		ie::DoorTrigger dt(d.open, std::move(openWalls), d.closed, std::move(closedWalls));
		std::vector<ie::ieWord> indices;
		if (wd) indices.assign(wd->cells.begin(), wd->cells.end());
		ie::Door* door = nav->GetTileMap()->AddDoor(tileOverlay, d.shortName, longName, doorFlags, baseClosed, std::move(indices), std::move(dt));
		door->OpenBBox = d.openBBox;
		door->ClosedBBox = d.closedBBox;
		door->open_ib = d.openImpeded;
		door->closed_ib = d.closedImpeded;
		door->SetMap(nav.get());

		door->OriginalName = longName;
		door->hp = d.hp;
		door->ac = d.ac;
		door->TrapDetectionDiff = trapDetect;
		door->TrapRemovalDiff = d.trapRemoval;
		door->Trapped = d.trapped;
		door->TrapDetected = trapDetected;
		door->TrapLaunch = d.trapLaunch;

		door->Cursor = d.cursor;
		door->KeyResRef = d.key;
		door->SetScript(d.script, 0);

		door->toOpen[0] = d.toOpen[0];
		door->toOpen[1] = d.toOpen[1];
		// Leave the default sound untouched
		if (!d.openSound.IsEmpty()) {
			door->OpenSound = d.openSound;
		} else {
			door->OpenSound = defaultSound((doorFlags & DOOR_SECRET) ? DS_HOPEN : DS_OPEN);
		}
		if (!d.closeSound.IsEmpty()) {
			door->CloseSound = d.closeSound;
		} else {
			door->CloseSound = defaultSound((doorFlags & DOOR_SECRET) ? DS_HCLOSE : DS_CLOSE);
		}
		ie::ieStrRef openStrRef = ie::ieStrRef(d.lockedStrRef);
		if (openStrRef == ie::ieStrRef(0)) openStrRef = ie::ieStrRef::INVALID; // rewrite 0 to -1
		door->LockedStrRef = openStrRef;

		door->DiscoveryDiff = d.discoveryDiff;
		door->LockDifficulty = d.lockDifficulty;
		door->LinkedInfo = ie::ieVariable(d.linkedInfo);
		// these 2 fields are not sure
		door->NameStrRef = ie::ieStrRef(d.nameStrRef);
		door->SetDialog(d.dialog);
		areDoors.push_back(door);
	}
	// AREImporter::GetContainer
	for (const auto& ac : are->containers) {
		const ie::ieVariable containerName(ac.name);
		ie::Region bbox = ac.bbox;
		ie::Container* cont = nullptr;
		if (!ac.poly) {
			// piles have no polygons and no bounding box in some areas,
			// but bg2 gives them this bounding box at first load
			if (bbox.size.IsInvalid()) {
				bbox.x = ac.pos.x - 7;
				bbox.y = ac.pos.y - 5;
				bbox.w = 16;
				bbox.h = 12;
			}
			cont = nav->AddContainer(containerName, ac.type, nullptr);
			cont->BBox = bbox;
		} else {
			cont = nav->AddContainer(containerName, ac.type, ac.poly);
		}
		cont->SetPos(ac.pos);
		cont->OriginalName = containerName;
		cont->LockDifficulty = ac.lockDifficulty;
		cont->Flags = ac.flags;
		cont->TrapDetectionDiff = ac.trapDetectionDiff;
		cont->TrapRemovalDiff = ac.trapRemovalDiff;
		cont->Trapped = ac.trapped;
		cont->TrapDetected = ac.trapDetected;
		cont->TrapLaunch = ac.trapLaunch;
		// reading items into a container: Interface::ReadItem's checks on each
		for (const auto& raw : ac.items) {
			auto* item = new ie::CREItem(raw);
			item->ResolveExpiry(ie::core->GetGame()->GameTime / ie::core->Time.hour_size);
			if (item->Usages[1] > 0 && item->ItemResRef == ie::core->GoldResRef) {
				item->Usages[0] += ie::core->Roll(1, item->Usages[1], -1);
				item->Usages[1] = 0;
			}
			if (ie::core->ResolveRandomItem(item)) {
				ie::core->SanitizeItem(item);
				// cannot add directly to inventory (ground piles)
				cont->AddItem(item);
			} else {
				delete item;
			}
		}
		if (!ac.script.IsEmpty()) cont->SetScript(ac.script, 0);
		cont->KeyResRef = ac.key;
		cont->OpenFail = ie::ieStrRef(ac.openFail);
	}
	// AREImporter::GetInfoPoint: trap, info and travel regions become scriptables
	for (const auto& r : are->regions) {
		const ie::ieVariable ipName(r.name);
		ie::InfoPoint* ip = nav->GetTileMap()->AddInfoPoint(ipName, r.type, r.poly);
		if (!r.poly) ip->BBox = r.bbox;
		ip->OriginalName = ipName;
		ip->TrapDetectionDiff = r.trapDetectionDiff;
		ip->TrapRemovalDiff = r.trapRemovalDiff;
		ip->Trapped = r.trapped;
		ip->TrapDetected = r.trapDetected;
		ip->TrapLaunch = r.trapLaunch;
		// translate door cursor on infopoint to correct cursor
		ip->Cursor = r.cursor == IE_CURSOR_DOOR ? IE_CURSOR_PASS : r.cursor;
		ip->StrRef = ie::ieStrRef(r.overheadRef); // the overhead text itself shows in stage 8
		ip->SetMap(nav.get());
		ip->Flags = r.flags;
		ip->UsePoint = r.usePoint;
		ip->AltPoint = r.altPoint;
		// PST doesn't use this field, so it will always use the centroid
		if (ip->GetUsePoint()) {
			ip->SetPos(ip->UsePoint);
		} else {
			ip->SetPos(ip->BBox.Center());
		}
		ip->Destination = r.destination;
		ip->EntranceName = ie::ieVariable(r.entrance);
		ip->KeyResRef = r.key;
		ip->TalkPos = r.talkPos;
		ip->DialogName = r.dialogName;
		ip->SetDialog(r.dialog);
		// the PST enter sound (InfoPoint::SetEnter) plays with the audio, stage 13
		ip->EnterWav = r.wav;
		if (!r.script.IsEmpty()) ip->SetScript(r.script, 0);
	}
	// setting up doors at the end, so actors can be bumped if needed
	for (auto& d : areDoors) {
		d->SetDoorOpen(d->IsOpen(), false, 0);
		ApplyDoorTiles(*d);
	}
	DrawObjectDebug();

	// fog of war: the explored bitmap as saved, then the first sight update
	fog = std::make_unique<ie::AreaFog>(ie::Size(int(width), int(height)), gd.HasFeature("SmallFog"));
	if (nav) nav->fog = fog.get();
	fog->areaType = are->areaType;
	fog->LoadExplored(are->explored);
	fogDirty = true;
	UpdateFog();
	return true;
}

// GemRB AreaAnimation::InitAnimation (and the random start of GetAreaAnimation)
void IEArea::InitAnimation(AreaAnim& a)
{
	ie::GameData& gd = *resources->game_data();
	auto af = gd.GetFactory(a.def.bam);
	if (!af) {
		ie::Log(ie::LogLevel::Error, "Map", "Cannot load animation: " + a.def.bam.Str());
		return;
	}
	const auto animCount = af->GetCycleCount();
	if (!animCount) {
		ie::Log(ie::LogLevel::Error, "Map", "Will not load empty animation: " + a.def.bam.Str());
		return;
	}
	uint16_t frame = a.def.frame;
	if (a.def.startFrameRange && (a.flags & ie::A_ANI_RANDOM_START)) {
		frame = ie::RAND<uint16_t>(0, uint16_t(a.def.startFrameRange - 1));
	}
	auto piece = [&](uint16_t cycle) -> std::shared_ptr<ie::Animation> {
		auto anim = af->GetCycle(cycle);
		if (!anim) anim = af->GetCycle(0);
		if (!anim) return nullptr;
		anim->gameAnimation = true;
		anim->SetFrame(frame); // sanity check it first
		anim->flags = uint8_t(a.flags & ~uint32_t(ie::Animation::AnimMask));
		anim->pos = a.def.pos;
		if (a.flags & ie::A_ANI_MIRROR) anim->MirrorAnimation(ie::BlitFlags::MIRRORX);
		return anim;
	};
	if (a.flags & ie::A_ANI_ALLCYCLES) {
		for (uint16_t i = 0; i < animCount; ++i) {
			if (auto p = piece(i)) a.cycles.push_back(std::move(p));
		}
	} else if (auto p = piece(a.def.sequence)) {
		a.cycles.push_back(std::move(p));
	}
	if (a.flags & ie::A_ANI_PALETTE) a.palette = gd.GetPalette(a.def.palette);

	RenderingServer* rs = RenderingServer::get_singleton();
	a.group = rs->canvas_item_create();
	rs->canvas_item_set_parent(a.group, get_canvas_item());
	// sorts with the creatures by Pos.y + height (GemRB SelectObject)
	rs->canvas_item_set_transform(a.group, Transform2D(0, Vector2(a.def.pos.x, a.def.pos.y + a.GetHeight())));
	for (size_t i = 0; i < a.cycles.size(); ++i) {
		a.sprites.push_back(std::make_unique<GameSprite>());
		a.sprites.back()->Create(a.group, (a.flags & ie::A_ANI_BLEND) != 0);
	}
}

ie::Region IEArea::AreaAnim::DrawingRegion() const
{
	ie::Region r(def.pos, ie::Size());
	for (const auto& anim : cycles) {
		ie::Region animRgn = anim->animArea;
		animRgn.x += def.pos.x;
		animRgn.y += def.pos.y;
		r.ExpandToRegion(animRgn);
	}
	return r;
}

const ie::Color* IEArea::GlobalTint() const
{
	if (!are) return nullptr;
	return ie::GlobalTint(are->areaType, are->areaFlags, gameTime);
}

// GemRB Map::GetLighting
ie::Color IEArea::GetLighting(const ie::Point& p) const
{
	if (!nav) return ie::Color(255, 255, 255, 255);
	return nav->tileProps.QueryLighting(ie::SearchmapPoint(p));
}

static Color ToGodot(const ie::Color& c) { return Color(c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f); }

// GemRB Map::DrawMap, the area animation half (GetNextAreaAnimation, DrawAreaAnimation)
void IEArea::DrawAnimations()
{
	const ie::Color* globalTint = GlobalTint();
	RenderingServer* rs = RenderingServer::get_singleton();
	const AreaAnim* master = nullptr; // the first Sync animation, for syncing purposes
	for (auto& ap : anims) {
		AreaAnim& a = *ap;
		const bool visible = (a.flags & ie::A_ANI_ACTIVE) && ie::GameTime::Schedule(a.def.appearance, gameTime) && AnimVisibleInFog(a);
		rs->canvas_item_set_visible(a.group, visible);
		if (!visible) continue;

		// SetDrawingStencilForAreaAnimation: the walls in front of Pos + height
		ie::Point p = a.def.pos;
		p.y += a.def.height;
		const bool behind = walls.UpdateStencil(a.stencil.stencil, a.DrawingRegion(), p);
		a.stencil.channel = (behind && !(a.flags & ie::A_ANI_NO_WALL)) ? ie::StencilChannel::Green : ie::StencilChannel::None;
		a.stencil.dither = false;
		if (a.stencil.channel != ie::StencilChannel::None) a.stencil.Upload();

		// COLOR_MOD | BLENDED; lighting only with the (misnamed) NoShadow flag
		ie::Color tint(255, 255, 255, 255);
		if (a.flags & ie::A_ANI_NO_SHADOW) tint = GetLighting(a.def.pos);
		bool colorMod = true;
		ie::ApplyGlobalTint(globalTint, tint, colorMod);
		// AreaAnimation::Draw: transparency becomes ALPHA_MOD
		tint.a = a.def.transparency ? uint8_t(255 - a.def.transparency) : 255;
		const Color mod = ToGodot(tint);
		const Vector2 offset(0, -a.GetHeight());
		for (size_t i = a.cycles.size(); i-- > 0;) { // drawn last cycle first
			GameSprite& s = *a.sprites[a.cycles.size() - 1 - i];
			s.Clear();
			auto frame = a.cycles[i]->CurrentFrame();
			if (!frame) continue;
			s.SetStencil(&a.stencil);
			s.Draw(*frame, a.palette, offset, mod);
		}

		// AreaAnimation::Update
		auto& first = *a.cycles[0];
		if (master && (first.flags & ie::Animation::Sync)) {
			first.GetSyncedNextFrame(*master->cycles[0]);
		} else {
			first.NextFrame();
		}
		for (size_t i = 1; i < a.cycles.size(); ++i) {
			if (a.cycles[i]->flags & ie::Animation::Sync) a.cycles[i]->GetSyncedNextFrame(first);
			else a.cycles[i]->NextFrame();
		}
		if (!master && (a.flags & ie::A_ANI_SYNC)) master = &a;
	}
}

// GemRB Map::DrawMap, the actor half: UpdateDrawingState, the wall stencil
// (SetDrawingStencilForScriptable), the light and global tint, then Draw.
void IEArea::DrawActors()
{
	const ie::Color* globalTint = GlobalTint();
	for (ObjectID id : actorIds) {
		auto* actor = Object::cast_to<IEActor>(ObjectDB::get_instance(id));
		if (!actor) continue;
		// SetPriority: creatures out of their schedule are neither drawn nor run
		const bool scheduled = actor->Mover().Schedule(gameTime, true);
		if (!scheduled) {
			actor->set_visible(false);
			continue;
		}
		// always update the animations even if we arent visible
		actor->Advance();
		bool visible = true;
		if (fog && showFog) {
			const ie::Movable& m = actor->Mover();
			visible = false;
			if (fog->IsExplored(m.Pos)) {
				// apparently birds and the dead are always visible?
				visible = fog->IsVisible(m.Pos) || (m.Modified[IE_DONOTJUMP] & DNJ_BIRD) || (m.InternalFlags & IF_REALLYDIED);
			}
		}
		actor->set_visible(visible);
		if (!visible) continue;
		StencilTexture& st = actor->WallStencil();
		st.channel = ie::StencilChannel::None;
		if (!actor->IsBird()) { // birds are never occluded
			const ie::Point& pos = actor->Mover().Pos;
			if (walls.UpdateStencil(st.stencil, actor->DrawingRegion(), pos)) {
				// STENCIL_DITHER with the red channel (GemRB's default; selected or
				// hovered creatures use alpha, which dithers the same pixels)
				st.channel = ie::StencilChannel::Red;
				st.dither = true;
				st.Upload();
			}
		}
		ie::Color tint = GetLighting(actor->Mover().Pos);
		bool colorMod = false; // the actor's flags have no COLOR_MOD yet
		ie::ApplyGlobalTint(globalTint, tint, colorMod);
		tint.a = 255; // TODO(stage 9): 255 - IE_TRANSLUCENT, invisibility, blur
		actor->SetDrawTint(ToGodot(tint));
		actor->Redraw();
	}
}

Array IEArea::get_area_actors() const
{
	Array out;
	for (ObjectID id : areActors) {
		if (Object* o = ObjectDB::get_instance(id)) out.push_back(o);
	}
	return out;
}

Dictionary IEArea::get_are_info() const
{
	Dictionary d;
	if (!are) return d;
	d["wed"] = String(are->wed.Str().c_str());
	d["area_type"] = int(are->areaType);
	d["area_flags"] = int(are->areaFlags);
	d["actors"] = int(areActors.size());
	d["animations"] = int(anims.size());
	d["doors"] = int(are->doors.size());
	d["containers"] = int(are->containers.size());
	d["regions"] = int(are->regions.size());
	d["ambients"] = int(are->ambients.size());
	d["spawns"] = int(are->spawns.size());
	d["entrances"] = int(are->entrances.size());
	return d;
}
