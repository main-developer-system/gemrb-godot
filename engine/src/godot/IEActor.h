// SPDX-License-Identifier: GPL-2.0-or-later
// A creature on screen: the drawing half of GemRB's Actor (Actor::AdvanceAnimations,
// Actor::Draw/DrawActorSprite) for a GemRB ie::Actor.
//
// The creature itself is GemRB's: an area's creatures belong to its Map (the ARE
// importer made them), a creature loaded on its own belongs to this node. Each
// animation part (body, weapon, offhand, helmet, shadow) is one RenderingServer canvas
// item drawing an 8-bit frame texture; its palette (paperdoll gradients, color
// effects) is a 256x1 texture read by a small shader, so recoloring never touches
// pixels. Frame textures are shared by every actor using the same BAM.
#pragma once

#include "Actor.h"
#include "ie_stats.h"
#include "CharAnimations.h"
#include "GameSprite.h"
#include "IEResources.h"

#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/shader_material.hpp>

#include <memory>
#include <vector>

namespace godot {

class IEActor : public Node2D {
	GDCLASS(IEActor, Node2D)

public:
	~IEActor() override;
	// GemRB GameData::GetCreature: a CRE through the creature importer; false if it
	// cannot be read or has no animation to show
	bool load_creature(const Ref<IEResources>& res, const String& cre_resref);
	// shows a creature owned elsewhere (an area's Map)
	void Bind(const Ref<IEResources>& res, ie::Actor* actor);
	ie::Actor* GetActor() const { return actor; }
	// the game that held this creature is gone (QuitGame, LoadGame deleted it with its
	// party and areas): forget it without touching it
	void Detach();
	bool HasCreature() const { return actor != nullptr; }
	bool HasAnims() const { return actor && actor->GetAnims(); }
	// a bare creature with an animation id and the 7 color stats (actor gallery)
	bool set_animation(const Ref<IEResources>& res, int anim_id, const PackedInt32Array& colors, int armour);
	void set_stance(int stance);
	int get_stance() const { return actor ? actor->GetStance() : 0; }
	void set_orientation(int o);
	int get_orientation() const { return actor ? int(actor->GetOrientation()) : 0; }
	// movement (GemRB Actor::WalkTo with IF_RUNNING for run); needs the actor on an area
	void walk_to(const Vector2i& dest, bool run);
	void stop()
	{
		if (actor) actor->Stop();
	}
	bool is_moving() const { return actor && actor->InMove(); }
	Vector2i get_map_position() const { return actor ? Vector2i(actor->Pos.x, actor->Pos.y) : Vector2i(); }
	PackedVector2Array get_path_points() const;
	int get_circle_size() const { return actor ? actor->circleSize : 0; }
	int get_speed() const { return actor ? actor->GetSpeed() : 0; }
	void SyncPosition()
	{
		if (actor) set_position(Vector2(actor->Pos.x, actor->Pos.y));
	}
	void set_tint(const Color& c) { tint = c; }
	Color get_tint() const { return tint; }
	String get_creature_name() const;
	// GemRB Selectable::IsSelected: the selection GameControl keeps (Game::SelectActor)
	bool is_selected() const;
	int get_animation_id() const;
	String get_animation_info() const;
	Dictionary get_stats() const;
	Rect2 get_anim_area() const;
	// GemRB Interface::IsFreezed: game animations stop while paused.
	static void set_game_paused(bool p) { ie::Animation::SetFreezed(p); }
	static bool is_game_paused() { return ie::Animation::IsFreezed(); }

	static void release_shared();
	void _process(double delta) override;

	// Drawing driven by the area (GemRB Map::DrawMap): Advance is UpdateDrawingState,
	// then the area sets the wall stencil and light before Redraw.
	void SetAreaDriven(bool on) { set_process(!on); }
	void Advance();
	void Redraw();
	ie::Region DrawingRegion() const; // GemRB Actor::UpdateDrawingRegion (map pixels)
	StencilTexture& WallStencil() { return wallStencil; }
	void SetDrawTint(const Color& c) { drawTint = c; }
	bool is_behind_wall() const { return wallStencil.channel != ie::StencilChannel::None; }
	bool IsBird() const { return actor && (actor->Modified[IE_DONOTJUMP] & DNJ_BIRD); }
	void _notification(int what);

protected:
	static void _bind_methods();

private:
	GameSprite& Part(size_t i);
	void FreeParts();
	bool Adopt(const Ref<IEResources>& res, ie::Actor* a, bool own);

	Ref<IEResources> res;
	ie::GameData* gd = nullptr;
	ie::Actor* actor = nullptr;
	std::unique_ptr<ie::Actor> owned; // a creature not on any area
	Color tint = Color(1, 1, 1, 1);
	// GemRB Actor::currentStance: the parts to draw this frame, in z order
	std::vector<std::pair<std::shared_ptr<ie::Animation>, std::shared_ptr<ie::Palette>>> current, currentShadow;
	std::vector<std::unique_ptr<GameSprite>> parts;
	StencilTexture wallStencil;
	Color drawTint = Color(1, 1, 1, 1); // GemRB: lighting and global tint, set by the area
};

} // namespace godot
