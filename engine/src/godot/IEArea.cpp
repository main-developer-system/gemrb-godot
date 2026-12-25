// SPDX-License-Identifier: GPL-2.0-or-later
#include "WorldMap.h"
#include "Interface.h"
#include "IEArea.h"
#include "Recorder.h"
#include "EffectQueue.h"
#include "TextArea.h"
#include "guiscripts/GUIScripts.h"

#include "AreaAnimation.h"
#include "Container.h"
#include "Door.h"
#include "Game.h"
#include "script/GameScript.h"
#include "Debug.h"
#include "GameControl.h"
#include "GUIAnimation.h"
#include "GameData.h"
#include "Button.h"
#include "CHUImporter.h"
#include "GUIScriptInterface.h"
#include "EventMgr.h"
#include "GodotSound.h"
#include "GodotVideo.h"
#include "Window.h"
#include "WindowManager.h"
#include "IEActor.h"
#include "Images.h"
#include "InfoPoint.h"
#include "Log.h"
#include "ie_stats.h"
#include "TileMap.h"
#include "TileOverlay.h"
#include "TISImporter.h"

#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/canvas_layer.hpp>
#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/input_event_mouse_motion.hpp>
#include <godot_cpp/classes/input_event_with_modifiers.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/camera2d.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>

#include <algorithm>
#include <cstdlib>
#include <cstring>

using namespace godot;

namespace {
constexpr int kAtlasCols = 64; // tiles per atlas row (4096 px)

std::string Std(const String& s) { return std::string(s.utf8().get_data()); }
Color ToGodot(const ie::Color& c) { return Color(c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f); }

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
uniform float brightness = 1.0;             // BlitRGBA u_brightness, u_contrast (GodotVideo::SetGamma)
uniform float contrast = 1.0;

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
	col = clamp((col + (brightness - 1.0)) * contrast, 0.0, 1.0);
	if (grey_mode != 0) {
		float grey = (col.r + col.g + col.b) * 0.333333;
		col = grey_mode == 1 ? vec3(grey) : vec3(grey + 21.0 / 256.0, grey, max(0.0, grey - 32.0 / 256.0));
	}
	COLOR = vec4(col, 1.0);
}
)";

// the screen: GemRB's WindowManager on the Godot video driver. Its game window holds the
// GameControl (the game's rules ask it for the viewport, the dialogue state and the pause,
// and the mouse goes to it); the core owns the WindowManager and deletes it at shutdown.
std::shared_ptr<GodotVideo> video;
ie::Window* standIn = nullptr; // owned by the WindowManager

ie::Size ScreenSize(const Node* node)
{
	const Vector2 s = node->get_viewport()->get_visible_rect().size;
	return ie::Size(std::max(1, int(s.x)), std::max(1, int(s.y)));
}

// The finished picture on the window. SDL draws GemRB's screen to the window with
// ScaleQuality "best", which is linear filtering; Godot's own copy to the window is always
// nearest. So the main viewport is taken off the window, and a second viewport of the
// window's size shows its texture, filtered.
struct ScaledPicture {
	RID viewport, canvas, item;
	Window* window = nullptr;
	Vector2i shownSize;
	Transform2D shownFit;

	void Start(Window* win)
	{
		RenderingServer* rs = RenderingServer::get_singleton();
		window = win;
		viewport = rs->viewport_create();
		rs->viewport_set_disable_3d(viewport, true);
		rs->viewport_set_update_mode(viewport, RenderingServer::VIEWPORT_UPDATE_ALWAYS);
		rs->viewport_set_active(viewport, true);
		canvas = rs->canvas_create();
		rs->viewport_attach_canvas(viewport, canvas);
		item = rs->canvas_item_create();
		rs->canvas_item_set_parent(item, canvas);
		rs->canvas_item_set_default_texture_filter(item, RenderingServer::CANVAS_ITEM_TEXTURE_FILTER_LINEAR);
		// drawn after the main viewport, in the same frame
		rs->viewport_set_parent_viewport(window->get_viewport_rid(), viewport);
		rs->viewport_set_update_mode(window->get_viewport_rid(), RenderingServer::VIEWPORT_UPDATE_ALWAYS);
	}

	// before every frame (during movies too): Godot puts the main viewport back on the window
	// whenever the window changes, and in this stretch mode it sends no signal for that
	void Fit()
	{
		if (!window || !viewport.is_valid()) return;
		const Vector2i size = window->get_size();
		if (size.x <= 0 || size.y <= 0) return;
		RenderingServer* rs = RenderingServer::get_singleton();
		const Transform2D fit = window->get_final_transform();
		rs->viewport_attach_to_screen(window->get_viewport_rid(), Rect2(), DisplayServer::INVALID_WINDOW_ID);
		if (size == shownSize && fit == shownFit) return;
		shownSize = size;
		shownFit = fit;
		const Rect2 all(Vector2(), size);
		const Rect2 picture(fit.get_origin(), window->get_visible_rect().size * fit.get_scale());
		rs->viewport_set_size(viewport, size.x, size.y);
		rs->viewport_attach_to_screen(viewport, all, window->get_window_id());
		rs->canvas_item_clear(item);
		rs->canvas_item_add_rect(item, all, Color(0, 0, 0));
		rs->canvas_item_add_texture_rect(item, picture, rs->viewport_get_texture(window->get_viewport_rid()));
	}

	void Stop()
	{
		RenderingServer* rs = RenderingServer::get_singleton();
		if (!viewport.is_valid() || !rs) return;
		for (RID* r : { &item, &canvas, &viewport }) {
			rs->free_rid(*r);
			*r = RID();
		}
		window = nullptr;
		shownSize = Vector2i();
	}
};
std::unique_ptr<ScaledPicture> scaledPicture; // made with the screen: Godot's types need Godot running

// the video driver and the WindowManager, once: GemRB's Interface::Init makes them
void StartScreen(Node* node)
{
	const ie::Size screen = ScreenSize(node);
	ie::core->config.Width = screen.w;
	ie::core->config.Height = screen.h;
	ie::core->audioSettings.SetScreenSize(screen);
	if (!ie::core->winmgr) {
		video = std::make_shared<GodotVideo>();
		video->SetScreenSize(screen);
		ie::VideoDriver = video; // GemRB's global video driver (Interface::Init loads the plugin)
		// the screen GemRB's windows are composited on: screen space, above the map
		auto* layer = memnew(CanvasLayer);
		layer->set_name("GemRBScreen");
		layer->set_layer(10);
		auto* screenNode = memnew(Node2D);
		layer->add_child(screenNode);
		node->add_child(layer);
		StartSound(node);
		// the loading window's bar moves while a game or an area loads, inside one Godot frame
		ie::core->presentFrame = [node]() {
			static_cast<IEArea*>(node)->RecordFrame();
			RenderingServer::get_singleton()->force_draw();
		};
		ie::core->pollInput = []() {
			DisplayServer::get_singleton()->process_events();
			Input::get_singleton()->flush_buffered_events();
		};
		scaledPicture = std::make_unique<ScaledPicture>();
		scaledPicture->Start(node->get_window());
		RenderingServer::get_singleton()->connect("frame_pre_draw", Callable(node, "fit_picture"));
		scaledPicture->Fit();
		video->AttachScreen(screenNode->get_canvas_item(), node->get_viewport()->get_viewport_rid());
		ie::core->winmgr = std::make_unique<ie::WindowManager>(video, std::make_shared<ie::CHUImporter>());
		// the GUI scripts switch the game off by this name while a window like the inventory is open
		ie::RegisterScriptableWindow(ie::core->winmgr->GetGameWindow(), "GAMEWIN", 0);
		ie::core->winmgr->SetCursorFeedback(ie::WindowManager::CursorFeedback(ie::core->config.MouseFeedback));
		// GemRB Interface::Interface applies these saved settings when it makes the display
		video->SetGamma(int(ie::core->GetDictionary().Get("Brightness Correction", 0)), int(ie::core->GetDictionary().Get("Gamma Correction", 0)));
		ie::core->ApplyTooltipDelay();
		// GemRB's Main.py: the scroll bar every scrolling view is made from
		if (ie::core->GetGUIScriptEngine()) ie::core->GetGUIScriptEngine()->RunFunction("Main", "Init");
		// GemRB loads the game after the video driver, so the world map pictures (WMPImporter's
		// MOS sprites) are driver sprites; the viewer loads the game first, so make them now
		if (ie::core->worldmap) {
			for (size_t i = 0; i < ie::core->worldmap->GetMapCount(); ++i) {
				ie::WorldMap* wm = ie::core->worldmap->GetWorldMap(i);
				if (auto mos = ie::core->gamedata->GetResourceHolder<ie::ImageMgr>(wm->MapResRef)) {
					wm->SetMapMOS(mos->GetSprite2D());
				}
			}
		}
	}
}

// GemRB Interface::Main's QF_ENTERGAME: StartGameControl, then the game window takes it
void EnterGame(Node* node)
{
	if (ie::core->GetGameControl()) return;
	StartScreen(node);
	ie::core->SetEventFlag(EF_EXPANSION);
	ie::GameControl* gc = ie::core->StartGameControl();
	// the game screen's windows: GUIScripts/<game>/Game.py EnterGame (message window, action
	// bar, options and portraits), ported to C++ (guiscripts/)
	ie::core->GetGUIScriptEngine()->RunFunction("Game", "EnterGame");
	// GemRB delivers screen events only while some GUI window is open (WindowManager::
	// DispatchEvent returns early on an empty window list). For a game whose Game.py is not
	// ported yet, one empty window stands in: nothing hits it, so every mouse event falls
	// through to the game window as in GemRB.
	if (!ie::gs::GemRB::GetView("MSGWIN") && !standIn) {
		standIn = ie::core->winmgr->MakeWindow(ie::Region());
	}
	ie::Window* gamewin = ie::core->winmgr->GetGameWindow();
	gamewin->AddSubviewInFrontOfView(gc);
	gamewin->SetDisabled(false);
	gamewin->SetVisible(true);
	gamewin->Focus();

	// GemRB Interface::Main: the edge scroll speed depends on the frames a second
	const int speed = int(ie::core->GetDictionary().Get("Mouse Scroll Speed", 10));
	const int refresh = ie::VideoDriver->GetDisplayRefreshRate();
	ie::core->SetMouseScrollSpeed(refresh > 0 ? std::max(int(1080.0 * (speed / 36.0) / refresh), 1) : speed + 1);
}
} // namespace

