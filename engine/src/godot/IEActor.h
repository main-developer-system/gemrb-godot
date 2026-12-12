// SPDX-License-Identifier: GPL-2.0-or-later
// A creature on screen: GemRB Actor::AdvanceAnimations + Actor::Draw/DrawActorSprite
// for the CharAnimations port.
//
// Each animation part (body, weapon, offhand, helmet, shadow) is one RenderingServer
// canvas item drawing an 8-bit frame texture; its palette (paperdoll gradients,
// color effects) is a 256x1 texture read by a small shader, so recoloring never
// touches pixels. Frame textures are shared by every actor using the same BAM.
#pragma once

#include "CharAnimations.h"
#include "CreFile.h"
#include "Movable.h"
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
	// Loads a CRE (GemRB CREImporter + Actor::SetAnimationID); false if it cannot be shown.
	bool load_creature(const Ref<IEResources>& res, const String& cre_resref);
	bool LoadCreData(const Ref<IEResources>& res, std::unique_ptr<ie::CreData> data);
	bool HasCreature() const { return cre != nullptr; }
	// GemRB Actor::appearance: the hours (bits 0-23) the creature is on the map
	uint32_t appearance = 0xffffff;
	// Builds an animation directly from an animation id and the 7 color stats.
	bool set_animation(const Ref<IEResources>& res, int anim_id, const PackedInt32Array& colors, int armour);
	void set_stance(int stance);
	int get_stance() const { return mover.GetStance(); }
	void set_orientation(int o);
	int get_orientation() const { return mover.GetOrientation(); }
	// movement (GemRB Actor::WalkTo with IF_RUNNING for run); needs the actor on an IEArea
	void walk_to(const Vector2i& dest, bool run);
	void stop() { mover.Stop(); }
	bool is_moving() const { return mover.InMove(); }
	Vector2i get_map_position() const { return Vector2i(mover.Pos.x, mover.Pos.y); }
	PackedVector2Array get_path_points() const;
	int get_circle_size() const { return mover.circleSize; }
	int get_speed() const { return mover.GetSpeed(); }
	ie::Movable& Mover() { return mover; }
	void SyncPosition() { set_position(Vector2(mover.Pos.x, mover.Pos.y)); }
	void set_tint(const Color& c) { tint = c; }
	Color get_tint() const { return tint; }
	String get_creature_name() const { return name; }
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
	bool IsBird() const { return mover.Modified[IE_DONOTJUMP] & DNJ_BIRD; }
	void _notification(int what);

protected:
	static void _bind_methods();

private:
	GameSprite& Part(size_t i);
	void FreeParts();

	Ref<IEResources> res;
	ie::GameData* gd = nullptr;
	std::unique_ptr<ie::CharAnimations> anims;
	std::unique_ptr<ie::CreData> cre;
	uint32_t colorStats[7] = {};
	String name;
	ie::Movable mover; // the Movable half of a GemRB Actor: Pos, stance, orientation, path
	Color tint = Color(1, 1, 1, 1);
	// GemRB Actor::currentStance: the parts to draw this frame, in z order
	std::vector<std::pair<std::shared_ptr<ie::Animation>, std::shared_ptr<ie::Palette>>> current, currentShadow;
	std::vector<std::unique_ptr<GameSprite>> parts;
	StencilTexture wallStencil;
	Color drawTint = Color(1, 1, 1, 1); // GemRB: lighting and global tint, set by the area
};

} // namespace godot
