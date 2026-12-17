// SPDX-License-Identifier: GPL-2.0-or-later
#include "Interface.h"
#include "IEActor.h"

#include "Log.h"
#include "GameData.h"
#include "Game.h"
#include "Map.h"

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/core/class_db.hpp>

#include <map>

using namespace godot;

namespace {
std::string Std(const String& s) { return std::string(s.utf8().get_data()); }
} // namespace

IEActor::~IEActor()
{
	// the game keeps no pointers to a creature this node owned: off its area, and out of
	// the party (GemRB's LeaveParty files a former member with the game's NPCs, which then
	// own it)
	if (owned) {
		ie::Game* game = ie::core->GetGame();
		if (ie::Map* map = owned->GetCurrentArea()) map->RemoveActor(owned.get());
		if (game && game->InParty(owned.get()) >= 0) {
			game->LeaveParty(owned.get(), false);
			(void) owned.release();
		}
	}
	FreeParts();
}

void IEActor::Detach()
{
	(void) owned.release();
	actor = nullptr;
	current.clear();
	currentShadow.clear();
	FreeParts();
	set_process(false);
	set_visible(false);
}

// Godot resources must go before the engine shuts down, not at static destruction.
void IEActor::release_shared() { GameSprite::ReleaseShared(); }

void IEActor::FreeParts() { parts.clear(); }

GameSprite& IEActor::Part(size_t i)
{
	while (parts.size() <= i) {
		parts.push_back(std::make_unique<GameSprite>());
		parts.back()->Create(get_canvas_item());
	}
	return *parts[i];
}

bool IEActor::load_creature(const Ref<IEResources>& r, const String& cre_resref)
{
	if (r.is_null() || !r->game_data()) return false;
	// GemRB GameData::GetCreature
	ie::Actor* a = r->game_data()->GetCreature(ie::ResRef(Std(cre_resref)));
	if (!a) return false;
	return Adopt(r, a, true);
}

void IEActor::Bind(const Ref<IEResources>& r, ie::Actor* a)
{
	Adopt(r, a, false);
}

bool IEActor::Adopt(const Ref<IEResources>& r, ie::Actor* a, bool own)
{
	res = r;
	gd = r.is_valid() ? r->game_data() : nullptr;
	owned.reset(own ? a : nullptr);
	actor = a;
	current.clear();
	currentShadow.clear();
	set_process(true);
	Advance();
	SyncPosition();
	return actor && actor->GetAnims();
}

bool IEActor::is_selected() const
{
	return actor && actor->IsSelected();
}

String IEActor::get_creature_name() const
{
	if (!actor) return String();
	const ie::String& n = actor->GetLongName();
	return String::utf8(ie::MBStringFromString(n).c_str());
}

bool IEActor::set_animation(const Ref<IEResources>& r, int anim_id, const PackedInt32Array& colors, int armour)
{
	if (r.is_null() || !r->game_data()) return false;
	// a bare creature: GemRB's Actor with the color stats, armor and animation set as
	// the CRE importer would (SetBase of IE_ANIMATION_ID runs Actor::SetAnimationID)
	auto* a = new ie::Actor();
	for (int i = 0; i < 7; ++i) a->SetBase(IE_COLORS + i, i < colors.size() ? ie::Actor::stat_t(colors[i]) : 0);
	a->SetBase(IE_ARMOR_TYPE, ie::Actor::stat_t(armour));
	a->SetBase(IE_ANIMATION_ID, ie::Actor::stat_t(anim_id));
	if (!a->GetAnims()) a->SetAnimationID(ie::Actor::stat_t(anim_id));
	const bool ok = Adopt(r, a, true);
	if (!ok) ie::Log(ie::LogLevel::Error, "Actor", "Missing animation for {:#x}", anim_id);
	return ok && !current.empty();
}

void IEActor::set_stance(int s)
{
	if (!actor || s < 0 || s >= MAX_ANIMS) return;
	actor->SetStanceDirect(unsigned(s));
}

void IEActor::set_orientation(int o)
{
	if (actor) actor->SetOrientation(ie::orient_t(o & (MAX_ORIENT - 1)), false);
}

void IEActor::walk_to(const Vector2i& dest, bool run)
{
	if (!actor || !actor->GetCurrentArea()) return;
	actor->WalkTo(ie::Point(dest.x, dest.y), run ? IF_RUNNING : 0, 0, ie::FindPathRequestType::WalkTo);
}