// GemRB Interface::Main: the QuitFlag bits, handled before the frame
void IEArea::HandleQuitFlags()
{
	int& QuitFlag = ie::core->QuitFlag;
	if (QuitFlag & (QF_QUITGAME | QF_EXITGAME)) {
		// closing windows must come before tearing anything else down (some close handlers
		// expect the game); then the game is deleted with its areas and creatures
		if (ie::core->winmgr) ie::core->winmgr->CloseAllWindows();
		standIn = nullptr;
		DropGameViews();
		ie::core->QuitGame(QuitFlag & QF_EXITGAME);
	}

	if (QuitFlag & (QF_QUITGAME | QF_EXITGAME | QF_LOADGAME | QF_ENTERGAME)) {
		if (ie::core->winmgr) {
			ie::Window* gamewin = ie::core->winmgr->GetGameWindow();
			if (ie::GameControl* gc = ie::core->gamectrl) {
				delete gamewin->RemoveSubview(gc);
				ie::core->SetGameControl(nullptr);
			}
			gamewin->SetVisible(false);
		}
		//clear cutscenes; clear fade/screenshake effects
		ie::core->timer = ie::GlobalTimer();
		QuitFlag &= ~QF_QUITGAME;
	}

	if (QuitFlag & QF_EXITGAME) {
		QuitFlag = QF_KILL;
		get_tree()->quit();
		return;
	}

	if (QuitFlag & QF_LOADGAME) {
		QuitFlag &= ~QF_LOADGAME;

		DropGameViews();
		ie::core->LoadGame(ie::core->gameToLoad.save, ie::core->gameToLoad.versionOverride);
		ie::core->gameToLoad.save.reset();
		//after loading a game, always check if the game needs to be upgraded
	}

	if (QuitFlag & QF_ENTERGAME) {
		if (ie::core->winmgr) ie::core->winmgr->CloseAllWindows();
		QuitFlag &= ~QF_ENTERGAME;
		ie::Game* game = ie::core->GetGame();
		if (game) {
			// Log(MESSAGE, "Core", "Setting up the Console..."): the console comes with the debug tools
			if (ie::core->winmgr) ie::core->winmgr->FadeColor = ie::Color();

			// rearrange party slots
			game->ConsolidateParty();
			standIn = nullptr; // CloseAllWindows took it
			EnterGame(this);
			ie::GameControl* gc = ie::core->GetGameControl();

			//switch map to protagonist
			const ie::Actor* actor = ie::core->GetFirstSelectedPC(true);
			if (actor && gc) {
				gc->ChangeMap(actor, true);
			}
			if (gc) gc->SetScalePercent(game->zoomLevel);
		} else {
			ie::Log(ie::LogLevel::Error, "Core", "No game to enter...");
			QuitFlag = QF_QUITGAME;
		}
	}

	if (QuitFlag & QF_CHANGESCRIPT) {
		QuitFlag &= ~QF_CHANGESCRIPT;
		ie::core->GetGUIScriptEngine()->RunFunction(ie::core->nextScript.c_str(), "OnLoad");
	}
}

void IEArea::DropGameViews()
{
	for (int i = 0; i < get_child_count(); ++i) {
		if (auto* view = Object::cast_to<IEActor>(get_child(i))) {
			view->Detach();
			view->queue_free();
		}
	}
	actorViews.clear();
	ownViews.clear();
	Clear();
	emit_signal("game_reset");
}

void IEArea::GUIFrame()
{
	if (ie::core->EventFlag && ie::core->GetGameControl()) ie::core->HandleEvents();
	ie::core->UpdateTimers(ie::GetMilliseconds());
	if (ie::core->winmgr) {
		ie::core->winmgr->DrawWindows();
		ie::VideoDriver->SwapBuffers(0);
	}
}

int IEArea::get_pc_stat(int slot, int stat, bool base) const
{
	ie::Game* game = ie::core->GetGame();
	const ie::Actor* pc = game ? game->FindPC(slot) : nullptr;
	if (!pc) return -1;
	return int(base ? pc->GetBase(unsigned(stat)) : pc->GetStat(unsigned(stat)));
}

void IEArea::set_pc_stat(int slot, int stat, int value)
{
	ie::Game* game = ie::core->GetGame();
	ie::Actor* pc = game ? game->FindPC(slot) : nullptr;
	if (pc) pc->SetBase(unsigned(stat), uint32_t(value));
}

int IEArea::apply_pc_effect(int slot, const String& effect, int param1, int param2, int timing, int duration)
{
	ie::Game* game = ie::core->GetGame();
	ie::Actor* pc = game ? game->FindPC(slot) : nullptr;
	if (!pc) return -1;
	const std::string name = Std(effect);
	ie::EffectRef ref { name.c_str(), -1 };
	auto fx = ie::EffectQueue::CreateEffect(ref, ie::ieDword(param1), ie::ieDword(param2), ie::ieWord(timing));
	if (!fx) return -2;
	fx->Duration = ie::ieDword(duration);
	fx->Target = FX_TARGET_PRESET;
	return ie::core->ApplyEffect(std::move(fx), pc, pc);
}

String IEArea::get_tlk_string(int strref, int flags) const
{
	if (!ie::core || !ie::core->strings) return String();
	return String::utf8(ie::core->strings->GetString(uint32_t(strref), uint32_t(flags)).c_str());
}

PackedStringArray IEArea::get_pc_items(int slot) const
{
	PackedStringArray out;
	ie::Game* game = ie::core->GetGame();
	const ie::Actor* pc = game ? game->FindPC(slot) : nullptr;
	if (!pc) return out;
	for (int i = 0; i < pc->inventory.GetSlotCount(); ++i) {
		const ie::CREItem* item = pc->inventory.GetSlotItem(ie::ieDword(i));
		if (!item) continue;
		out.push_back(String::num_int64(i) + ":" + String(item->ItemResRef.c_str()) + ":" + String::num_int64(item->Usages[0]));
	}
	return out;
}

PackedStringArray IEArea::get_pc_effects(int slot) const
{
	PackedStringArray out;
	ie::Game* game = ie::core->GetGame();
	const ie::Actor* pc = game ? game->FindPC(slot) : nullptr;
	if (!pc) return out;
	out.push_back("id " + String::num_int64(pc->GetGlobalID()) + " " + String(pc->GetScriptName().c_str()));
	// spellbook: per type, level 1's memorizable (with bonus) and known counts
	for (int type = 0; type < 3; ++type) {
		out.push_back("book" + String::num_int64(type) + " mem " + String::num_int64(pc->spellbook.GetMemorizableSpellsCount(type, 0, true)) + " known " + String::num_int64(pc->spellbook.GetKnownSpellsCount(type, 0)) + " memorized " + String::num_int64(pc->spellbook.GetMemorizedSpellsCount(type, 0, false)));
	}
	auto it = pc->fxqueue.GetFirstEffect();
	while (const ie::Effect* fx = pc->fxqueue.GetNextEffect(it)) {
		out.push_back(String::num_int64(fx->Opcode) + "/" + String(fx->SourceRef.c_str()));
	}
	return out;
}

Vector2i IEArea::get_protagonist_position() const
{
	const ie::Actor* actor = ie::core->GetGame() ? ie::core->GetFirstSelectedPC(true) : nullptr;
	if (!actor) return Vector2i(-1, -1);
	return Vector2i(actor->Pos.x, actor->Pos.y);
}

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

void IEArea::release_shared()
{
	// GemRB ~Interface: the windows go first, the game window deleting its GameControl
	ie::core->winmgr.reset();
	standIn = nullptr;
	ie::core->SetGameControl(nullptr);
	ie::VideoDriver.reset();
	video.reset();
}

// the area pixel at the window's top left corner, as Godot's camera shows it
static ie::Point CameraOrigin(const CanvasItem* area)
{
	const Vector2 origin = area->get_global_transform_with_canvas().affine_inverse().xform(Vector2());
	return ie::Point(int(std::floor(origin.x)), int(std::floor(origin.y)));
}

// the game moved its view (a script's camera move or shake, a scroll key, the mouse at the
// window's edge, a portrait's double click): Godot's camera goes there
void IEArea::FollowGameView()
{
	const ie::GameControl* gc = ie::core->GetGameControl();
	if (!gc || !is_inside_tree() || !viewKnown) return;
	const ie::Point wanted = gc->Viewport().origin;
	const unsigned percent = gc->GetScalePercent();
	if (wanted == lastView && percent == lastScale) return;
	Camera2D* camera = get_viewport()->get_camera_2d();
	if (!camera) return;
	camera->force_update_scroll(); // the scene may have moved it since the last frame
	if (percent != lastScale) { // the wheel over the map
		camera->set_zoom(Vector2(1, 1) * (100.0f / float(percent)));
		camera->force_update_scroll();
	}
	lastView = wanted;
	lastScale = percent;
	const ie::Point shown = CameraOrigin(this);
	camera->set_position(camera->get_position() + Vector2(real_t(wanted.x - shown.x), real_t(wanted.y - shown.y)));
	camera->force_update_scroll();
}

void IEArea::SyncGameView()
{
	ie::GameControl* gc = ie::core->GetGameControl();
	if (!gc || !is_inside_tree()) return;
	FollowGameView();
	if (Camera2D* camera = get_viewport()->get_camera_2d()) camera->force_update_scroll();
	const float zoom = std::max(0.01f, float(get_global_transform_with_canvas().get_scale().x));
	const unsigned percent = unsigned(std::lround(100.0f / zoom / 5.0f)) * 5;
	if (percent != gc->GetScalePercent()) gc->SetScalePercent(percent);
	gc->MoveViewportUnlockedTo(CameraOrigin(this), false);
	lastView = gc->Viewport().origin;
	lastScale = gc->GetScalePercent();
	viewKnown = true;
}

// GemRB SDLVideoDriver BlocksEvents: in cutscenes only cursor moves, cheats and the console
// work; text screens, which scripts open paused, do too
static bool BlocksEvents(int mod)
{
	if (mod != 0) return false;
	if (ie::core->GetDictionary().Get("AskAndExit", 2) == 1) return false; // asking to quit
	if (ie::core->PlayingMovie()) return false; // a key or a click ends the movie
	if (!ie::core->InCutSceneMode(false)) return false;
	return !ie::core->IsFreezed();
}

static int Modifiers(const InputEventWithModifiers& e)
{
	int mod = 0;
	if (e.is_shift_pressed()) mod |= GEM_MOD_SHIFT;
	if (e.is_ctrl_pressed()) mod |= GEM_MOD_CTRL;
	if (e.is_alt_pressed()) mod |= GEM_MOD_ALT;
	return mod;
}

void IEArea::gemrb_text(const String& text)
{
	if (!video || !video->GetEventMgr()) return;
	SyncGameView();
	video->GetEventMgr()->DispatchEvent(ie::EventMgr::CreateTextEvent(text.utf8().get_data()));
}

// part 1 presses, 2 releases, 3 does both
void IEArea::gemrb_key(int key, int mod, int part)
{
	if (!video || !video->GetEventMgr() || key == 0 || BlocksEvents(mod)) return;
	SyncGameView();
	if (part & 1) video->GetEventMgr()->DispatchEvent(ie::EventMgr::CreateKeyEvent(ie::KeyboardKey(key), true, mod));
	if (part & 2) video->GetEventMgr()->DispatchEvent(ie::EventMgr::CreateKeyEvent(ie::KeyboardKey(key), false, mod));
}

