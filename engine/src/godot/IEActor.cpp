// SPDX-License-Identifier: GPL-2.0-or-later
#include "Interface.h"
#include "IEActor.h"

#include "Log.h"
#include "TlkFile.h"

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
	// the game keeps no pointers to a destroyed creature
	std::erase(ie::core->GetGame()->PCs, &mover);
	std::erase(ie::core->GetGame()->selected, &mover);
	FreeParts();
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
	auto s = r->manager()->Get(ie::ResRef(Std(cre_resref)), ie::RES_CRE);
	if (!s) return false;
	auto data = std::make_unique<ie::CreData>();
	ie::CreFile f;
	if (!f.Open(*s, *r->game_data(), *data)) return false;
	return LoadCreData(r, std::move(data));
}

bool IEActor::LoadCreData(const Ref<IEResources>& r, std::unique_ptr<ie::CreData> data)
{
	if (!data || r.is_null() || !r->game_data()) return false;
	cre = std::move(data);
	name = String();
	if (const ie::TlkFile* tlk = r->strings()) {
		// GemRB GetActor: the long name, STRING_FLAGS::ALLOW_ZERO
		name = String::utf8(tlk->GetString(cre->LongStrRef, ie::STR_ALLOW_ZERO).c_str());
	}
	PackedInt32Array colors;
	for (int i = 0; i < 7; ++i) colors.push_back(int32_t(cre->BaseStats[IE_COLORS + i]));
	// TODO(stage 9): IE_ARMOR_TYPE and the weapon/shield/helmet refs come from equipping
	// the stats movement reads (GemRB Actor::Modified; no effects applied yet)
	for (int i = 0; i < MAX_STATS; ++i) mover.Modified[i] = mover.BaseStats[i] = cre->BaseStats[i];
	mover.SetScriptName(ie::ieVariable(cre->ScriptName));
	mover.LongName = name.utf8().get_data();
	// CREImporter::GetActor: the five script slots and the dialog
	for (int i = 0; i < MAX_SCRIPTS; ++i) mover.SetScript(cre->Scripts[i], i, false);
	mover.SetDialog(cre->Dialog);
	return set_animation(r, int(cre->BaseStats[IE_ANIMATION_ID]), colors, int(cre->BaseStats[IE_ARMOR_TYPE]));
}

bool IEActor::set_animation(const Ref<IEResources>& r, int anim_id, const PackedInt32Array& colors, int armour)
{
	if (r.is_null() || !r->game_data()) return false;
	res = r;
	gd = r->game_data();
	for (int i = 0; i < 7; ++i) colorStats[i] = i < colors.size() ? uint32_t(colors[i]) : 0;
	// GemRB Actor::SetAnimationID
	mover.anims = nullptr;
	anims = std::make_unique<ie::CharAnimations>(*gd, uint32_t(anim_id) & 0xffff, uint32_t(armour));
	if (anims->ResRefBase.IsEmpty()) {
		anims.reset();
		ie::Log(ie::LogLevel::Error, "Actor", "Missing animation for " + Std(name));
		return false;
	}
	anims->SetColors(colorStats);
	mover.anims = anims.get();
	// GemRB Actor::SetAnimationID, the movement half:
	// bird animations (circle size 0 in avatars.2da) are not hindered by the searchmap
	mover.Modified[IE_DONOTJUMP] = anims->GetCircleSize() != 0 ? 0 : DNJ_BIRD;
	mover.circleSize = anims->GetCircleSize(); // Actor::SetCircleSize -> Selectable::SetCircle
	// default speed and per-animation overrides (BG2 has no RESDATA_INI)
	mover.Modified[IE_MOVEMENTRATE] = 9; // just a fallback
	ie::Table2DA::index_t row = ie::Table2DA::npos;
	if (auto extspeed = gd->LoadTable(ie::ResRef("moverate"), true)) {
		const std::string animHex = std::format("{:#04x}", uint32_t(anim_id) & 0xffff);
		row = extspeed->FindTableValue(0, animHex);
		if (row != ie::Table2DA::npos) {
			mover.Modified[IE_MOVEMENTRATE] = uint32_t(extspeed->QueryFieldSigned(row, 1));
		}
	} else {
		ie::Log(ie::MESSAGE, "Actor", "No moverate.2da found, using animation ({:#x}) for speed fallback!", anim_id);
	}
	if (row == ie::Table2DA::npos) {
		const auto* walk = anims->GetAnimation(IE_ANI_WALK, ie::S);
		if (walk && walk->at(0)) {
			mover.Modified[IE_MOVEMENTRATE] = walk->at(0)->GetFrameCount();
		} else {
			ie::Log(ie::WARNING, "Actor", "Unable to determine movement rate for animation {:#x}!", anim_id);
		}
	}
	set_process(true);
	Advance();
	return !current.empty();
}

void IEActor::set_stance(int s)
{
	if (s < 0 || s >= MAX_ANIMS) return;
	mover.SetStanceDirect(unsigned(s));
}

void IEActor::set_orientation(int o) { mover.SetOrientation(ie::orient_t(o & (MAX_ORIENT - 1)), false); }

void IEActor::walk_to(const Vector2i& dest, bool run)
{
	if (!mover.area) return;
	mover.WalkTo(ie::Point(dest.x, dest.y), run ? IF_RUNNING : 0, 0, ie::FindPathRequestType::WalkTo);
}

PackedVector2Array IEActor::get_path_points() const
{
	PackedVector2Array out;
	const ie::Path& p = mover.GetPath();
	for (size_t i = p.currentStep; i < p.Size(); ++i) out.push_back(Vector2(p.nodes[i].point.x, p.nodes[i].point.y));
	return out;
}

int IEActor::get_animation_id() const { return anims ? int(anims->GetAnimationID()) : -1; }

String IEActor::get_animation_info() const
{
	if (!anims) return String();
	return String("0x") + String::num_int64(anims->GetAnimationID(), 16) + " " + String(anims->ResRefBase.c_str()) +
		" type " + String::num_int64(anims->GetAnimType()) + " parts " + String::num_int64(anims->GetTotalPartCount());
}

Dictionary IEActor::get_stats() const
{
	Dictionary d;
	if (!cre) return d;
	d["name"] = name;
	d["hp"] = int(int32_t(cre->BaseStats[IE_HITPOINTS]));
	d["max_hp"] = int(cre->BaseStats[IE_MAXHITPOINTS]);
	d["ea"] = int(cre->BaseStats[IE_EA]);
	d["race"] = int(cre->BaseStats[IE_RACE]);
	d["class"] = int(cre->BaseStats[IE_CLASS]);
	d["level"] = int(cre->BaseStats[IE_LEVEL]);
	d["dialog"] = String(cre->Dialog.Str().c_str());
	d["script_name"] = String::utf8(cre->ScriptName.c_str());
	d["items"] = int(cre->items.size());
	d["effects"] = int(cre->effects.size());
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
	if (!anims) return;
	anims->PulseRGBModifiers();
	const int stance = mover.GetStance();
	const int face = mover.GetOrientation();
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
		mover.SetStanceDirect(anims->nextStanceID);
		anims->autoSwitchOnEnd = false;
	}
}

ie::Region IEActor::DrawingRegion() const
{
	const ie::Point& pos = mover.Pos;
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
