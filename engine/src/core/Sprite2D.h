// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Sprite2D.h. GemRB's Sprite2D holds an image's pixels for its video
// driver; ours draws through Godot, and BAM frames are Animation.h's Sprite. Until the
// GUI toolkit (stage 10) gives Sprite2D its full body, it carries only its frame, so
// ported code can hold Holder<Sprite2D> and read image sizes while the code that draws
// with one waits in deferred/.
#pragma once

#include "Holder.h"
#include "Region.h"

#include <cstdint>

namespace ie {

// GemRB Sprite2D.h
// Note: not all these flags make sense together.
// Specifically: BlitFlags::GREY overrides BlitFlags::SEPIA
enum BlitFlags : uint32_t {
	NONE = 0,
	HALFTRANS = 2,
	// blend modes are mutually exclusive
	BLENDED = 8, // dstRGB = (srcRGB * srcA) + (dstRGB * (1-srcA)), dstA = srcA + (dstA * (1-srcA))
	ADD = 0x10, //  dstRGB = (srcRGB * srcA) + dstRGB
	MOD = 0x20, // dstRGB = srcRGB * dstRGB
	MUL = 0x40, // dstRGBA = (srcRGBA * dstRGBA) + (dstRGBA * (1 - srcA))
	ONE_MINUS_DST = 0x80, // dstRGBA = (srcRGBA * (1 - dstRGBA)) + (dstRGBA)
	DST = 0x100, // dstRGBA = (srcRGBA * dstRGBA) + (dstRGBA)
	SRC = 0x200, // dstRGBA = (srcRGBA * srcRGBA) + (dstRGBA)
	BLEND_MASK = BLENDED | ADD | MOD | MUL | ONE_MINUS_DST | DST | SRC,
	// color/alpha mod applies to color param
	COLOR_MOD = 0x1000, // srcC = srcC * (color / 255)
	ALPHA_MOD = 0x2000, // srcA = srcA * (alpha / 255)
	MIRRORX = 0x10000,
	MIRRORY = 0x20000,
	GREY = 0x80000, // timestop palette
	SEPIA = 0x02000000, // dream scene palette
	// stencil flags operate on the stencil buffer
	STENCIL_ALPHA = 0x00800000, // blend with the stencil buffer using the stencil's alpha channel as the stencil
	STENCIL_RED = 0x01000000, // blend with the stencil buffer using the stencil's r channel as the stencil
	STENCIL_GREEN = 0x08000000, // blend with the stencil buffer using the stencil's g channel as the stencil
	STENCIL_BLUE = 0x20000000, // blend with the stencil buffer using the stencil's b channel as the stencil
	STENCIL_DITHER = 0x10000000, // use dithering instead of transpanency. only affects stencil values of 128.
	STENCIL_MASK = STENCIL_ALPHA | STENCIL_RED | STENCIL_GREEN | STENCIL_BLUE | STENCIL_DITHER
};

// GemRB Sprite2D, the part the game state reads: an image's frame (its size and, for
// BAM frames, the anchor). The pixels stay with Godot; the rest of GemRB's Sprite2D
// arrives with the GUI toolkit (stage 10).
class Sprite2D {
public:
	Region Frame;

	Sprite2D() noexcept = default;
	explicit Sprite2D(const Region& frame) noexcept : Frame(frame) {}
	virtual ~Sprite2D() noexcept = default;

	// GemRB Sprite2D::HasTransparency / IsPixelTransparent: GUI hit tests on view backgrounds
	// (View::HitTest). Godot holds the pixels here; the sprite kinds that know theirs override
	// these. The base answers as an opaque image would.
	virtual bool HasTransparency() const noexcept { return false; }
	virtual bool IsPixelTransparent(const Point&) const noexcept { return false; }
};

} // namespace ie