PackedVector2Array IEActor::get_path_points() const
{
	PackedVector2Array out;
	if (!actor) return out;
	const ie::Path& p = actor->GetPath();
	for (size_t i = p.currentStep; i < p.Size(); ++i) out.push_back(Vector2(p.nodes[i].point.x, p.nodes[i].point.y));
	return out;
}

int IEActor::get_animation_id() const
{
	const ie::CharAnimations* anims = actor ? actor->GetAnims() : nullptr;
	return anims ? int(anims->GetAnimationID()) : -1;
}

String IEActor::get_animation_info() const
{
	const ie::CharAnimations* anims = actor ? actor->GetAnims() : nullptr;
	if (!anims) return String();
	return String("0x") + String::num_int64(anims->GetAnimationID(), 16) + " " + String(anims->ResRefBase.c_str()) +
		" type " + String::num_int64(anims->GetAnimType()) + " parts " + String::num_int64(anims->GetTotalPartCount());
}

Dictionary IEActor::get_stats() const
{
	Dictionary d;
	if (!actor) return d;
	d["name"] = get_creature_name();
	d["hp"] = int(int32_t(actor->GetBase(IE_HITPOINTS)));
	d["max_hp"] = int(actor->GetBase(IE_MAXHITPOINTS));
	d["ea"] = int(actor->GetBase(IE_EA));
	d["race"] = int(actor->GetBase(IE_RACE));
	d["class"] = int(actor->GetBase(IE_CLASS));
	d["level"] = int(actor->GetBase(IE_LEVEL));
	d["dialog"] = String(actor->GetDialog(0).c_str());
	d["script_name"] = String::utf8(actor->GetScriptName().c_str());
	d["items"] = int(actor->inventory.CountItems(ie::ResRef(), true));
	d["effects"] = int(actor->fxqueue.GetEffectsCount());
	return d;
}

Rect2 IEActor::get_anim_area() const
{
	if (current.empty()) return Rect2();
	const ie::Region& r = current[0].first->animArea;
	return Rect2(r.x, r.y, r.w, r.h);
}

// GemRB Actor::AdvanceAnimations
void IEActor::Advance()
{
	current.clear();
	currentShadow.clear();
	ie::CharAnimations* anims = actor ? actor->GetAnims() : nullptr;
	if (!anims) return;
	anims->PulseRGBModifiers();
	const int stance = actor->GetStance();
	const int face = actor->GetOrientation();
	auto face_o = ie::orient_t(face);
	const auto* stanceAnim = anims->GetAnimation(uint8_t(stance), face_o);
	if (!stanceAnim) return;
	const auto* shadows = anims->GetShadowAnimation(uint8_t(stance), face_o);
	const int partCount = anims->GetTotalPartCount();
	const int* zOrder = anims->GetZOrder(uint8_t(face));
	for (int part = 0; part < partCount; ++part) {
		int partnum = zOrder ? zOrder[part] : part;
		auto anim = stanceAnim->at(partnum);
		if (anim) current.emplace_back(anim, anims->GetPartPalette(partnum));
		if (shadows) {
			auto sa = shadows->at(partnum);
			if (sa) currentShadow.emplace_back(sa, anims->GetShadowPalette());
		}
	}
	if (current.empty()) return;
	const auto& first = current[0].first;
	auto firstShadow = currentShadow.empty() ? nullptr : currentShadow[0].first;
	// TODO(stage 9): Immobile() continues the last frame instead
	first->NextFrame();
	if (firstShadow) firstShadow->NextFrame();
	for (size_t i = 1; i < current.size(); ++i) current[i].first->GetSyncedNextFrame(*first);
	for (size_t i = 1; i < currentShadow.size(); ++i) currentShadow[i].first->GetSyncedNextFrame(*firstShadow);

	// GemRB Actor::HandleActorStance (the animation half): a finished one-shot
	// animation switches to the next stance.
	if (anims->autoSwitchOnEnd && first->endReached) {
		actor->SetStanceDirect(anims->nextStanceID);
		anims->autoSwitchOnEnd = false;
	}
}

