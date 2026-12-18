// SPDX-License-Identifier: GPL-2.0-or-later
#include <bit>
#include "GodotVideo.h"

#include "Animation.h"
#include "Images.h"
#include "Log.h"
#include "Pixels.h"
#include "Polygon.h"
#include "RLE.h"
#include "Sprite2D.h"
#include "Geometry.h"
#include "errors.h"

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/rect2.hpp>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <map>
#include <new>
#include <set>
#include <string>
#include <vector>

using godot::RenderingServer;
using godot::RID;

namespace {

RenderingServer* RS() { return RenderingServer::get_singleton(); }

// At process exit (std::exit from a quit, without the extension's deinitialization) the
// rendering server may already be gone: from then on nothing is freed, the process ends.
bool gAlive = true;
void MarkExit() { gAlive = false; }

// a Godot reference kept by GemRB objects that may outlive Godot (fonts and sprites held by
// statics such as Interface): after exit it is left alone, since releasing it calls into a
// Godot that is gone
template<typename T>
class ExitSafe {
public:
	ExitSafe() { new (&storage) T(); }
	~ExitSafe()
	{
		if (gAlive) get().~T();
	}
	ExitSafe(const ExitSafe& o) { new (&storage) T(o.get()); }
	ExitSafe& operator=(const ExitSafe& o)
	{
		get() = o.get();
		return *this;
	}
	T& get() { return *std::launder(reinterpret_cast<T*>(&storage)); }
	const T& get() const { return *std::launder(reinterpret_cast<const T*>(&storage)); }

private:
	alignas(T) unsigned char storage[sizeof(T)];
};

void ReportOnce(const char* what)
{
	static std::set<std::string> seen;
	if (seen.insert(what).second) {
		ie::Log(ie::LogLevel::Debug, "GodotVideo", "{} is not drawn yet", what);
	}
}

// ---------------------------------------------------------------- materials

// SDL20VideoDriver::SetTextureBlendMode, and UpdateRenderTarget for the shapes. SDL's
// blend modes are Godot's canvas blend modes: BLEND = mix, ADD = add, MOD and MUL = mul,
// NONE = disabled. SRC, DST and ONE_MINUS_DST are custom blenders in SDL that read the
// target; the GUI draws none of them (the map's ONE_MINUS_DST animations are IEArea's).
enum class Blend { Mix, Add, Mul, None, Clear };

Blend BlendFor(ie::BlitFlags flags)
{
	using ie::BlitFlags;
	if (flags & BlitFlags::ADD) return Blend::Add;
	if (flags & (BlitFlags::MOD | BlitFlags::MUL)) return Blend::Mul;
	if (flags & (BlitFlags::SRC | BlitFlags::ONE_MINUS_DST | BlitFlags::DST)) {
		ReportOnce("BlitFlags SRC/DST/ONE_MINUS_DST outside the map");
		return Blend::Mix;
	}
	if (flags & (BlitFlags::BLENDED | BlitFlags::HALFTRANS)) return Blend::Mix;
	return Blend::None;
}

// BlitRGBA.glsl: the tint (v_color), brightness and contrast, then greyMode 1 (GREY) or 2
// (SEPIA). Shapes draw with Godot's white default texture, so the same code serves them.
RID Material(Blend blend, int greyMode, float brightness, float contrast)
{
	struct Key {
		Blend b;
		int g;
		bool operator<(const Key& o) const { return b != o.b ? b < o.b : g < o.g; }
	};
	static std::map<Key, std::pair<RID, RID>> cache; // shader, material
	auto& slot = cache[Key { blend, greyMode }];
	if (!slot.second.is_valid()) {
		const char* mode = "blend_mix";
		switch (blend) {
			case Blend::Add: mode = "blend_add"; break;
			case Blend::Mul: mode = "blend_mul"; break;
			case Blend::None:
			case Blend::Clear: mode = "blend_disabled"; break;
			default: break;
		}
		std::string code = std::string("shader_type canvas_item;\nrender_mode unshaded, ") + mode + ";\n"
			"uniform float brightness = 1.0;\nuniform float contrast = 1.0;\n"
			// Godot 4 hands fragment() a COLOR that already holds texture * tint
			"void fragment() {\n\tvec4 color = COLOR;\n";
		if (blend != Blend::Clear) {
			code += "\tcolor.rgb += (brightness - 1.0);\n\tcolor.rgb *= contrast;\n\tcolor.rgb = clamp(color.rgb, 0.0, 1.0);\n";
		}
		if (greyMode == 1) {
			code += "\tfloat grey = (color.r + color.g + color.b) * 0.333333;\n\tcolor.rgb = vec3(grey);\n";
		} else if (greyMode == 2) {
			code += "\tfloat grey = (color.r + color.g + color.b) * 0.333333;\n"
				"\tcolor.rgb = vec3(grey + (21.0 / 256.0), grey, max(0.0, grey - (32.0 / 256.0)));\n";
		}
		code += "\tCOLOR = color;\n}\n";
		slot.first = RS()->shader_create();
		RS()->shader_set_code(slot.first, godot::String(code.c_str()));
		slot.second = RS()->material_create();
		RS()->material_set_shader(slot.second, slot.first);
	}
	RS()->material_set_param(slot.second, "brightness", brightness);
	RS()->material_set_param(slot.second, "contrast", contrast);
	return slot.second;
}

// ---------------------------------------------------------------- sprites

// GemRB SDLTextureSprite2D: the pixels stay GemRB's; the texture is made from them when the
// sprite is drawn, and made again after the pixels (UnlockSprite), the palette (by its
// version) or the color key change. Copies share the pixels, so they share the generation.
class GodotSprite2D final : public ie::Sprite2D {
public:
	// SDLSurfaceSprite2D: the pitch is the surface's, in bytes, and a sprite made without
	// pixels gets a cleared buffer of its own
	GodotSprite2D(const ie::Region& r, void* px, const ie::PixelFormat& fmt) noexcept
		: Sprite2D(r, px ? px : std::calloc(size_t(std::max(r.w, 1)) * size_t(std::max(r.h, 1)), std::max<size_t>(fmt.Bpp, 1)), fmt,
			   uint16_t(r.w * std::max<int>(fmt.Bpp, 1))),
		  generation(std::make_shared<uint32_t>(0)) {}
	GodotSprite2D(const GodotSprite2D& o) noexcept
		: Sprite2D(o), generation(o.generation) {}


