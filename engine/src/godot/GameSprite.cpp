// SPDX-License-Identifier: GPL-2.0-or-later
#include "GameSprite.h"

#include "Images.h"

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/shader.hpp>

#include <cstring>
#include <map>

using namespace godot;

namespace {
// Palette lookup with the color key discarded, the tint multiplied in (the modulate),
// then GemRB BlitRGBA.glsl's stencil: stencilFactor = 1 - stencil[channel]; with
// dithering any coverage keeps every other screen pixel, else alpha *= stencilFactor.
const char* kSpriteShader = R"(
shader_type canvas_item;
render_mode unshaded;
uniform sampler2D pal : filter_nearest;
uniform int key = 0;
uniform sampler2D stencil : filter_nearest;
uniform vec4 stencil_rect = vec4(0.0);
uniform int stencil_channel = -1;
uniform bool stencil_dither = false;
varying vec4 tint;
varying vec2 world;
void vertex() {
	tint = COLOR;
	world = (MODEL_MATRIX * vec4(VERTEX, 0.0, 1.0)).xy;
}
void fragment() {
	int i = int(texture(TEXTURE, UV).r * 255.0 + 0.5);
	if (i == key) discard;
	vec4 c = texelFetch(pal, ivec2(i, 0), 0) * tint;
	if (stencil_channel >= 0) {
		ivec2 sp = ivec2(floor(world - stencil_rect.xy));
		float s = 0.0;
		if (sp.x >= 0 && sp.y >= 0 && float(sp.x) < stencil_rect.z && float(sp.y) < stencil_rect.w) {
			s = texelFetch(stencil, sp, 0)[stencil_channel];
		}
		float f = 1.0 - s;
		if (stencil_dither && f < 1.0) {
			float p = floor(FRAGCOORD.x) + floor(FRAGCOORD.y);
			c.a = mod(p, 2.0) * step(0.01, c.a) * c.a;
		} else {
			c.a *= f;
		}
	}
	COLOR = c;
}
)";

// BlitFlags::ONE_MINUS_DST (BlendBlack area animations): dst = src * (1 - dst) + dst.
// The blend factors ignore alpha, so neither ALPHA_MOD nor the stencil changes it.
const char* kBlendBlackShader = R"(
shader_type canvas_item;
render_mode unshaded;
uniform sampler2D pal : filter_nearest;
uniform int key = 0;
uniform sampler2D screen : hint_screen_texture, filter_nearest;
varying vec4 tint;
void vertex() { tint = COLOR; }
void fragment() {
	int i = int(texture(TEXTURE, UV).r * 255.0 + 0.5);
	if (i == key) discard;
	vec3 src = texelFetch(pal, ivec2(i, 0), 0).rgb * tint.rgb;
	vec3 dst = texture(screen, SCREEN_UV).rgb;
	COLOR = vec4(src * (1.0 - dst) + dst, 1.0);
}
)";

Ref<Shader>* gShaders[2] = { nullptr, nullptr };
Ref<Shader>& SharedShader(bool blendBlack)
{
	Ref<Shader>*& slot = gShaders[blendBlack ? 1 : 0];
	if (!slot) slot = new Ref<Shader>();
	if (slot->is_null()) {
		slot->instantiate();
		(*slot)->set_code(blendBlack ? kBlendBlackShader : kSpriteShader);
	}
	return *slot;
}

struct FrameKey {
	const ie::AnimationFactory* f;
	uint16_t frame;
	bool operator<(const FrameKey& o) const { return f < o.f || (f == o.f && frame < o.frame); }
};
std::map<FrameKey, Ref<ImageTexture>>* gFrames = nullptr;
} // namespace

void StencilTexture::Upload()
{
	if (uploaded == stencil.version || stencil.region.w <= 0 || stencil.region.h <= 0) return;
	PackedByteArray px;
	px.resize(int64_t(stencil.rgba.size()));
	memcpy(px.ptrw(), stencil.rgba.data(), stencil.rgba.size());
	Ref<Image> img = Image::create_from_data(stencil.region.w, stencil.region.h, false, Image::FORMAT_RGBA8, px);
	if (tex.is_valid() && tex->get_width() == stencil.region.w && tex->get_height() == stencil.region.h) {
		tex->update(img);
	} else {
		tex = ImageTexture::create_from_image(img);
	}
	uploaded = stencil.version;
}