// GemRB SDLVideoDriver TranslateKeycode, for Godot's key codes
static int TranslateKeycode(Key key)
{
	if (key >= KEY_F1 && key <= KEY_F12) return 0x90 + int(key - KEY_F1); // GEM_FUNCTIONX
	if (key >= KEY_KP_0 && key <= KEY_KP_9) return '0' + int(key - KEY_KP_0);
	switch (key) {
		case KEY_ESCAPE: return GEM_ESCAPE;
		case KEY_END: return GEM_END;
		case KEY_HOME: return GEM_HOME;
		case KEY_UP: return GEM_UP;
		case KEY_DOWN: return GEM_DOWN;
		case KEY_LEFT: return GEM_LEFT;
		case KEY_RIGHT: return GEM_RIGHT;
		case KEY_DELETE: return GEM_DELETE;
		case KEY_BACKSPACE: return GEM_BACKSP;
		case KEY_ENTER:
		case KEY_KP_ENTER: return GEM_RETURN;
		case KEY_ALT: return GEM_ALT;
		case KEY_TAB:
		case KEY_BACKTAB: return GEM_TAB;
		case KEY_PAGEUP: return GEM_PGUP;
		case KEY_PAGEDOWN: return GEM_PGDOWN;
		case KEY_SCROLLLOCK: return GEM_GRAB;
		case KEY_KP_ADD: return '+';
		case KEY_KP_SUBTRACT: return '-';
		case KEY_KP_MULTIPLY: return '*';
		case KEY_KP_DIVIDE: return '/';
		case KEY_KP_PERIOD: return '.';
		default: break;
	}
	if (key >= KEY_A && key <= KEY_Z) return 'a' + int(key - KEY_A); // SDL names letters in lower case
	return key >= KEY_SPACE && key < KEY_ASCIITILDE + 1 ? int(key) : 0;
}

// GemRB SDLVideoDriver ProcessEvent: SDL_KEYDOWN, SDL_KEYUP and SDL_TEXTINPUT
bool IEArea::gemrb_key_event(const Ref<InputEvent>& event)
{
	const Ref<InputEventKey> e = event;
	if (e.is_null() || !video || !video->GetEventMgr()) return false;
	const int mod = Modifiers(**e);
	const int key = TranslateKeycode(e->get_keycode());
	if (!e->is_echo()) Recorder::Get().Note("key", std::string(e->is_pressed() ? "down " : "up ") + e->as_text_keycode().utf8().get_data());
	if (!e->is_pressed()) {
		gemrb_key(key, mod, 2);
		return key != 0;
	}
	const bool typing = video->InTextInput();
	const bool printable = key >= ' ' && key < GEM_LEFT;
	// a letter typed into a text field arrives as text only
	if (!(printable && typing && (mod & ~GEM_MOD_SHIFT) == 0)) gemrb_key(key, mod, 1);
	const char32_t typed = e->get_unicode();
	if (typing && typed >= ' ' && typed != 0x7f && !(mod & GEM_MOD_CTRL) && !BlocksEvents(0)) {
		gemrb_text(String::chr(typed));
	}
	return key != 0 || typed != 0;
}

// for the bug recorder: what a click fell on
static std::string ClickNote(const ie::Point& p, ie::EventButton btn, bool down)
{
	std::string note = std::format("{} {} at {},{}", btn == GEM_MB_ACTION ? "left" : btn == GEM_MB_MENU ? "right" : "middle", down ? "down" : "up", p.x, p.y);
	if (!down) return note;
	for (const ie::Window* win : ie::core->winmgr->OpenWindows()) {
		if (!win->IsVisible() || !win->Frame().PointInside(p)) continue;
		const ie::ViewScriptingRef* ref = win->GetScriptingRef();
		note += std::format(" on window {}:{}", ref ? ref->ScriptingGroup().c_str() : "?", ref ? int(ref->Id) : -1);
		for (int id = 0; ref && id < 130; ++id) {
			const ie::Control* c = ie::GetControl(ie::ScriptingId(id), win);
			if (c && c->IsVisible() && ie::Region(c->ConvertPointToScreen(ie::Point()), c->Dimensions()).PointInside(p)) note += std::format(" control {}", id);
		}
		return note;
	}
	if (const ie::GameControl* gc = ie::core->GetGameControl()) {
		const ie::Point at = gc->GameMousePos();
		note += std::format(" on the map at {}.{} pointer {}", at.x, at.y, gc->GetLastCursor());
		const ie::Game* game = ie::core->GetGame();
		const ie::Map* map = game ? game->GetCurrentArea() : nullptr;
		if (const ie::Actor* a = map ? map->GetActor(at, GA_NO_DEAD | GA_NO_UNSCHEDULED) : nullptr) note += std::format(" creature {}", a->GetScriptName().c_str());
	}
	return note;
}

bool IEArea::gemrb_mouse(const Ref<InputEvent>& event)
{
	if (!video || !video->GetEventMgr() || event.is_null()) return false;
	SyncGameView();
	int mod = 0;
	const Ref<InputEventWithModifiers> withMods = event;
	if (withMods.is_valid()) {
		if (withMods->is_shift_pressed()) mod |= GEM_MOD_SHIFT;
		if (withMods->is_ctrl_pressed() || withMods->is_meta_pressed()) mod |= GEM_MOD_CTRL;
		if (withMods->is_alt_pressed()) mod |= GEM_MOD_ALT;
	}
	const Ref<InputEventMouseMotion> motion = event;
	if (motion.is_valid()) {
		const Vector2 p = motion->get_position();
		ie::Event e = ie::EventMgr::CreateMouseMotionEvent(ie::Point(int(p.x), int(p.y)), mod);
		video->GetEventMgr()->DispatchEvent(std::move(e));
		if (std::getenv("GEMRB_MOUSE_DEBUG") && map && ie::core->GetGameControl()) {
			const ie::GameControl* gc = ie::core->GetGameControl();
			const ie::Point gp = gc->GameMousePos();
			const ie::Door* d = map->TMap->GetDoor(gp);
			const ie::Actor* a = map->GetActor(gp, GA_NO_DEAD | GA_NO_UNSCHEDULED);
			UtilityFunctions::print("[over] game ", gp.x, ",", gp.y, " door ", d ? d->GetScriptName().c_str() : "-",
				" visible ", d && d->Visible(), " cursor field ", d ? int(d->Cursor) : -1, " actor ", a ? a->GetScriptName().c_str() : "-",
				" explored ", map->IsExplored(gp));
		}
		return true;
	}
	const Ref<InputEventMouseButton> button = event;
	if (button.is_valid()) {
		if (BlocksEvents(mod)) return true;
		// GemRB SDL20VideoDriver: SDL_MOUSEWHEEL (lists scroll, the map zooms)
		const MouseButton which = button->get_button_index();
		if (which >= MOUSE_BUTTON_WHEEL_UP && which <= MOUSE_BUTTON_WHEEL_RIGHT) {
			if (!button->is_pressed()) return true;
			Recorder::Get().Note("mouse", which == MOUSE_BUTTON_WHEEL_UP ? "wheel up" : which == MOUSE_BUTTON_WHEEL_DOWN ? "wheel down" : "wheel sideways");
			const int speed = ie::core->GetMouseScrollSpeed();
			const bool vertical = which == MOUSE_BUTTON_WHEEL_UP || which == MOUSE_BUTTON_WHEEL_DOWN;
			const int amount = which == MOUSE_BUTTON_WHEEL_UP || which == MOUSE_BUTTON_WHEEL_RIGHT ? speed : -speed;
			video->GetEventMgr()->DispatchEvent(ie::EventMgr::CreateMouseWheelEvent(vertical != bool(mod & GEM_MOD_SHIFT) ? ie::Point(0, amount) : ie::Point(amount, 0)));
			return true;
		}
		ie::EventButton btn = 0;
		switch (button->get_button_index()) {
			case MOUSE_BUTTON_LEFT: btn = GEM_MB_ACTION; break;
			case MOUSE_BUTTON_RIGHT: btn = GEM_MB_MENU; break;
			case MOUSE_BUTTON_MIDDLE: btn = GEM_MB_MIDDLE; break;
			default: return false;
		}
		const Vector2 p = button->get_position();
		if (Recorder::Get().Running()) Recorder::Get().Note("mouse", ClickNote(ie::Point(int(p.x), int(p.y)), btn, button->is_pressed()));
		ie::Event e = ie::EventMgr::CreateMouseBtnEvent(ie::Point(int(p.x), int(p.y)), btn, button->is_pressed(), mod);
		video->GetEventMgr()->DispatchEvent(std::move(e));
		if (std::getenv("GEMRB_MOUSE_DEBUG")) {
			const ie::GameControl* gc = ie::core->GetGameControl();
			ie::Window* gw = ie::core->winmgr->GetGameWindow();
			UtilityFunctions::print("[mouse] ", button->is_pressed() ? "down " : "up ", p, " selected ", int(ie::core->GetGame()->selected.size()),
				" cursor ", gc ? gc->GetLastCursor() : -1, " gamewin visible ", gw->IsVisible(), " disabled ", gw->IsDisabled(),
				" gc in window ", gc && gc->GetWindow() == gw, " gc frame ", gc ? gc->Frame().w : -1, "x", gc ? gc->Frame().h : -1,
				" mousedown ", ie::EventMgr::MouseDown(), " hit ", gc ? gc->HitTest(gc->ConvertPointFromScreen(ie::Point(int(p.x), int(p.y)))) : false,
				" subview is gc ", gw->SubviewAt(gw->ConvertPointFromScreen(ie::Point(int(p.x), int(p.y))), false, true) == gc,
				" gc flags ", int64_t(gc ? gc->Flags() : 0), " cutscene ", ie::core->InCutSceneMode(), " dialog flags ", int64_t(gc ? gc->GetDialogueFlags() : 0), " area ", ie::core->GetGame()->GetCurrentArea() != nullptr);
		}
		return true;
	}
	return false;
}

int IEArea::get_gemrb_cursor() const
{
	const ie::GameControl* gc = ie::core->GetGameControl();
	return gc ? int(gc->GetLastCursor()) : -1;
}

// ---- loading ----

bool IEArea::load_are(const Ref<IEResources>& res, const String& are_resref)
{
	if (res.is_null() || !res->game_data() || !ie::core->GetGame()) return false;
	EnterGame(this);
	Clear();
	resources = res;
	const ie::ResRef areRef(Std(are_resref));
	// GemRB Game::GetMap(area, true): loads it (Game::LoadMap and the ARE importer) and
	// makes it the current area
	ie::Map* m = ie::core->GetGame()->GetMap(areRef, true);
	if (!m || !m->GetTileMap()) return false;
	viewKnown = false; // the scene places its camera for a new area
	if (!ShowMap(m)) return false;
	// the game starts paused (GameControl's DF_FREEZE_SCRIPTS). In a real game the loading
	// screen unpauses it as it closes; an area opened on its own has none.
	ie::core->SetPause(ie::PauseState::Off, PF_QUIET);
	return true;
}