	ie::Holder<ie::Sprite2D> copy() const override { return std::make_shared<GodotSprite2D>(*this); }
	void UnlockSprite() override { ++*generation; }

	std::shared_ptr<uint32_t> generation;
	// the last texture and what it was made from
	ExitSafe<godot::Ref<godot::ImageTexture>> texture;
	uint32_t madeGeneration = ~0u;
	const ie::Palette* madePalette = nullptr;
	ie::MurmurHash madeVersion;
	ie::colorkey_t madeKey = 0;
	bool madeHasKey = false;
};

godot::Ref<godot::ImageTexture> MakeTexture(int w, int h, const std::vector<uint8_t>& rgba)
{
	godot::PackedByteArray bytes;
	bytes.resize(int64_t(rgba.size()));
	if (!rgba.empty()) std::memcpy(bytes.ptrw(), rgba.data(), rgba.size());
	godot::Ref<godot::Image> img = godot::Image::create_from_data(w, h, false, godot::Image::FORMAT_RGBA8, bytes);
	// GEMRB_DUMP_TEXTURES=dir: every texture made from GemRB's pixels as a PNG (debugging)
	if (const char* dir = std::getenv("GEMRB_DUMP_TEXTURES")) {
		static int n = 0;
		img->save_png(godot::String(dir) + "/tex" + godot::String::num_int64(n++) + "_" + godot::String::num_int64(w) + "x" + godot::String::num_int64(h) + ".png");
	}
	return godot::ImageTexture::create_from_image(img);
}

// one RGBA8 copy of a sprite's pixels in its current format, palette and color key
std::vector<uint8_t> SpriteRGBA(const ie::Sprite2D& spr)
{
	const int w = spr.Frame.w;
	const int h = spr.Frame.h;
	std::vector<uint8_t> out(size_t(w) * size_t(h) * 4, 0);
	const ie::PixelFormat& fmt = spr.Format();
	const void* px = spr.LockSprite();
	if (!px || w <= 0 || h <= 0) return out;
	if (fmt.Bpp == 1) {
		const ie::Palette* pal = fmt.palette.get();
		uint8_t* decoded = nullptr;
		const uint8_t* idx = static_cast<const uint8_t*>(px);
		int pitch = spr.GetPitch();
		if (fmt.RLE) {
			decoded = ie::DecodeRLEData(idx, spr.Frame.size, fmt.ColorKey);
			idx = decoded;
			pitch = w;
		}
		for (int y = 0; y < h; ++y) {
			const uint8_t* row = idx + size_t(y) * size_t(pitch);
			uint8_t* o = &out[size_t(y) * size_t(w) * 4];
			for (int x = 0; x < w; ++x, o += 4) {
				const uint8_t i = row[x];
				if (fmt.HasColorKey && i == fmt.ColorKey) continue;
				const ie::Color c = pal ? (*pal)[i] : ie::Color(i, i, i, 255);
				o[0] = c.r;
				o[1] = c.g;
				o[2] = c.b;
				o[3] = c.a;
			}
		}
		free(decoded);
		return out;
	}
	auto it = spr.GetIterator();
	for (int i = 0; i < w * h; ++i, ++it) {
		uint8_t* o = &out[size_t(i) * 4];
		it.ReadRGBA(o[0], o[1], o[2], o[3]);
		if (fmt.Amask == 0) o[3] = 255;
		if (fmt.HasColorKey) {
			uint32_t v = 0;
			std::memcpy(&v, &*it, std::min<size_t>(fmt.Bpp, 4));
			if (v == fmt.ColorKey) o[3] = 0;
		}
	}
	return out;
}

// the port's BAM frames (Animation.h Sprite) keep their pixels in the BAM; the frame image
// is decoded once by its factory
std::vector<uint8_t> BamFrameRGBA(const ie::Sprite& spr)
{
	const ie::Image& img = spr.factory->FrameImage(spr.frame);
	std::shared_ptr<const ie::Palette> pal = spr.Format().palette ? spr.Format().palette : img.palette;
	std::vector<uint8_t> out(size_t(img.width) * size_t(img.height) * 4, 0);
	if (!img.paletted) {
		if (img.pixels.size() == out.size()) out = img.pixels;
		return out;
	}
	for (size_t i = 0; i < img.pixels.size() && i * 4 < out.size(); ++i) {
		const uint8_t p = img.pixels[i];
		if (img.hasColorKey && p == img.colorKey) continue;
		const ie::Color c = pal ? (*pal)[p] : ie::Color(p, p, p, 255);
		out[i * 4 + 0] = c.r;
		out[i * 4 + 1] = c.g;
		out[i * 4 + 2] = c.b;
		out[i * 4 + 3] = c.a;
	}
	return out;
}

struct BamTexture {
	ExitSafe<godot::Ref<godot::ImageTexture>> texture;
	ie::MurmurHash version;
};

RID SpriteTexture(const ie::Holder<ie::Sprite2D>& spr, std::vector<godot::Ref<godot::ImageTexture>>& keep)
{
	if (!spr) return RID();
	if (auto* gs = dynamic_cast<GodotSprite2D*>(spr.get())) {
		const ie::PixelFormat& fmt = gs->Format();
		const ie::Palette* pal = fmt.palette.get();
		const ie::MurmurHash version = pal ? pal->GetVersion() : ie::MurmurHash();
		if (gs->texture.get().is_null() || gs->madeGeneration != *gs->generation || gs->madePalette != pal
		    || gs->madeVersion != version || gs->madeKey != fmt.ColorKey || gs->madeHasKey != fmt.HasColorKey) {
			// a new texture, not an update: draws already recorded this frame keep the old one
			gs->texture.get() = MakeTexture(gs->Frame.w, gs->Frame.h, SpriteRGBA(*gs));
			gs->madeGeneration = *gs->generation;
			gs->madePalette = pal;
			gs->madeVersion = version;
			gs->madeKey = fmt.ColorKey;
			gs->madeHasKey = fmt.HasColorKey;
		}
		keep.push_back(gs->texture.get());
		return gs->texture.get()->get_rid();
	}
	if (auto* bs = dynamic_cast<ie::Sprite*>(spr.get())) {
		if (!bs->factory) {
			ReportOnce("a tile sprite in the GUI");
			return RID();
		}
		// one texture per BAM frame and palette
		using Cache = std::map<std::pair<const ie::AnimationFactory*, uint32_t>, std::map<const ie::Palette*, BamTexture>>;
		static Cache& cache = *new Cache; // never destroyed: textures outlive no rendering server
		const ie::Palette* pal = bs->Format().palette ? bs->Format().palette.get() : bs->GetPalette().get();
		const ie::MurmurHash version = pal ? pal->GetVersion() : ie::MurmurHash();
		BamTexture& t = cache[{ bs->factory, bs->frame }][pal];
		if (t.texture.get().is_null() || t.version != version) {
			const ie::Image& img = bs->factory->FrameImage(bs->frame);
			t.texture.get() = MakeTexture(img.width, img.height, BamFrameRGBA(*bs));
			t.version = version;
		}
		keep.push_back(t.texture.get());
		return t.texture.get()->get_rid();
	}
	ReportOnce("a sprite without pixels");
	return RID();
}

// ---------------------------------------------------------------- buffers

// one draw on a buffer, in the buffer's own coordinates
struct DrawCmd {
	enum Kind { Texture, Rect, Line } kind = Rect;
	RID material;
	RID texture;
	godot::Rect2 dst; // Texture: may have negative size (mirrored); Rect: filled
	godot::Rect2 src;
	godot::Vector2 from, to; // Line
	godot::Color color { 1, 1, 1, 1 };
};

// GemRB SDLTextureVideoBuffer: a target texture that keeps its pixels until cleared
class GodotVideoBuffer final : public ie::VideoBuffer {
public:
	GodotVideoBuffer(const ie::Region& r, RID parentViewport)
		: VideoBuffer(r)
	{
		viewport = RS()->viewport_create();
		RS()->viewport_set_size(viewport, std::max(1, r.w), std::max(1, r.h));
		RS()->viewport_set_disable_3d(viewport, true);
		RS()->viewport_set_transparent_background(viewport, true);
		RS()->viewport_set_default_canvas_item_texture_filter(viewport, RenderingServer::CANVAS_ITEM_TEXTURE_FILTER_NEAREST);
		RS()->viewport_set_update_mode(viewport, RenderingServer::VIEWPORT_UPDATE_DISABLED);
		if (parentViewport.is_valid()) RS()->viewport_set_parent_viewport(viewport, parentViewport);
		RS()->viewport_set_active(viewport, true);
		canvas = RS()->canvas_create();
		RS()->viewport_attach_canvas(viewport, canvas);
		texture = RS()->viewport_get_texture(viewport);
	}
	~GodotVideoBuffer() noexcept override
	{
		if (!gAlive) {
			new std::vector<godot::Ref<godot::ImageTexture>>(std::move(keep)); // left to the exit
			new std::vector<godot::Ref<godot::ImageTexture>>(std::move(rendering));
			return;
		}
		for (const RID& it : items) RS()->free_rid(it);
		RS()->free_rid(canvas);
		RS()->free_rid(viewport);
	}