Ref<ImageTexture> GameSprite::FrameTexture(const ie::Sprite& s)
{
	if (!gFrames) gFrames = new std::map<FrameKey, Ref<ImageTexture>>();
	auto& cache = *gFrames;
	FrameKey k { s.factory, s.frame };
	auto it = cache.find(k);
	if (it != cache.end()) return it->second;
	const ie::Image& img = s.factory->FrameImage(s.frame);
	Ref<ImageTexture> tex;
	if (img.width > 0 && img.height > 0 && img.paletted) {
		PackedByteArray px;
		px.resize(int64_t(img.pixels.size()));
		memcpy(px.ptrw(), img.pixels.data(), img.pixels.size());
		tex = ImageTexture::create_from_image(Image::create_from_data(img.width, img.height, false, Image::FORMAT_R8, px));
	}
	cache[k] = tex;
	return tex;
}

void GameSprite::ReleaseShared()
{
	delete gFrames;
	gFrames = nullptr;
	for (auto*& s : gShaders) {
		delete s;
		s = nullptr;
	}
}

GameSprite::~GameSprite()
{
	if (item.is_valid()) {
		if (RenderingServer* rs = RenderingServer::get_singleton()) rs->free_rid(item);
	}
}

void GameSprite::Create(RID parent, bool blendBlack)
{
	RenderingServer* rs = RenderingServer::get_singleton();
	item = rs->canvas_item_create();
	rs->canvas_item_set_parent(item, parent);
	material.instantiate();
	material->set_shader(SharedShader(blendBlack));
	rs->canvas_item_set_material(item, material->get_rid());
	rs->canvas_item_set_default_texture_filter(item, RenderingServer::CANVAS_ITEM_TEXTURE_FILTER_NEAREST);
	palTex = ImageTexture::create_from_image(Image::create_empty(256, 1, false, Image::FORMAT_RGBA8));
	material->set_shader_parameter("pal", palTex);
}

void GameSprite::Clear()
{
	if (item.is_valid()) RenderingServer::get_singleton()->canvas_item_clear(item);
}

void GameSprite::Draw(const ie::Sprite& frame, const std::shared_ptr<const ie::Palette>& palette, const Vector2& offset, const Color& tint)
{
	Ref<ImageTexture> tex = FrameTexture(frame);
	if (tex.is_null()) return;
	const std::shared_ptr<const ie::Palette>& pal = palette ? palette : frame.GetPalette();
	if (pal && (pal.get() != palSrc || pal->GetVersion() != palVersion)) {
		PackedByteArray bytes;
		bytes.resize(256 * 4);
		uint8_t* w = bytes.ptrw();
		for (int i = 0; i < 256; ++i) {
			const ie::Color& c = (*pal)[i];
			w[i * 4] = c.r;
			w[i * 4 + 1] = c.g;
			w[i * 4 + 2] = c.b;
			// BAM palettes already map a stored alpha of 0 to 255 (BAMImporter);
			// paperdoll palettes leave entries 0, 2 and 3 fully transparent.
			w[i * 4 + 3] = c.a;
		}
		palTex->update(Image::create_from_data(256, 1, false, Image::FORMAT_RGBA8, bytes));
		palSrc = pal.get();
		palVersion = pal->GetVersion();
	}
	if (key != frame.factory->ColorKey()) {
		key = frame.factory->ColorKey();
		material->set_shader_parameter("key", key);
	}
	const ie::Region& fr = frame.Frame;
	const bool mirror = frame.renderFlags & uint32_t(ie::BlitFlags::MIRRORX);
	Rect2 r(offset + Vector2(-fr.x, -fr.y), Vector2(fr.w, fr.h));
	if (mirror) r = Rect2(offset + Vector2(-fr.x + fr.w, -fr.y), Vector2(-fr.w, fr.h));
	RenderingServer::get_singleton()->canvas_item_add_texture_rect(item, r, tex->get_rid(), false, tint);
}

void GameSprite::SetStencil(const StencilTexture* st)
{
	const int channel = (st && st->channel != ie::StencilChannel::None && st->tex.is_valid()) ? int(st->channel) - 1 : -1;
	const uint32_t version = channel >= 0 ? st->uploaded : ~0u;
	if (channel == stencilChannel && version == stencilVersion && st == stencil && (channel < 0 || st->dither == stencilDither)) return;
	stencil = st;
	stencilChannel = channel;
	stencilVersion = version;
	material->set_shader_parameter("stencil_channel", channel);
	if (channel < 0) return;
	stencilDither = st->dither;
	const ie::Region& r = st->stencil.region;
	material->set_shader_parameter("stencil", st->tex);
	material->set_shader_parameter("stencil_rect", Vector4(r.x, r.y, r.w, r.h));
	material->set_shader_parameter("stencil_dither", st->dither);
}