// draw this Map: its tiles, creatures, animations and fog (load_are, and when GemRB's
// current area changes under the party: Map::MoveToNewArea)
bool IEArea::ShowMap(ie::Map* m)
{
	map = m;
	areName = String(m->GetScriptRef().c_str()).to_lower();
	const bool layered = ie::core->HasFeature(ie::GFFlags::LAYERED_WATER_TILES);
	if (!BuildTiles(layered)) {
		map = nullptr;
		return false;
	}
	lastGameUpdate = ie::GetMilliseconds();
	video->AttachMap(get_canvas_item());
	ie::GameControl::DebugFlags = showFog ? ie::GameControl::DebugFlags & ~ie::DEBUG_SHOW_FOG_ALL : ie::GameControl::DebugFlags | ie::DEBUG_SHOW_FOG_ALL;
	SyncActors();
	DrawWallDebug();
	DrawObjectDebug();
	fogDirty = true;
	map->UpdateFog();
	UpdateFogMesh();
	set_process(true);
	return true;
}

bool IEArea::load_area(const Ref<IEResources>& res, const String& wed_resref, bool)
{
	// GemRB has no WED-only area: the ARE of the same name brings it (the water layering
	// comes from the game's features, as in GemRB)
	return load_are(res, wed_resref);
}

void IEArea::Clear()
{
	RenderingServer* rs = RenderingServer::get_singleton();
	if (video) video->ClearMap();
	for (ObjectID id : ownViews) {
		if (auto* a = Object::cast_to<IEActor>(ObjectDB::get_instance(id))) a->queue_free();
	}
	ownViews.clear();
	actorViews.clear();
	cells.clear();
	clocks.clear();
	atlasIndex.clear();
	atlasPx.clear();
	palPx.clear();
	atlasTiles = 0;
	fogMesh.Clear();
	fogShownExplored.clear();
	fogShownVisible.clear();
	if (fogItem.is_valid() && rs) rs->canvas_item_clear(fogItem);
	map = nullptr;
	areName = String();
}

// one tile frame into the atlas, once: GemRB's TIS importer names the tileset and tile
int IEArea::AtlasIndex(const ie::Sprite& tile)
{
	const auto key = std::make_pair(tile.source.Key(), tile.frame);
	auto found = atlasIndex.find(key);
	if (found != atlasIndex.end()) return found->second;

	ie::Image im;
	if (tile.frame != ie::TISImporter::BadTileIndex) {
		auto [tis, isNew] = openTis.try_emplace(tile.source.Key());
		if (isNew && !tis->second.Open(resources->manager()->Get(tile.source, ie::RES_TIS))) tis->second = ie::TisFile();
		if (tis->second.TileCount()) im = tis->second.GetTile(tile.frame);
	}
	const uint32_t a = atlasTiles++;
	atlasIndex[key] = uint16_t(a);
	const size_t row = a / kAtlasCols, col = a % kAtlasCols;
	const size_t atlasW = size_t(kAtlasCols) * 64;
	const size_t needRows = (row + 1) * 64;
	if (atlasPx.size() < needRows * atlasW) atlasPx.resize(needRows * atlasW, 0);
	const bool ok = im.paletted && im.pixels.size() >= 64 * 64 && im.palette;
	for (int y = 0; y < 64 && ok; ++y) {
		std::memcpy(&atlasPx[(row * 64 + y) * atlasW + col * 64], &im.pixels[size_t(y) * 64], 64);
	}
	// GemRB's bad tile (a WED naming tiles past the TIS) is blank: black, index 0
	for (int i = 0; i < 256; ++i) {
		ie::Color c = ok ? (*im.palette)[size_t(i)] : ie::Color(0, 0, 0, 255);
		const bool keyed = ok && im.hasColorKey && i == im.colorKey;
		palPx.push_back(c.r);
		palPx.push_back(c.g);
		palPx.push_back(c.b);
		palPx.push_back(keyed ? 0 : 255);
	}
	return int(a);
}

// GemRB WEDImporter's overlays, as the Map's TileMap holds them
bool IEArea::BuildTiles(bool layered)
{
	const ie::TileMap* tm = map->GetTileMap();
	const auto& overlays = tm->GetOverlays();
	if (overlays.empty() || !overlays[0]) return false;
	const ie::TileOverlay& base = *overlays[0];
	width = base.size.w;
	height = base.size.h;
	overlayClock.assign(8, -1);
	overlayFrames.assign(8, {});

	cells.resize(base.tiles.size());
	for (size_t i = 0; i < base.tiles.size(); ++i) {
		const ie::Tile& tile = base.tiles[i];
		Cell& c = cells[i];
		const ie::Animation* primary = tile.GetAnimation(0);
		const ie::Animation* secondary = tile.GetAnimation(1);
		if (primary) {
			for (ie::Animation::index_t f = 0; f < primary->GetFrameCount(); ++f) {
				if (auto s = primary->GetFrame(f)) c.frames.push_back(uint16_t(AtlasIndex(*s)));
			}
		}
		if (c.frames.empty()) c.frames.push_back(0);
		if (secondary && secondary->GetFrameCount()) {
			if (auto s = secondary->GetFrame(0)) c.secondary = AtlasIndex(*s);
		}
		c.om = tile.om;
		c.tileIndex = tile.tileIndex;
		if (c.frames.size() > 1) c.clock = ClockFor(uint32_t(c.frames.size()), primary->fps);
	}
	// additional overlays (water, lava...): GemRB draws only their first tile
	int usedOverlays = 0;
	for (const Cell& c : cells) usedOverlays |= c.om;
	for (size_t z = 1; z < overlays.size() && z < 8; ++z) {
		if (!(usedOverlays & (1 << z)) || !overlays[z] || overlays[z]->tiles.empty()) continue;
		const ie::Animation* anim = overlays[z]->tiles[0].GetAnimation(0);
		if (!anim) continue;
		for (ie::Animation::index_t f = 0; f < anim->GetFrameCount(); ++f) {
			if (auto s = anim->GetFrame(f)) overlayFrames[z].push_back(uint16_t(AtlasIndex(*s)));
		}
		if (overlayFrames[z].size() > 1) overlayClock[z] = ClockFor(uint32_t(overlayFrames[z].size()), anim->fps);
	}

	openTis.clear();

	// textures
	const int atlasRows = int((atlasTiles + kAtlasCols - 1) / kAtlasCols);
	atlasPx.resize(size_t(atlasRows) * 64 * kAtlasCols * 64, 0);
	PackedByteArray a;
	a.resize(int64_t(atlasPx.size()));
	std::memcpy(a.ptrw(), atlasPx.data(), atlasPx.size());
	atlasTex = ImageTexture::create_from_image(Image::create_from_data(kAtlasCols * 64, atlasRows * 64, false, Image::FORMAT_R8, a));
	PackedByteArray p;
	p.resize(int64_t(palPx.size()));
	std::memcpy(p.ptrw(), palPx.data(), palPx.size());
	paletteTex = ImageTexture::create_from_image(Image::create_from_data(256, int(atlasTiles), false, Image::FORMAT_RGBA8, p));
	atlasPx.clear();
	atlasPx.shrink_to_fit();
	palPx.clear();
	palPx.shrink_to_fit();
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
	material->set_shader_parameter("layered", layered);
	material->set_shader_parameter("area_px", Vector2(width * 64, height * 64));
	RenderingServer* rs = RenderingServer::get_singleton();
	if (!tileItem.is_valid()) {
		tileItem = rs->canvas_item_create();
		rs->canvas_item_set_parent(tileItem, get_canvas_item());
		rs->canvas_item_set_draw_behind_parent(tileItem, true);
	}
	rs->canvas_item_clear(tileItem);
	rs->canvas_item_set_material(tileItem, material->get_rid());
	rs->canvas_item_add_rect(tileItem, Rect2(0, 0, width * 64, height * 64), Color(1, 1, 1));
	tileTint = Color(1, 1, 1);
	tileGrey = 0;
	dirty = true;
	UploadCells();
	return true;
}

void IEArea::WriteCell(int i)
{
	const Cell& c = cells[size_t(i)];
	const AnimClock* clk = c.clock >= 0 ? &clocks[size_t(c.clock)] : nullptr;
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
		if (overlayFrames[size_t(z)].empty()) {
			ov.set(z, -1);
		} else {
			int clk = overlayClock[size_t(z)];
			ov.set(z, overlayFrames[size_t(z)][clk >= 0 ? clocks[size_t(clk)].frameIdx % overlayFrames[size_t(z)].size() : 0]);
		}
	}
	material->set_shader_parameter("ov_tile", ov);
	if (dirty) {
		cellTex->update(cellImage);
		dirty = false;
	}
}

// Door::ToggleTiles changes the Map's tile states; show what it set
void IEArea::SyncTileStates()
{
	const auto& overlays = map->GetTileMap()->GetOverlays();
	if (overlays.empty() || !overlays[0]) return;
	const auto& tiles = overlays[0]->tiles;
	const size_t n = std::min(tiles.size(), cells.size());
	for (size_t i = 0; i < n; ++i) {
		if (cells[i].tileIndex == tiles[i].tileIndex) continue;
		cells[i].tileIndex = tiles[i].tileIndex;
		WriteCell(int(i));
		dirty = true;
	}
}

// ---- the game tick ----

// GemRB GlobalTimer::Update, one game update: the fog, effects and projectiles of the
// current area, the game time, then every area's scripts and movement
// tests run the game faster than GemRB's updates a second
void IEArea::set_ticks_per_second(int tps)
{
	ticksPerSecond = std::max(1, tps);
	ie::core->updateInterval = ie::tick_t(1000 / ticksPerSecond);
}

// GemRB SDLVideoDriver: the mouse leaving the window (an option, off by default) and the
// window's close button, which asks first and quits the second time
void IEArea::_notification(int what)
{
	if (Engine::get_singleton()->is_editor_hint() || !ie::core) return;
	switch (what) {
		case NOTIFICATION_READY:
			get_tree()->set_auto_accept_quit(false);
			break;
		case NOTIFICATION_WM_MOUSE_EXIT:
			if (ie::core->config.GUIEnhancements & 8) ie::core->DisableGameControl(true);
			break;
		case NOTIFICATION_WM_MOUSE_ENTER:
			if (ie::core->config.GUIEnhancements & 8) ie::core->DisableGameControl(false);
			break;
		case NOTIFICATION_WM_CLOSE_REQUEST:
			if (ie::core->winmgr && is_processing()) {
				ie::core->AskAndExit();
			} else {
				get_tree()->quit();
			}
			break;
		default:
			break;
	}
}