	void Clear(const ie::Region& rgn) override
	{
		if (rgn.x <= 0 && rgn.y <= 0 && rgn.x + rgn.w >= rect.w && rgn.y + rgn.h >= rect.h) {
			cmds.clear();
			keep.clear();
			clearAll = true;
			return;
		}
		DrawCmd c;
		c.kind = DrawCmd::Rect;
		c.material = Material(Blend::Clear, 0, 1, 1);
		c.dst = godot::Rect2(rgn.x, rgn.y, rgn.w, rgn.h);
		c.color = godot::Color(0, 0, 0, 0);
		cmds.push_back(c);
	}

	void CopyPixels(const ie::Region&, const void*, const int*, ...) override
	{
		ReportOnce("VideoBuffer::CopyPixels (movies)");
	}

	bool RenderOnDisplay(void* display) const override
	{
		auto* screen = static_cast<RID*>(display);
		// SDL_RenderCopy with SDL_BLENDMODE_BLEND at the buffer's origin
		RS()->canvas_item_add_texture_rect(*screen, godot::Rect2(rect.x, rect.y, rect.w, rect.h), texture);
		return true;
	}

	// hand this frame's draws to the viewport, which renders them once on top of what it holds
	void Flush()
	{
		if (cmds.empty() && !clearAll) return;
		const godot::Vector2i size(rect.w, rect.h);
		if (size != lastSize) {
			RS()->viewport_set_size(viewport, std::max(1, size.x), std::max(1, size.y));
			lastSize = size;
		}
		size_t used = 0;
		RID current;
		RID currentMaterial;
		for (const DrawCmd& c : cmds) {
			if (!current.is_valid() || c.material != currentMaterial) {
				if (used == items.size()) {
					RID it = RS()->canvas_item_create();
					RS()->canvas_item_set_parent(it, canvas);
					items.push_back(it);
				}
				current = items[used];
				RS()->canvas_item_clear(current);
				RS()->canvas_item_set_draw_index(current, int(used));
				RS()->canvas_item_set_material(current, c.material);
				RS()->canvas_item_set_visible(current, true);
				currentMaterial = c.material;
				++used;
			}
			switch (c.kind) {
				case DrawCmd::Texture:
					RS()->canvas_item_add_texture_rect_region(current, c.dst, c.texture, c.src, c.color, false, true);
					break;
				case DrawCmd::Rect:
					RS()->canvas_item_add_rect(current, c.dst, c.color);
					break;
				case DrawCmd::Line:
					RS()->canvas_item_add_line(current, c.from, c.to, c.color, -1.0, false);
					break;
			}
		}
		for (size_t i = used; i < items.size(); ++i) {
			RS()->canvas_item_clear(items[i]);
			RS()->canvas_item_set_visible(items[i], false);
		}
		RS()->viewport_set_clear_mode(viewport, clearAll ? RenderingServer::VIEWPORT_CLEAR_ONLY_NEXT_FRAME : RenderingServer::VIEWPORT_CLEAR_NEVER);
		RS()->viewport_set_update_mode(viewport, RenderingServer::VIEWPORT_UPDATE_ONCE);
		// the textures drawn now stay alive until the next flush, after this render
		rendering.swap(keep);
		keep.clear();
		cmds.clear();
		clearAll = false;
	}

