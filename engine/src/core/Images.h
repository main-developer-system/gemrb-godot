// SPDX-License-Identifier: GPL-2.0-or-later
// Image formats: GemRB plugins BAMImporter, MOSImporter, TISImporter, BMPImporter,
// core/Palette, core/Video/RLE.h, core/AnimationFactory.
//
// Paletted images stay 8-bit (one byte per pixel) all the way to the GPU, where a
// palette lookup shader expands them. That keeps memory at 1/4 of RGBA and makes
// GemRB's palette effects (tints, gradients, recolors) cheap per-draw operations.
#pragma once

#include "DataStream.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace ie {

struct Color {
	uint8_t r = 0, g = 0, b = 0, a = 0;
	constexpr Color() noexcept = default;
	constexpr Color(uint8_t r_, uint8_t g_, uint8_t b_, uint8_t a_) noexcept : r(r_), g(g_), b(b_), a(a_) {}
	bool operator==(const Color& o) const { return r == o.r && g == o.g && b == o.b && a == o.a; }
};
constexpr Color ColorGreen { 0, 0xff, 0, 0xff }; // GemRB ColorGreen, the classic IE key
constexpr Color ColorBlack { 0, 0, 0, 0xff };

// GemRB core/Palette. GemRB compares palettes by a hash of their colors; we compare
// the colors. `version` grows on every change so GPU copies know when to re-upload.
struct Palette {
	using Colors = std::array<Color, 256>;
	Colors colors {};
	uint32_t version = 0;

	bool operator==(const Palette& o) const noexcept { return colors == o.colors; }
	bool operator!=(const Palette& o) const noexcept { return !(*this == o); }
	Colors::const_iterator cbegin() const noexcept { return colors.cbegin(); }
	Colors::const_iterator cend() const noexcept { return colors.cend(); }
	const Color& operator[](size_t pos) const { return colors[pos]; }
	const Color* ColorData() const { return colors.data(); }
	const Color& GetColorAt(size_t pos) const { return colors[pos]; }
	template<class It>
	void CopyColors(size_t offset, It begin, It end) { std::copy(begin, end, colors.begin() + offset); ++version; }
	void CopyColors(const Colors& c) { colors = c; ++version; }
	void SetColor(size_t i, const Color& c) { colors[i] = c; ++version; }
	void TranslucentShadowColor(bool enable)
	{
		Color s = colors[1];
		s.a = enable ? 128 : 255;
		if (!(s == colors[1])) SetColor(1, s);
	}
};

// A decoded image. Either paletted (indices + palette) or RGBA8.
struct Image {
	int width = 0, height = 0;
	int xpos = 0, ypos = 0; // anchor (BAM frame center offset), 0 elsewhere
	bool paletted = false;
	std::vector<uint8_t> pixels; // paletted: w*h indices; else w*h*4 RGBA
	std::shared_ptr<const Palette> palette;
	bool hasColorKey = false;
	uint8_t colorKey = 0;

	// Expand to RGBA8; the color key (if any) becomes fully transparent.
	std::vector<uint8_t> ToRGBA() const;
};

// GemRB Video/RLE.h DecodeRLEData: runs of the color key are (key, count-1).
std::vector<uint8_t> DecodeRLE(const uint8_t* src, size_t srcLen, int w, int h, uint8_t colorKey);

// Inflate the BAMC/MOSC wrapper ("....V1  ", u32 length, zlib data) into a plain stream.
std::unique_ptr<DataStream> DecompressCV1(DataStream& str);

class BamFile {
public:
	struct Frame { int w = 0, h = 0, x = 0, y = 0; bool rle = false; uint32_t offset = 0; };
	struct Cycle { uint16_t count = 0, first = 0; };

	bool Open(DataStream& str);
	size_t FrameCount() const { return frames.size(); }
	size_t CycleCount() const { return cycles.size(); }
	const Frame& FrameInfo(size_t i) const { return frames[i]; }
	uint16_t CycleSize(size_t cycle) const { return cycle < cycles.size() ? cycles[cycle].count : 0; }
	// Frame index of the n-th frame in a cycle, through the frame lookup table.
	int CycleFrame(size_t cycle, size_t n) const;
	Image GetFrame(size_t index) const;
	const std::shared_ptr<const Palette>& GetPalette() const { return palette; }
	uint8_t ColorKey() const { return compressedColorIndex; }
	bool IsV2() const { return v2; }

private:
	std::unique_ptr<DataStream> owned; // decompressed BAMC
	DataStream* str = nullptr;
	std::unique_ptr<DataStream> view;
	bool v2 = false;
	uint8_t compressedColorIndex = 0;
	std::vector<Frame> frames;
	std::vector<Cycle> cycles;
	std::vector<uint16_t> flt;
	std::shared_ptr<const Palette> palette;
};

class MosFile {
public:
	bool Open(DataStream& str);
	Image GetImage() const; // RGBA, MOS V1 blocks each have their own palette
	int Width() const { return w; }
	int Height() const { return h; }

private:
	std::unique_ptr<DataStream> data;
	int w = 0, h = 0, cols = 0, rows = 0;
	uint32_t blockSize = 64, palOffset = 0;
	bool v2 = false;
};

class TisFile {
public:
	// A TIS from a BIF has no header; GemRB detects that by the missing "TIS" magic.
	bool Open(std::unique_ptr<DataStream> str);
	uint32_t TileCount() const;
	Image GetTile(uint32_t index) const; // 64x64 paletted, green key resolved
	bool IsPVR() const { return pvr; }

private:
	std::unique_ptr<DataStream> str;
	uint32_t headerShift = 0, tileSize = 64, sectionLen = 0x1400, count = 0;
	bool pvr = false;
};

class BmpFile {
public:
	bool Open(DataStream& str);
	Image GetImage() const; // 8/4-bit paletted (index 0 green => key), or RGBA
	int BitCount() const { return bitCount; }
	// GemRB uses BMPs as data maps (search, height, light): raw index access.
	uint8_t GetIndex(int x, int y) const;

private:
	Image img;
	int bitCount = 0;
};

} // namespace ie