void IEArea::_process(double)
{
	RecordFrame();
	HandleQuitFlags();
	ie::core->UpdateAudio();
	FollowGameArea();
	if (!map || cells.empty()) {
		GUIFrame();
		return;
	}
	const uint64_t now = Time::get_singleton()->get_ticks_msec();

	// GemRB Interface::Main: a game update every 1000 / ticksPerSec ms; lastGameUpdate is
	// set to now, so a late frame does not catch up
	// GemRB Interface::Main: the GUI's events and the hardcoded GUI behaviour (dialogs,
	// containers) come before the game update
	if (ie::GameControl* gc = ie::core->GetGameControl()) {
		if (ie::core->EventFlag) ie::core->HandleEvents();
		ie::core->HandleGUIBehaviour(gc);
	}
	// read just before the update: the global timer measures from its own reading
	const uint64_t updateTime = ie::GetMilliseconds();
	if (updateTime - lastGameUpdate >= ie::core->GetUpdateInterval()) {
		// keep the beat: the next update is due an interval after this one was, not after this
		// frame. More than one interval late, the lost time is dropped, as GemRB does.
		const uint64_t interval = ie::core->GetUpdateInterval();
		lastGameUpdate = updateTime - lastGameUpdate < 2 * interval ? lastGameUpdate + interval : updateTime;
		ie::core->updateDue = lastGameUpdate;
		ie::core->GameLoop();
		ie::core->updateDue = 0;
		ie::GlobalColorCycle.AdvanceTime(updateTime);
		FollowGameArea(); // the update may have unloaded the area on screen
		if (!map || cells.empty()) return;
	}
	if (std::getenv("GEMRB_MOUSE_DEBUG")) {
		static int last = -1;
		const int n = int(ie::core->GetGame()->selected.size());
		if (n != last) UtilityFunctions::print("[selection] ", n, " at tick ", int64_t(ie::core->GetGame()->GameTime));
		last = n;
	}
	SyncGameView();
	// GemRB's frame: WindowManager::DrawWindows walks the windows (GameControl::WillDraw picks
	// the cursor for the spot under the mouse, which a click then acts on). The pixels it would
	// draw come from IEArea for the map; the rest waits for the GUI stage (GodotVideo).
	ie::core->UpdateTimers(ie::GetMilliseconds()); // GemRB Interface::GameLoop
	if (ie::core->winmgr) {
		ie::core->winmgr->DrawWindows();
		FollowGameView(); // what was just drawn was drawn for the game's view
		ie::VideoDriver->SwapBuffers(0); // GemRB Interface::GameLoop
	}
	if (std::getenv("GEMRB_MOUSE_DEBUG") && ie::core->GetGameControl()) {
		static int lastSeen = -99;
		const int cur = ie::core->GetGameControl()->GetLastCursor();
		if (cur != lastSeen) UtilityFunctions::print("[cursor] ", cur, " frame ", int64_t(Engine::get_singleton()->get_process_frames()));
		lastSeen = cur;
	}
	SyncActors();
	SyncTileStates();
	UpdateTileTint();
	FollowActors();
	UpdateFogMesh();
	DrawObjectDebug();

	std::vector<bool> changed(clocks.size(), false);
	bool any = false;
	const bool frozen = ie::core->IsFreezed();
	for (size_t i = 0; i < clocks.size(); ++i) {
		changed[i] = clocks[i].Advance(now, frozen);
		any = any || changed[i];
	}
	for (int i = 0; any && i < int(cells.size()); ++i) {
		if (cells[size_t(i)].clock >= 0 && changed[size_t(cells[size_t(i)].clock)]) {
			WriteCell(i);
			dirty = true;
		}
	}
	if (any || dirty) UploadCells();
}

// ---- creatures ----

IEActor* IEArea::ViewFor(ie::Actor* actor)
{
	auto found = actorViews.find(actor);
	if (found != actorViews.end()) {
		if (auto* v = Object::cast_to<IEActor>(ObjectDB::get_instance(found->second))) return v;
	}
	IEActor* view = memnew(IEActor);
	view->Bind(resources, actor);
	add_child(view);
	view->SetAreaDriven(true);
	actorViews[actor] = ObjectID(view->get_instance_id());
	ownViews.push_back(ObjectID(view->get_instance_id()));
	return view;
}

// every creature of the Map has a view; views of creatures that left are hidden
// GemRB changes its current area when the party travels (Map::MoveToNewArea moves the
// actors, Game::UpdateScripts makes their area current): the view follows. Creatures this
// node made for the old area go with it; views of creatures that travelled are kept.
void IEArea::FollowGameArea()
{
	ie::Game* game = ie::core->GetGame();
	ie::Map* cur = game ? game->GetCurrentArea() : nullptr;
	if (!cur || cur == map || !cur->GetTileMap()) return;
	std::vector<std::pair<decltype(actorViews)::key_type, ObjectID>> kept;
	// the old area and its creatures may be gone already (Game::DelMap): ask the new one
	for (ie::Actor* actor : cur->GetAllActors()) {
		auto found = actorViews.find(actor);
		if (found != actorViews.end() && std::find(ownViews.begin(), ownViews.end(), found->second) == ownViews.end()) {
			kept.emplace_back(actor, found->second);
		}
	}
	const String from = areName;
	Clear();
	for (const auto& [actor, id] : kept) actorViews[actor] = id;
	const bool shown = ShowMap(cur);
	lastGameUpdate = ie::GetMilliseconds();
	ie::core->timer.RestartFrom(lastGameUpdate);
	if (!shown) return;
	for (const auto& [actor, id] : kept) {
		if (auto* view = Object::cast_to<IEActor>(ObjectDB::get_instance(id))) {
			view->set_visible(true);
			view->SyncPosition();
		}
	}
	emit_signal("area_changed", from, areName);
	// the game has placed its view for the new area (GameControl::ChangeMap, a script):
	// Godot's camera goes there at the next FollowGameView
	if (ie::core->GetGameControl()) {
		lastView = ie::Point(-32000, -32000);
		lastScale = 0;
		viewKnown = true;
	}
}

void IEArea::SyncActors()
{
	if (!map) return;
	const auto& actors = map->GetAllActors();
	for (ie::Actor* actor : actors) ViewFor(actor);
	for (auto it = actorViews.begin(); it != actorViews.end();) {
		auto* view = Object::cast_to<IEActor>(ObjectDB::get_instance(it->second));
		const bool here = std::find(actors.begin(), actors.end(), it->first) != actors.end();
		if (!view) {
			it = actorViews.erase(it);
			continue;
		}
		if (!here) {
			view->set_visible(false);
			auto own = std::find(ownViews.begin(), ownViews.end(), it->second);
			if (own != ownViews.end()) { // the creature may be deleted and its address used again
				view->queue_free();
				ownViews.erase(own);
				it = actorViews.erase(it);
				continue;
			}
		}
		++it;
	}
}

bool IEArea::add_actor(Node* node, const Vector2i& pos, bool adjust)
{
	auto* view = Object::cast_to<IEActor>(node);
	if (!view || !map || !view->GetActor()) return false;
	ie::Actor* actor = view->GetActor();
	// GemRB MoveBetweenAreasCore: the area takes the creature, then it is placed (adjust:
	// on the nearest free spot, as a jump does)
	map->AddActor(actor, true);
	actor->SetPosition(ie::Point(pos.x, pos.y), adjust);
	actorViews[actor] = ObjectID(view->get_instance_id());
	if (view->get_parent() != this) {
		if (view->get_parent()) view->get_parent()->remove_child(view);
		add_child(view);
	}
	view->SyncPosition();
	view->SetAreaDriven(true);
	return true;
}

void IEArea::remove_actor(Node* node)
{
	auto* view = Object::cast_to<IEActor>(node);
	if (!view || !map || !view->GetActor()) return;
	map->RemoveActor(view->GetActor());
	actorViews.erase(view->GetActor());
	view->SetAreaDriven(false);
}

void IEArea::join_party(Node* node)
{
	auto* view = Object::cast_to<IEActor>(node);
	if (!view || !view->GetActor()) return;
	// as the JoinParty() script action does: the creature turns PC (EA_PC, its party
	// scripts and dialogs), then Game::JoinParty adds and selects it. A creature that is not
	// EA_PC loses its selection on the next tick (Actor::UpdateActorState)
	ie::GameScript::JoinParty(view->GetActor(), ie::GenerateAction("JoinParty()"));
	if (!view->GetActor()->InParty) {
		ie::core->GetGame()->JoinParty(view->GetActor(), JP_JOIN); // the action needs the current area
	}
	// the action joins unselected; the viewer selects the whole party, as a new game starts
	ie::core->GetGame()->SelectActor(view->GetActor(), true, SELECT_NORMAL);
	if (std::getenv("GEMRB_MOUSE_DEBUG")) {
		const ie::Actor* a = view->GetActor();
		UtilityFunctions::print("[join] in party ", int(a->InParty), " selected ", a->IsSelected(), " valid ",
			a->ValidTarget(GA_SELECT | GA_NO_DEAD), " immobile ", a->Immobile(), " unselectable ", int(a->UnselectableTimer),
			" state ", int64_t(a->Modified[IE_STATE_ID]), " game selected ", int(ie::core->GetGame()->selected.size()));
	}
	if (map) map->UpdateFog();
	UpdateFogMesh();
}

Array IEArea::get_area_actors() const
{
	Array out;
	if (!map) return out;
	for (const ie::Actor* actor : map->GetAllActors()) {
		auto found = actorViews.find(actor);
		if (found == actorViews.end()) continue;
		if (Object* o = ObjectDB::get_instance(found->second)) out.push_back(o);
	}
	return out;
}

// The creatures are drawn by GemRB's Map::DrawMap (GodotVideo's map layers); their views
// only follow them, for tools that ask where a creature is
void IEArea::FollowActors()
{
	for (const ie::Actor* actor : map->GetAllActors()) {
		auto found = actorViews.find(actor);
		if (found == actorViews.end()) continue;
		if (auto* view = Object::cast_to<IEActor>(ObjectDB::get_instance(found->second))) view->SyncPosition();
	}
}

// ---- doors ----

PackedStringArray IEArea::get_door_names() const
{
	PackedStringArray out;
	if (!map) return out;
	const ie::TileMap* tm = map->GetTileMap();
	for (size_t i = 0; i < tm->GetDoorCount(); ++i) out.push_back(String(tm->GetDoor(i)->ID.c_str()));
	return out;
}

bool IEArea::set_door_open(const String& name, bool open)
{
	if (!map) return false;
	const ie::ResRef ref(Std(name));
	const ie::TileMap* tm = map->GetTileMap();
	for (size_t i = 0; i < tm->GetDoorCount(); ++i) {
		ie::Door* d = tm->GetDoor(i);
		if (d->ID != ref) continue;
		d->SetDoorOpen(open, true, 0);
		SyncTileStates();
		UploadCells();
		return bool(d->IsOpen()) == open; // a closing door creatures block stays open
	}
	return false;
}

bool IEArea::is_door_open(const String& name) const
{
	if (!map) return false;
	const ie::ResRef ref(Std(name));
	const ie::TileMap* tm = map->GetTileMap();
	for (size_t i = 0; i < tm->GetDoorCount(); ++i) {
		if (tm->GetDoor(i)->ID == ref) return tm->GetDoor(i)->IsOpen() != 0;
	}
	return false;
}