	RID viewport;
	RID canvas;
	RID texture;
	std::vector<RID> items;
	std::vector<DrawCmd> cmds;
	std::vector<godot::Ref<godot::ImageTexture>> keep, rendering;
	godot::Vector2i lastSize { -1, -1 };
	bool clearAll = true; // a new target starts transparent
};

godot::Color ToGodot(const ie::Color& c)
{
	return godot::Color(c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f);
}

int GreyMode(ie::BlitFlags flags)
{
	if (flags & ie::BlitFlags::GREY) return 1;
	if (flags & ie::BlitFlags::SEPIA) return 2;
	return 0;
}

// Cohen-Sutherland, so lines respect the clip as SDL_RenderSetClipRect makes them
bool ClipLine(float& x0, float& y0, float& x1, float& y1, const ie::Region& r)
{
	const float xmin = float(r.x), ymin = float(r.y), xmax = float(r.x + r.w - 1), ymax = float(r.y + r.h - 1);
	auto code = [&](float x, float y) {
		int c = 0;
		if (x < xmin) c |= 1; else if (x > xmax) c |= 2;
		if (y < ymin) c |= 4; else if (y > ymax) c |= 8;
		return c;
	};
	int c0 = code(x0, y0), c1 = code(x1, y1);
	for (int guard = 0; guard < 8; ++guard) {
		if (!(c0 | c1)) return true;
		if (c0 & c1) return false;
		const int c = c0 ? c0 : c1;
		float x = 0, y = 0;
		if (c & 8) { x = x0 + (x1 - x0) * (ymax - y0) / (y1 - y0); y = ymax; }
		else if (c & 4) { x = x0 + (x1 - x0) * (ymin - y0) / (y1 - y0); y = ymin; }
		else if (c & 2) { y = y0 + (y1 - y0) * (xmax - x0) / (x1 - x0); x = xmax; }
		else { y = y0 + (y1 - y0) * (xmin - x0) / (x1 - x0); x = xmin; }
		if (c == c0) { x0 = x; y0 = y; c0 = code(x0, y0); }
		else { x1 = x; y1 = y; c1 = code(x1, y1); }
	}
	return false;
}

} // namespace