ie::Region IEActor::DrawingRegion() const
{
	if (!actor) return ie::Region();
	const ie::Point& pos = actor->Pos;
	ie::Region box(pos, ie::Size());
	auto expand = [&](const auto& list) {
		for (const auto& part : list) {
			auto frame = part.first->CurrentFrame();
			if (!frame) continue;
			ie::Region r = frame->Frame;
			r.x = pos.x - r.x;
			r.y = pos.y - r.y;
			box.ExpandToRegion(r);
		}
	};
	expand(current);
	expand(currentShadow);
	return box;
}

// GemRB Actor::Draw -> DrawActorSprite (shadow first, then the actor)
void IEActor::Redraw()
{
	for (auto& p : parts) p->Clear();
	size_t slot = 0;
	bool translucent = gd && gd->GetVar("Translucent Shadows", 0) != 0;
	// DrawActorSprite: without lockPalette, COLOR_MOD (and ALPHA_MOD) apply the tint
	const ie::CharAnimations* anims = actor ? actor->GetAnims() : nullptr;
	Color mod = (anims && anims->lockPalette) ? Color(1, 1, 1, 1) : drawTint * tint;
	if (mod.a <= 0.0f) return;
	auto drawList = [&](auto& list) {
		for (auto& [anim, palette] : list) {
			auto frame = anim->CurrentFrame();
			if (!frame) continue;
			GameSprite& p = Part(slot++);
			if (palette) palette->TranslucentShadowColor(translucent);
			p.SetStencil(&wallStencil);
			p.Draw(*frame, palette, Vector2(), mod);
		}
	};
	drawList(currentShadow);
	drawList(current);
}

void IEActor::_process(double)
{
	Advance();
	Redraw();
}

void IEActor::_notification(int what)
{
	if (what == NOTIFICATION_EXIT_TREE) {
		for (auto& p : parts) p->Clear();
	}
}

void IEActor::_bind_methods()
{
	ClassDB::bind_method(D_METHOD("load_creature", "res", "cre_resref"), &IEActor::load_creature);
	ClassDB::bind_method(D_METHOD("set_animation", "res", "anim_id", "colors", "armour"), &IEActor::set_animation);
	ClassDB::bind_method(D_METHOD("set_stance", "stance"), &IEActor::set_stance);
	ClassDB::bind_method(D_METHOD("get_stance"), &IEActor::get_stance);
	ClassDB::bind_method(D_METHOD("set_orientation", "orientation"), &IEActor::set_orientation);
	ClassDB::bind_method(D_METHOD("get_orientation"), &IEActor::get_orientation);
	ClassDB::bind_method(D_METHOD("set_tint", "tint"), &IEActor::set_tint);
	ClassDB::bind_method(D_METHOD("get_tint"), &IEActor::get_tint);
	ClassDB::bind_method(D_METHOD("get_creature_name"), &IEActor::get_creature_name);
	ClassDB::bind_method(D_METHOD("is_selected"), &IEActor::is_selected);
	ClassDB::bind_method(D_METHOD("get_animation_id"), &IEActor::get_animation_id);
	ClassDB::bind_method(D_METHOD("get_animation_info"), &IEActor::get_animation_info);
	ClassDB::bind_method(D_METHOD("get_stats"), &IEActor::get_stats);
	ClassDB::bind_method(D_METHOD("get_anim_area"), &IEActor::get_anim_area);
	ClassDB::bind_static_method("IEActor", D_METHOD("set_game_paused", "paused"), &IEActor::set_game_paused);
	ClassDB::bind_static_method("IEActor", D_METHOD("is_game_paused"), &IEActor::is_game_paused);
	ClassDB::bind_method(D_METHOD("walk_to", "dest", "run"), &IEActor::walk_to, DEFVAL(false));
	ClassDB::bind_method(D_METHOD("stop"), &IEActor::stop);
	ClassDB::bind_method(D_METHOD("is_moving"), &IEActor::is_moving);
	ClassDB::bind_method(D_METHOD("get_map_position"), &IEActor::get_map_position);
	ClassDB::bind_method(D_METHOD("get_path_points"), &IEActor::get_path_points);
	ClassDB::bind_method(D_METHOD("get_circle_size"), &IEActor::get_circle_size);
	ClassDB::bind_method(D_METHOD("get_speed"), &IEActor::get_speed);
	ClassDB::bind_method(D_METHOD("is_behind_wall"), &IEActor::is_behind_wall);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "stance"), "set_stance", "get_stance");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "orientation"), "set_orientation", "get_orientation");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "tint"), "set_tint", "get_tint");
}