String IEArea::get_door_at(const Vector2i& pos) const
{
	if (!map) return String();
	const ie::Door* d = map->GetTileMap()->GetDoor(ie::Point(pos.x, pos.y));
	return d ? String(d->ID.c_str()) : String();
}

Array IEArea::get_doors() const
{
	Array out;
	if (!map) return out;
	const ie::TileMap* tm = map->GetTileMap();
	for (size_t i = 0; i < tm->GetDoorCount(); ++i) {
		const ie::Door* d = tm->GetDoor(i);
		Dictionary e;
		e["name"] = String(d->ID.c_str());
		e["script_name"] = String(d->GetScriptName().c_str());
		e["open"] = d->IsOpen() != 0;
		e["pos"] = Vector2i(d->Pos.x, d->Pos.y);
		e["secret"] = (d->Flags & DOOR_SECRET) != 0;
		e["locked"] = (d->Flags & DOOR_LOCKED) != 0;
		out.push_back(e);
	}
	return out;
}

// a point inside a polygon to click on: the box's centre if inside, else the first inside
// point of a coarse scan of the box
static Vector2i inside_point(const ie::Gem_Polygon* poly, const ie::Point& fallback)
{
	if (!poly) return Vector2i(fallback.x, fallback.y);
	const ie::Region& b = poly->BBox;
	const ie::Point c(b.x + b.w / 2, b.y + b.h / 2);
	if (poly->PointIn(c)) return Vector2i(c.x, c.y);
	for (int y = b.y + 2; y < b.y + b.h; y += 4) {
		for (int x = b.x + 2; x < b.x + b.w; x += 4) {
			if (poly->PointIn(ie::Point(x, y))) return Vector2i(x, y);
		}
	}
	return Vector2i(fallback.x, fallback.y);
}

Array IEArea::get_containers() const
{
	Array out;
	if (!map) return out;
	const ie::TileMap* tm = map->GetTileMap();
	for (size_t i = 0; i < tm->GetContainerCount(); ++i) {
		const ie::Container* ct = tm->GetContainer(i);
		Dictionary e;
		e["script_name"] = String(ct->GetScriptName().c_str());
		e["pos"] = Vector2i(ct->Pos.x, ct->Pos.y);
		e["click"] = inside_point(ct->outline.get(), ct->Pos);
		e["items"] = int64_t(ct->inventory.GetSlotCount());
		e["flags"] = int64_t(ct->Flags);
		e["trapped"] = ct->Trapped != 0;
		e["detected"] = bool(ct->TrapDetected);
		e["pile"] = ct->containerType == IE_CONTAINER_PILE;
		out.push_back(e);
	}
	return out;
}

// Interface's CurrentContainer once an actor has reached and opened it (UseContainer);
// GemRB's GUI opens its container window from this (Interface::HandleGUIBehaviour)
int IEArea::open_window(const String& pack, int id, int position)
{
	if (!ie::core->winmgr) return -1;
	ie::Window* win = ie::core->winmgr->LoadWindow(ie::ScriptingId(id), ie::ScriptingGroup_t(Std(pack)), ie::Window::WindowPosition(position));
	if (!win) return -1;
	win->SetVisible(true);
	win->Focus();
	const ie::Region f = win->Frame();
	UtilityFunctions::print("window ", pack, ":", id, " at ", f.x, ",", f.y, " ", f.w, "x", f.h, " visible ", win->IsVisible());
	return 1;
}

// for tests: runs a GemRB script action (GiveItemCreate...) as party member slot (1-6),
// like GemRB.ExecuteString; the action is queued and runs on the next script round
static const ie::Window* WindowNamed(const String& pack, int id)
{
	return ie::GetWindow(ie::ScriptingId(id), ie::ScriptingGroup_t(Std(pack)));
}

// GemRB Interface::Init's first script: Start.OnLoad, the main menu. The default game the
// viewer loaded at start goes first (GemRB has none until one is started or loaded).
bool IEArea::start_menu(const Ref<IEResources>& res)
{
	if (res.is_null() || !res->game_data()) return false;
	DropGameViews();
	ie::core->QuitGame(0);
	resources = res;
	StartScreen(this);
	// GemRB's Interface::Init makes its display with the saved setting
	if (ie::core->GetDictionary().Get("Full Screen", 0)) video->SetFullscreenMode(true);
	ie::core->SetNextScript("Start");
	return true;
}

// for tests: the middle of a window's control on the screen, or (-1, -1)
Vector2 IEArea::get_control_position(const String& pack, int window, int control) const
{
	const ie::Window* win = WindowNamed(pack, window);
	const ie::Control* ctrl = win ? ie::GetControl(ie::ScriptingId(control), win) : nullptr;
	if (!ctrl || !ctrl->IsVisible()) return Vector2(-1, -1);
	const ie::Region r = ctrl->ConvertRegionToScreen(ie::Region(ie::Point(), ctrl->Dimensions()));
	return Vector2(r.x + r.w / 2, r.y + r.h / 2);
}

// for tests: the open windows, front to back, and what their controls show
PackedStringArray IEArea::describe_windows() const
{
	static const char* states[] = { "", " pressed", " selected", " disabled", " locked", " fakedisabled", " fakepressed", " lockedpressed" };
	PackedStringArray out;
	if (!ie::core->winmgr) return out;
	for (const ie::Window* win : ie::core->winmgr->OpenWindows()) {
		if (!win->IsVisible()) continue;
		const ie::ViewScriptingRef* ref = win->GetScriptingRef();
		const ie::Region f = win->Frame();
		out.push_back(vformat("window %s:%d at %d,%d %dx%d", ref ? String(ref->ScriptingGroup().c_str()) : String("?"), ref ? int64_t(ref->Id) : -1, f.x, f.y, f.w, f.h));
		if (!ref || out.size() > 1) continue; // the front window in full, the others by name
		for (int id = 0; id < 130; ++id) {
			for (const ie::ScriptingId base : { ie::ScriptingId(0), ie::ScriptingId(0x10000000), ie::ScriptingId(0x0fff0000) }) {
				const ie::Control* ctrl = ie::GetControl(base + id, win);
				if (!ctrl || !ctrl->IsVisible()) continue;
				const auto* button = dynamic_cast<const ie::Button*>(ctrl);
				String text = String::utf8(ie::MBStringFromString(ctrl->QueryText()).c_str()).replace("\n", " / ");
				if (text.length() > 900) text = text.substr(0, 900) + "...";
				out.push_back(vformat("  %s%d%s '%s'", base ? "label " : "", id, button ? (button->IsDisabled() ? " disabled" : states[int(button->GetState())]) : "", text));
			}
		}
	}
	return out;
}

// for tests: the whole screen and area as text, printed the same way by the original GemRB
namespace ie {
static unsigned DescribedFrames = 0;
static const char* const DescribedPacks[] = { "GAMEWIN", "START", "DEMOEND", "GUICG", "GUIW", "GUIWORLD", "GUIINV", "GUIREC", "GUIMG", "GUIPR", "GUIJRNL", "GUIMAP", "GUIWMAP", "GUIOPT", "GUISAVE", "GUILOAD", "GUISTORE", "GUISTOR", "GUIID", "GUICHAP", "GUIMOVIE", "GUICONN", "GUISP", "GUIMP", "GUILSCR", "GUIBROWS", "GUISPL", "GUIERR", "GUISONGS", "GUICORE", "GUIKEYS", "GUIW08", "GUIW10", "WIN", "HIDDEN" };
#include "../../tools/original/describe.inc"
}

String IEArea::describe_screen() const
{
	ie::DescribedFrames = unsigned(Engine::get_singleton()->get_process_frames());
	return String::utf8(ie::DescribeScreen().c_str());
}

String IEArea::get_engine_state(const String& store) const
{
	const ie::Game* game = ie::core ? ie::core->GetGame() : nullptr;
	if (!game) return "no game";
	String maps;
	for (size_t i = 0; i < game->GetLoadedMapCount(); ++i) maps += String(i ? "," : "") + game->GetMap((unsigned int) (i))->GetScriptRef().c_str();
	const ie::Color fade = ie::core->GetWindowManager()->FadeColor;
	String out = vformat("areas %s fade %d,%d,%d,%d", maps, fade.r, fade.g, fade.b, fade.a);
	if (video) out += vformat(" covered %d%%", int(video->Veil() * 100 + 0.5f));
	// what decides whether the map takes clicks
	if (const ie::GameControl* gc = ie::core->GetGameControl()) {
		const ie::Window* win = ie::core->GetWindowManager()->GetGameWindow();
		const ie::Window* focus = ie::core->GetWindowManager()->GetFocusWindow();
		out += vformat(" map flags %x dialog %x window %x%s%s", int64_t(gc->Flags()), int64_t(gc->GetDialogueFlags()), int64_t(win ? win->Flags() : 0),
			win && win == focus ? " focused" : "", ie::core->IsFreezed() ? " frozen" : "");
	}
	if (ie::core->InCutSceneMode()) {
		out += " cutscene";
		// who still has something to do: the action's number in action.ids
		if (const ie::Map* area = game->GetCurrentArea()) {
			for (const ie::Actor* actor : area->GetAllActors()) {
				if (const auto act = actor->GetCurrentAction()) out += vformat(" %s:%d", String(actor->GetScriptName().c_str()), int64_t(act->actionID));
			}
		}
	}
	if (!store.is_empty()) {
		const ie::Store* s = ie::core->gamedata->GetStore(ie::ResRef(Std(store)));
		out += s ? vformat(" store %s holds %d kinds", store, s->GetRealStockSize()) : String(" no such store");
	}
	return out;
}

void IEArea::heal_party()
{
	ie::Game* game = ie::core ? ie::core->GetGame() : nullptr;
	for (int i = 0; game && i < game->GetPartySize(false); ++i) game->GetPC(i, false)->Heal(0);
}

PackedStringArray IEArea::get_selected_names() const
{
	PackedStringArray out;
	if (const ie::Game* game = ie::core->GetGame()) {
		for (const ie::Actor* actor : game->selected) out.push_back(String(actor->GetScriptName().c_str()));
	}
	return out;
}

void IEArea::run_gui_function(const String& module, const String& function)
{
	ie::core->GetGUIScriptEngine()->RunFunction(Std(module).c_str(), Std(function).c_str());
}

// for tests: a creature by its script name, or by the name it shows (the last one listed)
static ie::Actor* FindByName(ie::Map* map, const String& name)
{
	if (!map) return nullptr;
	ie::Actor* actor = map->GetActor(ie::ieVariable(Std(name)), 0);
	int i = actor ? 0 : map->GetActorCount(true);
	while (i--) {
		ie::Actor* other = map->GetActor(i, true);
		if (other->GetShortName() == ie::StringFromUtf8(Std(name))) actor = other;
	}
	return actor;
}