GodotVideo::GodotVideo()
{
	static bool registered = false;
	if (!registered) std::atexit(MarkExit);
	registered = true;
}

GodotVideo::~GodotVideo() noexcept
{
	DestroyBuffers();
	if (gAlive && screenItem.is_valid() && RS()) RS()->free_rid(screenItem);
}

void GodotVideo::SetScreenSize(const ie::Size& s)
{
	screenSize = s;
	SetScreenClip(nullptr);
}

void GodotVideo::AttachScreen(RID parentItem, RID viewport)
{
	mainViewport = viewport;
	if (!screenItem.is_valid()) screenItem = RS()->canvas_item_create();
	RS()->canvas_item_set_parent(screenItem, parentItem);
	RS()->canvas_item_set_default_texture_filter(screenItem, RenderingServer::CANVAS_ITEM_TEXTURE_FILTER_NEAREST);
	for (ie::VideoBuffer* b : buffers) {
		RS()->viewport_set_parent_viewport(static_cast<GodotVideoBuffer*>(b)->viewport, viewport);
	}
}

int GodotVideo::Init()
{
	return GEM_OK;
}

int GodotVideo::CreateDriverDisplay(const char*, bool)
{
	return GEM_OK;
}

bool GodotVideo::SetFullscreenMode(bool set)
{
	fullscreen = set;
	return true;
}

int GodotVideo::GetDisplayRefreshRate() const
{
	return 60;
}

int GodotVideo::GetVirtualRefreshCap() const
{
	return 0; // no cap: Godot's own frame pacing
}

void GodotVideo::SetGamma(int newBrightness, int newContrast)
{
	// SDL20VideoDriver::SetGamma: "Steps chosen empirically to give ranges close to originals."
	brightness = 1.0f + float(newBrightness) * 0.0015f;
	contrast = 1.0f + float(newContrast) * 0.05f;
}

ie::VideoBuffer* GodotVideo::NewVideoBuffer(const ie::Region& r, BufferFormat fmt)
{
	if (fmt == BufferFormat::YV12 || fmt == BufferFormat::RGBPAL8 || fmt == BufferFormat::RGB555) {
		ReportOnce("movie buffer formats");
	}
	return new GodotVideoBuffer(r, mainViewport);
}

void GodotVideo::SwapBuffers(VideoBuffers& drawn)
{
	for (ie::VideoBuffer* b : buffers) {
		static_cast<GodotVideoBuffer*>(b)->Flush();
	}
	if (!screenItem.is_valid()) return;
	RS()->canvas_item_clear(screenItem);
	for (ie::VideoBuffer* b : drawn) {
		b->RenderOnDisplay(&screenItem);
	}
}

