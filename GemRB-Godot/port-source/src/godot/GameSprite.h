// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB VideoDriver::BlitGameSpriteWithPalette for creatures and area animations.
//
// A sprite is a RenderingServer canvas item drawing an 8-bit BAM frame (shared
// texture) through a 256x1 palette texture. The shader also does what GemRB's GL
// blit shader (BlitRGBA.glsl) does with BlitFlags: COLOR_MOD/ALPHA_MOD tint, the wall
// stencil (one channel fades the sprite, or any coverage dithers it) and, for
// BlendBlack animations, the ONE_MINUS_DST blend.
#pragma once

#include "Animation.h"
#include "AreaWalls.h"

#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/rid.hpp>

#include <memory>

namespace godot {

// A wall stencil uploaded for one object (actor or area animation).
struct StencilTexture {
	ie::ObjectStencil stencil;
	Ref<ImageTexture> tex;
	uint32_t uploaded = ~0u;
	ie::StencilChannel channel = ie::StencilChannel::None; // None: not behind a wall
	bool dither = false;
	void Upload(); // after the stencil changed
};

class GameSprite {
public:
	GameSprite() = default;
	GameSprite(const GameSprite&) = delete;
	GameSprite& operator=(const GameSprite&) = delete;
	~GameSprite();

	// parent: the canvas item this sprite draws under (it sorts by its own origin)
	void Create(RID parent, bool blendBlack = false);
	RID Item() const { return item; }
	void Clear();
	// draws frame at offset from the item's origin (the frame's anchor lands there)
	void Draw(const ie::Sprite& frame, const std::shared_ptr<const ie::Palette>& palette, const Vector2& offset, const Color& tint);
	void SetStencil(const StencilTexture* st);

	static Ref<ImageTexture> FrameTexture(const ie::Sprite& s);
	static void ReleaseShared();

private:
	RID item;
	Ref<ShaderMaterial> material;
	Ref<ImageTexture> palTex;
	const ie::Palette* palSrc = nullptr;
	ie::MurmurHash palVersion;
	int key = -1;
	const StencilTexture* stencil = nullptr;
	uint32_t stencilVersion = ~0u;
	int stencilChannel = -2;
	bool stencilDither = false;
};

} // namespace godot