String IEArea::describe_actor(const String& name) const
{
	const ie::Actor* actor = FindByName(map, name);
	if (!actor) return "no such creature";
	std::string scripts;
	for (const auto& script : actor->Scripts) {
		if (script) scripts += std::string(script->GetName().c_str()) + ": " + script->DescribeMatches() + "\n";
	}
	const ie::GameControl* gc = ie::core->GetGameControl();
	const ie::Point mouse = gc ? gc->GameMousePos() : ie::Point();
	return vformat("at %d,%d tile centre %d,%d circle %d mouse %d,%d\n", actor->Pos.x, actor->Pos.y, actor->SMPos.ToNavmapCenter().x, actor->SMPos.ToNavmapCenter().y, actor->circleSize, mouse.x, mouse.y) +
		vformat("ticks %d script ticks %d idle ticks %d unselectable %d explored %s visible %s invisible %s valid target %s party AI %s\n", actor->Ticks, actor->ScriptTicks, actor->IdleTicks, actor->UnselectableTimer, actor->GetCurrentArea()->IsExplored(actor->Pos), actor->GetCurrentArea()->IsVisible(actor->Pos), actor->IsInvisibleTo(nullptr), actor->ValidTarget(GA_NO_DEAD | GA_NO_UNSCHEDULED | GA_NO_HIDDEN), bool(ie::core->GetGame()->ControlStatus & CS_PARTY_AI)) +
		String::utf8(scripts.c_str()) + String::utf8(actor->dump().c_str());
}

void IEArea::set_script_debug(int modes)
{
	ie::SetLogLevel(modes ? ie::LogLevel::Debug : ie::LogLevel::Message);
	ie::SetDebugMode(ie::DebugMode(modes));
}

int IEArea::evaluate_trigger(const String& trigger, int slot, const String& name)
{
	ie::Game* game = ie::core ? ie::core->GetGame() : nullptr;
	if (!game) return -1;
	ie::Holder<ie::Trigger> parsed = ie::GenerateTrigger(Std(trigger));
	ie::Scriptable* who = game->FindPC(slot);
	if (!name.is_empty()) who = FindByName(map, name);
	return parsed && who ? parsed->Evaluate(who) : -1;
}

bool IEArea::run_action(const String& action, int slot)
{
	if (!ie::core || !ie::core->GetGame()) return false;
	try {
		ie::gs::GemRB::ExecuteString(Std(action).c_str(), slot);
	} catch (const std::exception& e) {
		UtilityFunctions::print("run_action failed: ", e.what());
		return false;
	}
	return true;
}

// for tests: whether GemRB's GameControl is in a dialog, and the message window's text
Dictionary IEArea::get_dialog_state() const
{
	Dictionary d;
	ie::GameControl* gc = ie::core ? ie::core->GetGameControl() : nullptr;
	d["in_dialog"] = gc && gc->InDialog();
	const ie::TextArea* ta = ie::core ? ie::core->GetMessageTextArea() : nullptr;
	PackedStringArray options;
	if (ta) for (const ie::String& s : ta->OptionTexts()) options.push_back(String::utf8(ie::MBStringFromString(s).c_str()));
	d["options"] = options;
	d["message"] = ta ? String::utf8(ie::MBStringFromString(ta->LogText()).c_str()) : String();
	return d;
}

String IEArea::get_open_container() const
{
	ie::Container* ct = ie::core ? ie::core->GetCurrentContainer() : nullptr;
	if (!ct || !ie::core->UseContainer) return String();
	return String(ct->GetScriptName().c_str());
}

Array IEArea::get_regions() const
{
	Array out;
	if (!map) return out;
	const ie::TileMap* tm = map->GetTileMap();
	for (size_t i = 0; i < tm->GetInfoPointCount(); ++i) {
		const ie::InfoPoint* ip = tm->GetInfoPoint(i);
		Dictionary e;
		e["script_name"] = String(ip->GetScriptName().c_str());
		e["type"] = ip->Type == ie::ST_TRAVEL ? "travel" : ip->Type == ie::ST_TRIGGER ? "info" : "trap";
		e["pos"] = Vector2i(ip->Pos.x, ip->Pos.y);
		e["click"] = inside_point(ip->outline.get(), ip->Pos);
		e["destination"] = String(ip->Destination.c_str());
		e["trapped"] = ip->Trapped != 0;
		e["detected"] = bool(ip->TrapDetected);
		e["flags"] = int64_t(ip->Flags);
		// the floating text GemRB shows over an info region when clicked
		e["text_showing"] = ip->overHead.IsDisplaying();
		e["text"] = String(ie::MBStringFromString(ip->overHead.GetText()).c_str());
		out.push_back(e);
	}
	return out;
}

// ---- fog of war ----

// FogRenderer's geometry from the Map's bitmaps, rebuilt only when a bitmap changed
void IEArea::UpdateFogMesh()
{
	if (!map) return;
	RenderingServer* rs = RenderingServer::get_singleton();
	if (!fogItem.is_valid()) {
		fogItem = rs->canvas_item_create();
		rs->canvas_item_set_parent(fogItem, get_canvas_item());
		rs->canvas_item_set_z_index(fogItem, 1); // over every creature and animation
	}
	const ie::Bitmap& explored = map->ExploredBitmap;
	const ie::Bitmap& visible = map->VisibleBitmap;
	const bool same = !fogDirty
		&& std::equal(explored.begin(), explored.end(), fogShownExplored.begin(), fogShownExplored.end())
		&& std::equal(visible.begin(), visible.end(), fogShownVisible.begin(), fogShownVisible.end());
	if (same) return;
	fogDirty = false;
	fogShownExplored.assign(explored.begin(), explored.end());
	fogShownVisible.assign(visible.begin(), visible.end());

	rs->canvas_item_clear(fogItem);
	if (!showFog) return;
	const uint64_t t0 = Time::get_singleton()->get_ticks_usec();
	const int largeFog = ie::core->gamedata->Visibility.Get()->LargeFog;
	ie::BuildFogMesh(&explored, &visible, explored.GetSize(), ie::Size(width * 64, height * 64), largeFog, fogMesh);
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
	// Map::DrawMap then also draws the creatures the fog would hide
	ie::GameControl::DebugFlags = show ? ie::GameControl::DebugFlags & ~ie::DEBUG_SHOW_FOG_ALL : ie::GameControl::DebugFlags | ie::DEBUG_SHOW_FOG_ALL;
	fogDirty = true;
	UpdateFogMesh();
}

void IEArea::explore_all(bool explored)
{
	if (!map) return;
	map->FillExplored(explored);
	fogDirty = true;
	UpdateFogMesh();
}

bool IEArea::is_visible_at(const Vector2i& pos) const
{
	return !map || map->IsVisible(ie::Point(pos.x, pos.y));
}

bool IEArea::is_explored_at(const Vector2i& pos) const
{
	return !map || map->IsExplored(ie::Point(pos.x, pos.y));
}

// ---- debug drawing ----

// GemRB DEBUG_SHOW_WALLS: the WED wall polygons, on their own canvas item above the rest
void IEArea::DrawWallDebug()
{
	RenderingServer* rs = RenderingServer::get_singleton();
	if (!debugItem.is_valid()) {
		debugItem = rs->canvas_item_create();
		rs->canvas_item_set_parent(debugItem, get_canvas_item());
		rs->canvas_item_set_z_index(debugItem, 1);
	}
	rs->canvas_item_clear(debugItem);
	if (!map || !showWalls) return;
	const ie::WallPolygonSet walls = map->WallsInFrontOf(ie::Region(0, 0, width * 64, height * 64), true, nullptr);
	std::vector<const ie::WallPolygon*> drawn;
	for (const auto& wp : walls.first) {
		if (!wp || std::find(drawn.begin(), drawn.end(), wp.get()) != drawn.end()) continue;
		drawn.push_back(wp.get());
		PackedVector2Array pts;
		for (const auto& v : wp->vertices) pts.push_back(Vector2(v.x, v.y));
		if (pts.is_empty()) continue;
		pts.push_back(pts[0]);
		Color col = (wp->wallFlag & WF_DITHER) ? Color(0.6, 0.6, 1.0) : Color(0.2, 0.9, 1.0);
		if (wp->wallFlag & WF_DISABLED) col = Color(0.5, 0.5, 0.5);
		rs->canvas_item_add_polyline(debugItem, pts, PackedColorArray({ col }), 2.0);
		if (wp->wallFlag & WF_BASELINE) {
			rs->canvas_item_add_line(debugItem, Vector2(wp->base0.x, wp->base0.y), Vector2(wp->base1.x, wp->base1.y), Color(1, 1, 0), 2.0);
		}
	}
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
	if (!showObjects || !map) return;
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
	const ie::TileMap* tm = map->GetTileMap();
	for (const auto& ip : tm->GetInfoPoints()) {
		// trap (0), info (1), travel (2) regions
		const Color col = ip->Type == ie::ST_TRAVEL ? Color(0.2, 0.6, 1.0) : (ip->Type == ie::ST_PROXIMITY ? Color(1, 0.2, 0.2) : Color(1, 1, 0.3));
		outline(ip->outline, ip->BBox, col);
	}
	for (const auto& ct : tm->GetContainers()) outline(ct->outline, ct->BBox, Color(0.3, 1.0, 0.3));
	for (size_t i = 0; i < tm->GetDoorCount(); ++i) {
		const ie::Door* d = tm->GetDoor(i);
		if (!d->Visible() && !(d->Flags & DOOR_SECRET)) continue;
		const Color col = (d->Flags & DOOR_SECRET) ? Color(1, 0, 1) : Color(1, 0.6, 0.1);
		outline(d->IsOpen() ? d->OpenTriggerArea() : d->ClosedTriggerArea(), d->IsOpen() ? d->OpenBBox : d->ClosedBBox, col);
	}
}

void IEArea::set_show_objects(bool show)
{
	showObjects = show;
	DrawObjectDebug();
}

void IEArea::set_show_walls(bool show)
{
	showWalls = show;
	DrawWallDebug();
}

// ---- tint, time, pause ----

// GemRB TileOverlay::Draw blits every tile with the global tint (COLOR_MOD), and
// Map::DrawMap asks for SEPIA in dream areas (GREY under time stop)
void IEArea::UpdateTileTint()
{
	if (!material.is_valid() || !map) return;
	ie::Game* game = ie::core->GetGame();
	const ie::Color* gt = game->GetGlobalTint();
	const Color want = gt ? Color(gt->r / 255.0f, gt->g / 255.0f, gt->b / 255.0f) : Color(1, 1, 1);
	int grey = 0;
	if (game->IsTimestopActive()) {
		grey = 1;
	} else if (map->AreaFlags & AF_DREAM) {
		grey = 2;
	}
	if (video && Vector2(video->brightness, video->contrast) != tileGamma) {
		tileGamma = Vector2(video->brightness, video->contrast);
		material->set_shader_parameter("brightness", video->brightness);
		material->set_shader_parameter("contrast", video->contrast);
	}
	if (want == tileTint && grey == tileGrey) return;
	tileTint = want;
	tileGrey = grey;
	material->set_shader_parameter("global_tint", want);
	material->set_shader_parameter("grey_mode", grey);
}