// SDL_CreateRGBSurfaceFrom works the shifts and losses out from the masks; a PixelFormat
// made from masks alone (PLTImporter's) has them at 0
static ie::PixelFormat WithShifts(ie::PixelFormat fmt)
{
	if (fmt.Bpp <= 1) return fmt;
	auto fill = [](uint32_t mask, uint8_t& shift, uint8_t& loss) {
		if (!mask) {
			shift = 0;
			loss = 8;
			return;
		}
		shift = uint8_t(std::countr_zero(mask));
		loss = uint8_t(8 - std::min(8, std::popcount(mask)));
	};
	if (fmt.Rshift || fmt.Gshift || fmt.Bshift || fmt.Ashift) return fmt;
	fill(fmt.Rmask, fmt.Rshift, fmt.Rloss);
	fill(fmt.Gmask, fmt.Gshift, fmt.Gloss);
	fill(fmt.Bmask, fmt.Bshift, fmt.Bloss);
	fill(fmt.Amask, fmt.Ashift, fmt.Aloss);
	return fmt;
}

ie::Holder<ie::Sprite2D> GodotVideo::CreateSprite(const ie::Region& r, void* pixels, const ie::PixelFormat& fmt)
{
	return std::make_shared<GodotSprite2D>(r, pixels, WithShifts(fmt));
}

ie::Region GodotVideo::CurrentRenderClip() const
{
	if (!drawingBuffer) return ie::Region();
	return screenClip.Intersect(ie::Region(ie::Point(), drawingBuffer->Size()));
}

void GodotVideo::BlitTexture(RID tex, const ie::Region& srcIn, const ie::Region& dst, ie::BlitFlags flags, const ie::Color* tint)
{
	if (!drawingBuffer || !tex.is_valid()) return;
	using ie::BlitFlags;
	// SDL clips to the render clip; the visible part of dst takes the matching part of src,
	// counted from the other side where the blit is mirrored
	const ie::Region clip = CurrentRenderClip();
	const ie::Region d = dst.Intersect(clip);
	if (d.w <= 0 || d.h <= 0 || srcIn.w <= 0 || srcIn.h <= 0) return;
	const float sx = float(srcIn.w) / float(dst.w);
	const float sy = float(srcIn.h) / float(dst.h);
	const bool mx = flags & BlitFlags::MIRRORX;
	const bool my = flags & BlitFlags::MIRRORY;
	const float offL = float(d.x - dst.x), offR = float((dst.x + dst.w) - (d.x + d.w));
	const float offT = float(d.y - dst.y), offB = float((dst.y + dst.h) - (d.y + d.h));
	godot::Rect2 src(srcIn.x + (mx ? offR : offL) * sx, srcIn.y + (my ? offB : offT) * sy, d.w * sx, d.h * sy);
	godot::Rect2 out(d.x, d.y, d.w, d.h);
	if (mx) {
		out.position.x += out.size.x;
		out.size.x = -out.size.x;
	}
	if (my) {
		out.position.y += out.size.y;
		out.size.y = -out.size.y;
	}

	// RenderCopyShaded: alpha from ALPHA_MOD, halved by HALFTRANS; color from COLOR_MOD
	uint8_t alpha = 255;
	if ((flags & BlitFlags::ALPHA_MOD) && tint) alpha = tint->a;
	if (flags & BlitFlags::HALFTRANS) alpha /= 2;
	ie::Color mod(255, 255, 255, alpha);
	if ((flags & BlitFlags::COLOR_MOD) && tint) {
		mod.r = tint->r;
		mod.g = tint->g;
		mod.b = tint->b;
	}
	if (flags & BlitFlags::STENCIL_MASK) ReportOnce("stencilled blits outside the map");

	DrawCmd c;
	c.kind = DrawCmd::Texture;
	c.material = Material(BlendFor(flags), GreyMode(flags), brightness, contrast);
	c.texture = tex;
	c.dst = out;
	c.src = src;
	c.color = ToGodot(mod);
	static_cast<GodotVideoBuffer*>(drawingBuffer)->cmds.push_back(c);
}

void GodotVideo::BlitSprite(const ie::Holder<ie::Sprite2D>& spr, const ie::Region& src, ie::Region dst, ie::BlitFlags flags, ie::Color tint)
{
	if (!spr || !drawingBuffer) return;
	// SDLVideoDriver::BlitSprite
	dst.x -= spr->Frame.x;
	dst.y -= spr->Frame.y;
	RID tex = SpriteTexture(spr, static_cast<GodotVideoBuffer*>(drawingBuffer)->keep);
	BlitTexture(tex, src, dst, flags, &tint);
}

void GodotVideo::BlitGameSprite(const ie::Holder<ie::Sprite2D>& spr, const ie::Point& p, ie::BlitFlags flags, ie::Color tint)
{
	if (!spr || !drawingBuffer) return;
	// SDLVideoDriver::BlitGameSprite
	ie::Region srect(ie::Point(0, 0), spr->Frame.size);
	ie::Region drect(p - spr->Frame.origin, spr->Frame.size);
	RID tex = SpriteTexture(spr, static_cast<GodotVideoBuffer*>(drawingBuffer)->keep);
	BlitTexture(tex, srect, drect, flags, &tint);
}

void GodotVideo::BlitVideoBuffer(const ie::VideoBufferPtr& buf, const ie::Point& p, ie::BlitFlags flags, ie::Color tint)
{
	if (!buf) return;
	// SDL20VideoDriver::BlitVideoBuffer
	const ie::Region& r = buf->Rect();
	const ie::Point origin = r.origin + p;
	BlitTexture(static_cast<GodotVideoBuffer&>(*buf).texture, ie::Region(0, 0, r.w, r.h), ie::Region(origin, r.size), flags, &tint);
}

void GodotVideo::BlitVideoBufferFully(const ie::VideoBufferPtr& buf, ie::BlitFlags flags, ie::Color tint)
{
	if (!buf || !drawingBuffer) return;
	// SDL20VideoDriver::BlitVideoBufferFully
	BlitTexture(static_cast<GodotVideoBuffer&>(*buf).texture, buf->Rect(), drawingBuffer->Rect(), flags, &tint);
}

ie::Holder<ie::Sprite2D> GodotVideo::GetScreenshot(ie::Region r, const ie::VideoBufferPtr& buf)
{
	// SDL20VideoDriver::GetScreenshot reads the render target back. Here every window and
	// the area view are composed by Godot into the main viewport, so its last frame is read
	// back: a window's buffer (the game window, for save previews) is cut out of it at the
	// buffer's place. Godot composes the frame, so windows above the area show too.
	ie::Region src = r;
	if (buf) {
		src.x += buf->Rect().x;
		src.y += buf->Rect().y;
	}
	if (src.w <= 0) src.w = screenSize.w;
	if (src.h <= 0) src.h = screenSize.h;
	const int w = src.w;
	const int h = src.h;
	uint8_t* px = static_cast<uint8_t*>(calloc(size_t(w) * size_t(h), 4));
	static const ie::PixelFormat rgba(0, 0, 0, 0, 0, 8, 16, 24, 0x000000FF, 0x0000FF00, 0x00FF0000, 0xFF000000, 4, 32, 0, false, false, nullptr);

	godot::Ref<godot::Image> img;
	if (mainViewport.is_valid()) {
		// a window's own picture (the game window, for save previews) is the area without
		// the GUI on it, as GemRB draws that window alone: draw one frame with the GUI hidden
		const bool alone = buf && screenItem.is_valid();
		if (alone) {
			RS()->canvas_item_set_visible(screenItem, false);
			RS()->force_draw(false);
		}
		RID tex = RS()->viewport_get_texture(mainViewport);
		if (tex.is_valid()) img = RS()->texture_2d_get(tex);
		if (alone) RS()->canvas_item_set_visible(screenItem, true);
	}
	if (img.is_valid() && !img->is_empty()) {
		img->convert(godot::Image::FORMAT_RGBA8);
		// the viewport may be larger than the game's screen (window scaling)
		const float sx = float(img->get_width()) / float(std::max(1, screenSize.w));
		const float sy = float(img->get_height()) / float(std::max(1, screenSize.h));
		for (int y = 0; y < h; ++y) {
			const int iy = std::clamp(int(float(src.y + y) * sy), 0, img->get_height() - 1);
			for (int x = 0; x < w; ++x) {
				const int ix = std::clamp(int(float(src.x + x) * sx), 0, img->get_width() - 1);
				const godot::Color c = img->get_pixel(ix, iy);
				uint8_t* p = px + (size_t(y) * w + x) * 4;
				p[0] = uint8_t(c.get_r8());
				p[1] = uint8_t(c.get_g8());
				p[2] = uint8_t(c.get_b8());
				p[3] = 0xff;
			}
		}
	} else {
		ReportOnce("GetScreenshot without a rendered frame");
	}
	return CreateSprite(ie::Region(0, 0, w, h), px, rgba);
}

void GodotVideo::DrawRawGeometry(const std::vector<float>&, const std::vector<ie::Color>&, ie::BlitFlags)
{
	ReportOnce("DrawRawGeometry (the fog is IEArea's)");
}

// SDL20VideoDriver::UpdateRenderTarget: shapes blend only with BLENDED or MOD
static RID ShapeMaterial(ie::BlitFlags flags, float b, float c)
{
	Blend blend = Blend::None;
	if (flags & ie::BlitFlags::BLENDED) blend = Blend::Mix;
	else if (flags & ie::BlitFlags::MOD) blend = Blend::Mul;
	return Material(blend, 0, b, c);
}