void IEArea::set_tint(const Color& c)
{
	if (material.is_valid()) material->set_shader_parameter("tint", c);
}

void IEArea::set_area_type(int type, int flags)
{
	if (!map) return;
	map->AreaType = ie::MapEnv(type);
	map->AreaFlags = ie::ieDword(flags);
}

void IEArea::set_game_time(int ticks)
{
	ie::core->GetGame()->GameTime = ie::ieDword(ticks);
}

int IEArea::get_game_time() const
{
	if (!ie::core->GetGame()) return 0; // between quitting a game and entering the next
	return int(ie::core->GetGame()->GameTime);
}

void IEArea::set_hour(int hour)
{
	const auto hourSize = ie::core->Time.hour_size;
	ie::core->GetGame()->GameTime = ie::ieDword(((hour % 24) + 24) % 24) * hourSize + hourSize / 2;
}

void IEArea::make_outdoor()
{
	ie::Map* m = ie::core->GetGame() ? ie::core->GetGame()->GetCurrentArea() : nullptr;
	if (m) m->AreaType |= ie::AT_OUTDOOR | ie::AT_WEATHER;
}

int IEArea::get_hour() const
{
	if (!ie::core->GetGame()) return 0; // between quitting a game and entering the next
	return int(ie::core->Time.GetHour(ie::core->GetGame()->GameTime));
}

int IEArea::get_game_ticks() const
{
	if (!ie::core->GetGame()) return 0; // between quitting a game and entering the next
	return map ? int(ie::core->GetGame()->Ticks) : 0;
}

void IEArea::set_paused(bool p)
{
	if (ie::core->GetGameControl()) ie::core->SetPause(p ? ie::PauseState::On : ie::PauseState::Off, PF_QUIET);
}

bool IEArea::is_paused() const
{
	return ie::core->GetGameControl() && (ie::core->GetGameControl()->GetDialogueFlags() & DF_FREEZE_SCRIPTS);
}

// ---- queries ----

int IEArea::get_search_flags(const Vector2i& pos) const
{
	return map ? int(map->GetBlocked(ie::Point(pos.x, pos.y))) : 0;
}

int IEArea::get_material(const Vector2i& pos) const
{
	return map ? int(map->tileProps.QueryMaterial(ie::SearchmapPoint(ie::Point(pos.x, pos.y)))) : 0;
}

Color IEArea::get_lighting(const Vector2i& pos) const
{
	return map ? ToGodot(map->GetLighting(ie::Point(pos.x, pos.y))) : Color(1, 1, 1, 1);
}

Dictionary IEArea::get_are_info() const
{
	Dictionary d;
	if (!map) return d;
	const ie::TileMap* tm = map->GetTileMap();
	d["wed"] = String(map->WEDResRef.c_str());
	d["area_type"] = int(map->AreaType);
	d["area_flags"] = int(map->AreaFlags);
	d["actors"] = int(map->GetActorCount(true));
	d["animations"] = int(map->GetAnimationCount());
	d["doors"] = int(tm->GetDoorCount());
	d["containers"] = int(tm->GetContainerCount());
	d["regions"] = int(tm->GetInfoPointCount());
	d["entrances"] = int(map->GetEntranceCount());
	return d;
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
	ClassDB::bind_method(D_METHOD("get_containers"), &IEArea::get_containers);
	ClassDB::bind_method(D_METHOD("get_regions"), &IEArea::get_regions);
	ADD_SIGNAL(MethodInfo("game_reset"));
	ClassDB::bind_method(D_METHOD("get_protagonist_position"), &IEArea::get_protagonist_position);
	ClassDB::bind_method(D_METHOD("get_pc_stat", "slot", "stat", "base"), &IEArea::get_pc_stat);
	ClassDB::bind_method(D_METHOD("set_pc_stat", "slot", "stat", "value"), &IEArea::set_pc_stat);
	ClassDB::bind_method(D_METHOD("get_pc_effects", "slot"), &IEArea::get_pc_effects);
	ClassDB::bind_method(D_METHOD("get_pc_items", "slot"), &IEArea::get_pc_items);
	ClassDB::bind_method(D_METHOD("get_tlk_string", "strref", "flags"), &IEArea::get_tlk_string);
	ClassDB::bind_method(D_METHOD("apply_pc_effect", "slot", "effect", "param1", "param2", "timing", "duration"), &IEArea::apply_pc_effect);
	ADD_SIGNAL(MethodInfo("area_changed", PropertyInfo(Variant::STRING, "from"), PropertyInfo(Variant::STRING, "to")));
	ClassDB::bind_method(D_METHOD("get_open_container"), &IEArea::get_open_container);
	ClassDB::bind_method(D_METHOD("open_window", "pack", "id", "position"), &IEArea::open_window);
	ClassDB::bind_method(D_METHOD("start_menu", "resources"), &IEArea::start_menu);
	ClassDB::bind_method(D_METHOD("get_control_position", "pack", "window", "control"), &IEArea::get_control_position);
	ClassDB::bind_method(D_METHOD("describe_screen"), &IEArea::describe_screen);
	ClassDB::bind_method(D_METHOD("describe_windows"), &IEArea::describe_windows);
	ClassDB::bind_method(D_METHOD("get_engine_state", "store"), &IEArea::get_engine_state);
	ClassDB::bind_method(D_METHOD("run_gui_function", "module", "function"), &IEArea::run_gui_function);
	ClassDB::bind_method(D_METHOD("heal_party"), &IEArea::heal_party);
	ClassDB::bind_method(D_METHOD("get_selected_names"), &IEArea::get_selected_names);
	ClassDB::bind_method(D_METHOD("describe_actor", "name"), &IEArea::describe_actor);
	ClassDB::bind_method(D_METHOD("set_script_debug", "modes"), &IEArea::set_script_debug);
	ClassDB::bind_method(D_METHOD("evaluate_trigger", "trigger", "slot", "name"), &IEArea::evaluate_trigger, DEFVAL(String()));
	ClassDB::bind_method(D_METHOD("run_action", "action", "slot"), &IEArea::run_action);
	ClassDB::bind_method(D_METHOD("get_dialog_state"), &IEArea::get_dialog_state);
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
	ClassDB::bind_method(D_METHOD("gemrb_mouse", "event"), &IEArea::gemrb_mouse);
	ClassDB::bind_method(D_METHOD("gemrb_text", "text"), &IEArea::gemrb_text);
	ClassDB::bind_method(D_METHOD("gemrb_key", "key", "mod", "part"), &IEArea::gemrb_key, DEFVAL(0), DEFVAL(3));
	ClassDB::bind_method(D_METHOD("gemrb_key_event", "event"), &IEArea::gemrb_key_event);
	ClassDB::bind_method(D_METHOD("get_shown_picture"), &IEArea::get_shown_picture);
	ClassDB::bind_method(D_METHOD("start_recorder"), &IEArea::start_recorder);
	ClassDB::bind_method(D_METHOD("save_bug_report", "dir"), &IEArea::save_bug_report);
	ClassDB::bind_method(D_METHOD("is_saving_report"), &IEArea::is_saving_report);
	ClassDB::bind_method(D_METHOD("fit_picture"), &IEArea::fit_picture);
	ClassDB::bind_method(D_METHOD("get_gemrb_cursor"), &IEArea::get_gemrb_cursor);
	ClassDB::bind_method(D_METHOD("get_are_name"), &IEArea::get_are_name);
	ClassDB::bind_method(D_METHOD("get_area_actors"), &IEArea::get_area_actors);
	ClassDB::bind_method(D_METHOD("get_are_info"), &IEArea::get_are_info);
	ClassDB::bind_method(D_METHOD("set_game_time", "ticks"), &IEArea::set_game_time);
	ClassDB::bind_method(D_METHOD("get_game_time"), &IEArea::get_game_time);
	ClassDB::bind_method(D_METHOD("set_hour", "hour"), &IEArea::set_hour);
	ClassDB::bind_method(D_METHOD("make_outdoor"), &IEArea::make_outdoor);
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

// for tests: what the window shows, at its own size
Ref<Image> IEArea::get_shown_picture() const
{
	if (!scaledPicture || !scaledPicture->viewport.is_valid()) return Ref<Image>();
	RenderingServer* rs = RenderingServer::get_singleton();
	return rs->texture_2d_get(rs->viewport_get_texture(scaledPicture->viewport));
}

void IEArea::fit_picture()
{
	if (scaledPicture) scaledPicture->Fit();
}

// for the bug recorder: once a frame, during movies and loading too
void IEArea::RecordFrame()
{
	Recorder& recorder = Recorder::Get();
	if (!recorder.Running() || !scaledPicture || !scaledPicture->window) return;
	recorder.Frame(RenderingServer::get_singleton()->viewport_get_texture(scaledPicture->window->get_viewport_rid()), Vector2i(scaledPicture->window->get_visible_rect().size));
	static ie::tick_t told = 0;
	const ie::tick_t now = ie::GetMilliseconds();
	const ie::Game* game = ie::core ? ie::core->GetGame() : nullptr;
	const ie::GameControl* gc = ie::core ? ie::core->GetGameControl() : nullptr;
	if (now - told < 1000 || !game || !gc) return;
	told = now;
	const ie::Region view = gc->Viewport();
	std::string line = std::format("area {} game time {}{}{}{} view {},{} mouse {},{}", areName.utf8().get_data(), unsigned(game->GameTime), ie::core->IsFreezed() ? " PAUSED" : "",
		ie::core->InCutSceneMode() ? " cutscene" : "", gc->InDialog() ? " talking" : "", view.x, view.y, ie::EventMgr::MousePos().x, ie::EventMgr::MousePos().y);
	for (int i = 0; i < game->GetPartySize(false); ++i) {
		if (const ie::Actor* a = game->GetPC(i, false)) line += std::format(" | {} {}.{}{}", a->GetScriptName().c_str(), a->Pos.x, a->Pos.y, a->Selected ? "*" : "");
	}
	recorder.Note("state", std::move(line));
}

void IEArea::start_recorder()
{
	Recorder::Get().Start();
}

String IEArea::save_bug_report(const String& dir)
{
	return String(Recorder::Get().Save(dir.utf8().get_data(), describe_screen().utf8().get_data(), get_shown_picture()).c_str());
}

bool IEArea::is_saving_report() const
{
	return Recorder::Get().Saving();
}

IEArea::~IEArea()
{
	if (scaledPicture) scaledPicture->Stop();
	scaledPicture.reset();
	Clear();
	RenderingServer* rs = RenderingServer::get_singleton();
	if (!rs) return;
	for (RID* r : { &tileItem, &debugItem, &objectItem, &fogItem }) {
		if (r->is_valid()) rs->free_rid(*r);
	}
}