void GodotVideo::DrawRectImp(const ie::Region& rgn, const ie::Color& color, bool fill, ie::BlitFlags flags)
{
	if (!drawingBuffer) return;
	auto& cmds = static_cast<GodotVideoBuffer*>(drawingBuffer)->cmds;
	const ie::Region clip = CurrentRenderClip();
	DrawCmd c;
	c.kind = DrawCmd::Rect;
	c.material = ShapeMaterial(flags, brightness, contrast);
	c.color = ToGodot(color);
	auto add = [&](const ie::Region& r) {
		const ie::Region v = r.Intersect(clip);
		if (v.w <= 0 || v.h <= 0) return;
		c.dst = godot::Rect2(v.x, v.y, v.w, v.h);
		cmds.push_back(c);
	};
	if (fill) {
		add(rgn);
		return;
	}
	// SDL_RenderDrawRect: a one pixel border inside the rectangle
	if (rgn.w <= 0 || rgn.h <= 0) return;
	add(ie::Region(rgn.x, rgn.y, rgn.w, 1));
	if (rgn.h > 1) add(ie::Region(rgn.x, rgn.y + rgn.h - 1, rgn.w, 1));
	if (rgn.h > 2) {
		add(ie::Region(rgn.x, rgn.y + 1, 1, rgn.h - 2));
		if (rgn.w > 1) add(ie::Region(rgn.x + rgn.w - 1, rgn.y + 1, 1, rgn.h - 2));
	}
}

void GodotVideo::DrawPointImp(const ie::BasePoint& p, const ie::Color& color, ie::BlitFlags flags)
{
	DrawRectImp(ie::Region(p.x, p.y, 1, 1), color, true, flags);
}

void GodotVideo::DrawPointsImp(const std::vector<ie::BasePoint>& points, const ie::Color& color, ie::BlitFlags flags)
{
	for (const ie::BasePoint& p : points) {
		DrawRectImp(ie::Region(p.x, p.y, 1, 1), color, true, flags);
	}
}

void GodotVideo::DrawCircleImp(const ie::Point& origin, uint16_t r, const ie::Color& color, ie::BlitFlags flags)
{
	// SDLVideoDriver::DrawCircleImp
	DrawPointsImp(ie::PlotCircle(origin, r, 0xff), color, flags);
}

void GodotVideo::DrawEllipseImp(const ie::Region& rect, const ie::Color& color, ie::BlitFlags flags)
{
	// SDLVideoDriver::DrawEllipseImp
	DrawPointsImp(ie::PlotEllipse(rect), color, flags);
}

void GodotVideo::DrawLineImp(const ie::BasePoint& p1, const ie::BasePoint& p2, const ie::Color& color, ie::BlitFlags flags)
{
	if (!drawingBuffer) return;
	float x0 = float(p1.x), y0 = float(p1.y), x1 = float(p2.x), y1 = float(p2.y);
	if (!ClipLine(x0, y0, x1, y1, CurrentRenderClip())) return;
	DrawCmd c;
	if (x0 == x1 || y0 == y1) {
		// straight lines as rectangles cover exactly the pixels SDL_RenderDrawLine does
		c.kind = DrawCmd::Rect;
		const float l = std::min(x0, x1), t = std::min(y0, y1);
		c.dst = godot::Rect2(l, t, std::abs(x1 - x0) + 1, std::abs(y1 - y0) + 1);
	} else {
		c.kind = DrawCmd::Line;
		c.from = godot::Vector2(x0 + 0.5f, y0 + 0.5f);
		c.to = godot::Vector2(x1 + 0.5f, y1 + 0.5f);
	}
	c.material = ShapeMaterial(flags, brightness, contrast);
	c.color = ToGodot(color);
	static_cast<GodotVideoBuffer*>(drawingBuffer)->cmds.push_back(c);
}

void GodotVideo::DrawLinesImp(const std::vector<ie::Point>& points, const ie::Color& color, ie::BlitFlags flags)
{
	for (size_t i = 1; i < points.size(); ++i) {
		DrawLineImp(points[i - 1], points[i], color, flags);
	}
}

void GodotVideo::DrawPolygonImp(const ie::Gem_Polygon* poly, const ie::Point& origin, const ie::Color& color, bool fill, ie::BlitFlags flags)
{
	if (!poly) return;
	// SDL20VideoDriver::DrawPolygonImp
	if (fill) {
		for (const auto& lineSegments : poly->rasterData) {
			for (const auto& segment : lineSegments) {
				DrawLineImp(segment.first + origin, segment.second + origin, color, flags);
			}
		}
		return;
	}
	std::vector<ie::Point> points;
	points.reserve(poly->Count() + 1);
	for (const ie::Point& v : poly->vertices) {
		points.push_back(v - poly->BBox.origin + origin);
	}
	if (!points.empty()) points.push_back(points[0]);
	DrawLinesImp(points, color, flags);
}
