// SPDX-License-Identifier: GPL-2.0-or-later
#include "Images.h"

#include "Log.h"

#include <algorithm>
#include <zlib.h>

namespace ie {

std::vector<uint8_t> Image::ToRGBA() const
{
	if (!paletted) return pixels;
	std::vector<uint8_t> out(size_t(width) * height * 4);
	const Palette* pal = palette.get();
	for (size_t i = 0; i < pixels.size(); ++i) {
		uint8_t idx = pixels[i];
		Color c = pal ? (*pal)[idx] : Color { idx, idx, idx, 255 };
		if (hasColorKey && idx == colorKey) c.a = 0;
		out[i * 4 + 0] = c.r;
		out[i * 4 + 1] = c.g;
		out[i * 4 + 2] = c.b;
		out[i * 4 + 3] = c.a;
	}
	return out;
}

std::vector<uint8_t> DecodeRLE(const uint8_t* p, size_t srcLen, int w, int h, uint8_t colorKey)
{
	size_t pixelCount = size_t(w) * h;
	std::vector<uint8_t> buffer(pixelCount, colorKey);
	const uint8_t* end = p + srcLen;
	size_t transQueue = 0;
	for (size_t i = 0; i < pixelCount;) {
		if (transQueue) {
			i += transQueue; // already filled with the key
			transQueue = 0;
		} else {
			if (p >= end) break; // truncated data: GemRB would read past; we stop safely
			uint8_t px = *p++;
			if (px == colorKey) {
				if (p >= end) break;
				transQueue = std::min<size_t>(1 + *p++, pixelCount - i);
			} else {
				buffer[i++] = px;
			}
		}
	}
	return buffer;
}

std::unique_ptr<DataStream> DecompressCV1(DataStream& str)
{
	// GemRB ImageMgr DecompressStream: caller has read the 8-byte signature.
	uint32_t length;
	if (!str.ReadU32(length)) return nullptr;
	std::string out(length, '\0');
	uLongf destLen = length;
	size_t avail = str.Size() - str.Tell();
	if (uncompress(reinterpret_cast<Bytef*>(&out[0]), &destLen, str.Ptr(), uLong(avail)) != Z_OK) return nullptr;
	out.resize(destLen);
	size_t n = out.size();
	return std::make_unique<DataStream>(OwnBytes(std::move(out)), 0, n, str.filename);
}

static void ReadBGRAPalette(DataStream& s, Palette& pal, bool zeroAlphaIsOpaque)
{
	Palette::Colors colors {};
	for (auto& c : colors) {
		uint8_t bgra[4] = {};
		s.Read(bgra, 4);
		c.b = bgra[0];
		c.g = bgra[1];
		c.r = bgra[2];
		c.a = zeroAlphaIsOpaque ? (bgra[3] ? bgra[3] : 255) : 255;
	}
	pal.CopyColors(colors);
}

// ---------------------------------------------------------------- BAM

bool BamFile::Open(DataStream& in)
{
	str = &in;
	char sig[8];
	if (!str->Read(sig, 8)) return false;
	if (std::memcmp(sig, "BAMCV1  ", 8) == 0) {
		owned = DecompressCV1(*str);
		if (!owned) return false;
		str = owned.get();
		if (!str->Read(sig, 8)) return false;
	}
	if (std::memcmp(sig, "BAM V2  ", 8) == 0) {
		v2 = true;
	} else if (std::memcmp(sig, "BAM V1  ", 8) != 0) {
		return false;
	}
	if (v2) {
		// TODO(port, roadmap 14): BAM V2 frames come from PVRZ pages (EE only).
		Log(LogLevel::Warning, "BAMImporter", "BAM V2 (PVRZ) not supported yet: " + str->filename);
		return false;
	}
	uint16_t frameCount;
	uint8_t cycleCount;
	uint32_t framesOffset, paletteOffset, fltOffset;
	if (!str->ReadU16(frameCount) || !str->ReadU8(cycleCount) || !str->ReadU8(compressedColorIndex) ||
	    !str->ReadU32(framesOffset) || !str->ReadU32(paletteOffset) || !str->ReadU32(fltOffset)) return false;

	frames.resize(frameCount);
	cycles.resize(cycleCount);
	if (!str->Seek(framesOffset)) return false;
	for (auto& f : frames) {
		uint16_t w, h;
		int16_t x, y;
		uint32_t offset;
		// stored as w,h,x,y
		if (!str->ReadU16(w) || !str->ReadU16(h) || !str->ReadLE(x) || !str->ReadLE(y) || !str->ReadU32(offset)) return false;
		f.w = w;
		f.h = h;
		f.x = x;
		f.y = y;
		f.rle = (offset & 0x80000000) == 0;
		f.offset = offset & 0x7FFFFFFF;
	}
	for (auto& c : cycles) {
		if (!str->ReadU16(c.count) || !str->ReadU16(c.first)) return false;
	}
	auto pal = std::make_shared<Palette>();
	if (!str->Seek(paletteOffset)) return false;
	ReadBGRAPalette(*str, *pal, true);
	palette = pal;

	// GemRB CacheFLT: table length is the furthest cycle end.
	size_t count = 0;
	for (const auto& c : cycles) count = std::max<size_t>(count, size_t(c.first) + c.count);
	flt.resize(count);
	if (count && str->Seek(fltOffset)) {
		for (auto& idx : flt) str->ReadU16(idx);
	}
	return true;
}

int BamFile::CycleFrame(size_t cycle, size_t n) const
{
	if (cycle >= cycles.size() || n >= cycles[cycle].count) return -1;
	size_t at = size_t(cycles[cycle].first) + n;
	return at < flt.size() ? flt[at] : -1;
}

Image BamFile::GetFrame(size_t index) const
{
	Image img;
	if (index >= frames.size()) return img;
	const Frame& f = frames[index];
	img.width = f.w;
	img.height = f.h;
	img.xpos = f.x;
	img.ypos = f.y;
	img.paletted = true;
	img.palette = palette;
	img.hasColorKey = true;
	img.colorKey = compressedColorIndex;
	size_t area = size_t(f.w) * f.h;
	if (area == 0 || f.offset >= str->Size()) return img;
	const uint8_t* src = str->Data() + f.offset;
	size_t avail = str->Size() - f.offset;
	if (f.rle) {
		img.pixels = DecodeRLE(src, std::min(avail, area * 2), f.w, f.h, compressedColorIndex);
	} else {
		img.pixels.assign(src, src + std::min(avail, area));
		img.pixels.resize(area, compressedColorIndex);
	}
	return img;
}

// ---------------------------------------------------------------- MOS

bool MosFile::Open(DataStream& in)
{
	char sig[8];
	if (!in.Read(sig, 8)) return false;
	if (std::memcmp(sig, "MOSCV1  ", 8) == 0) {
		data = DecompressCV1(in);
		if (!data || !data->Read(sig, 8)) return false;
	} else {
		data = in.Slice(0, in.Size());
		data->Seek(8);
	}
	if (std::memcmp(sig, "MOS V2  ", 8) == 0) {
		v2 = true;
		Log(LogLevel::Warning, "MOSImporter", "MOS V2 (PVRZ) not supported yet: " + in.filename);
		return false; // TODO(port, roadmap 14)
	}
	if (std::memcmp(sig, "MOS V1  ", 8) != 0) return false;
	uint16_t w16, h16, c16, r16;
	if (!data->ReadU16(w16) || !data->ReadU16(h16) || !data->ReadU16(c16) || !data->ReadU16(r16) ||
	    !data->ReadU32(blockSize) || !data->ReadU32(palOffset)) return false;
	w = w16;
	h = h16;
	cols = c16;
	rows = r16;
	return true;
}

Image MosFile::GetImage() const
{
	// GemRB MOSImporter::GetSprite2Dv1. Blocks are 64x64 (the header block size is
	// read but GemRB hardcodes 64 for placement, and so do we).
	Image img;
	img.width = w;
	img.height = h;
	img.pixels.assign(size_t(w) * h * 4, 0);
	DataStream& s = *data;
	Palette pal;
	std::vector<uint8_t> block(size_t(blockSize) * blockSize);
	const size_t nblocks = size_t(rows) * cols;
	for (int y = 0; y < rows; ++y) {
		int bh = (y == rows - 1) ? ((h % 64) == 0 ? 64 : h % 64) : 64;
		for (int x = 0; x < cols; ++x) {
			int bw = (x == cols - 1) ? ((w % 64) == 0 ? 64 : w % 64) : 64;
			s.Seek(palOffset + (size_t(y) * cols + x) * 1024);
			ReadBGRAPalette(s, pal, false);
			uint32_t blockOffset = 0;
			s.Seek(palOffset + nblocks * 1024 + (size_t(y) * cols + x) * 4);
			s.ReadU32(blockOffset);
			if (!s.Seek(palOffset + nblocks * 1024 + nblocks * 4 + blockOffset)) continue;
			if (!s.Read(block.data(), size_t(bw) * bh)) continue;
			const uint8_t* bp = block.data();
			for (int row = 0; row < bh; ++row) {
				uint8_t* dst = &img.pixels[((size_t(y) * 64 + row) * w + size_t(x) * 64) * 4];
				for (int col = 0; col < bw; ++col) {
					const Color& c = pal[*bp++];
					*dst++ = c.r;
					*dst++ = c.g;
					*dst++ = c.b;
					*dst++ = 0xff;
				}
			}
		}
	}
	return img;
}

// ---------------------------------------------------------------- TIS

bool TisFile::Open(std::unique_ptr<DataStream> s)
{
	if (!s) return false;
	str = std::move(s);
	char sig[8] = {};
	str->Read(sig, 8);
	headerShift = 0;
	if (sig[0] == 'T' && sig[1] == 'I' && sig[2] == 'S') {
		if (std::memcmp(sig, "TIS V1  ", 8) != 0) {
			Log(LogLevel::Error, "TISImporter", "Not a Valid TIS file!");
			return false;
		}
		str->ReadU32(count);
		str->ReadU32(sectionLen);
		str->ReadU32(headerShift);
		str->ReadU32(tileSize);
		if (sectionLen == 0xc) pvr = true; // 0xc for PVR, 0x1400 for palette
	} else {
		// headerless tileset from a BIF. TODO(port, roadmap 14): EE PVR detection.
		count = uint32_t(str->Size() / (1024 + 4096));
	}
	str->Seek(0);
	return true;
}

uint32_t TisFile::TileCount() const { return count; }

Image TisFile::GetTile(uint32_t index) const
{
	Image img;
	img.width = img.height = 64;
	img.paletted = true;
	img.pixels.assign(4096, 0);
	auto pal = std::make_shared<Palette>();
	img.palette = pal;
	if (pvr) {
		Log(LogLevel::Warning, "TISImporter", "PVR tiles not supported yet");
		return img;
	}
	size_t pos = size_t(index) * (1024 + 4096) + headerShift;
	if (str->Size() < pos + 1024 + 4096) {
		// original PS:T AR0609/AR0612 report more tiles than exist: GemRB draws a blank tile
		Log(LogLevel::Error, "TISImporter", "Corrupt WED file encountered; couldn't find any more tiles at tile " + std::to_string(index));
		return img;
	}
	auto ckTest = [](const Color& c) { return c.r <= 4 && c.b <= 4 && c.g >= 78; }; // BG2 AR1700 bad data
	int ck = -1;
	const uint8_t* p = str->Data() + pos;
	Palette::Colors colors; // set together: each Palette change hashes all 256 colors
	for (int i = 0; i < 256; ++i) {
		Color c { p[i * 4 + 2], p[i * 4 + 1], p[i * 4 + 0], p[i * 4 + 3] };
		c.a = c.a ? c.a : 255;
		if (ck == -1 && ckTest(c)) {
			c = ColorGreen;
			ck = i;
		}
		colors[size_t(i)] = c;
	}
	pal->CopyColors(colors);
	std::memcpy(img.pixels.data(), p + 1024, 4096);
	uint8_t key = uint8_t(ck < 0 ? 0 : ck);
	img.colorKey = key;
	img.hasColorKey = (*pal)[key] == ColorGreen;
	for (auto& v : img.pixels) {
		if (ckTest((*pal)[v])) v = key;
	}
	return img;
}

// ---------------------------------------------------------------- BMP

bool BmpFile::Open(DataStream& s)
{
	char sig[2];
	uint32_t fileSize, reserved, dataOffset, hdrSize, w, h, compression, imageSize;
	uint16_t planes, bits;
	if (!s.Read(sig, 2) || sig[0] != 'B' || sig[1] != 'M') {
		Log(LogLevel::Error, "BMPImporter", "Not a valid BMP File.");
		return false;
	}
	s.ReadU32(fileSize);
	s.ReadU32(reserved);
	s.ReadU32(dataOffset);
	s.ReadU32(hdrSize);
	if (hdrSize < 24) {
		Log(LogLevel::Error, "BMPImporter", "OS/2 Bitmap, not supported.");
		return false;
	}
	bool isV3or5 = hdrSize == 56 || hdrSize == 124;
	s.ReadU32(w);
	s.ReadU32(h);
	s.ReadU16(planes);
	s.ReadU16(bits);
	s.ReadU32(compression);
	s.ReadU32(imageSize);
	if (compression != 0 && !(compression == 3 && isV3or5)) {
		Log(LogLevel::Error, "BMPImporter", "Compressed bitmap, not supported.");
		return false;
	}
	bitCount = bits;
	img.width = int(w);
	img.height = int(h);
	auto pal = std::make_shared<Palette>();
	if (bits <= 8) {
		// GemRB seeks hdrSize-24 past offset 38, i.e. to the end of the info header.
		s.Seek(14 + hdrSize);
		unsigned n = bits == 8 ? 256 : 16;
		Palette::Colors colors;
		for (unsigned i = 0; i < n; ++i) {
			uint8_t q[4] = {};
			s.Read(q, 4);
			colors[i] = { q[2], q[1], q[0], uint8_t(q[3] ? q[3] : 0xff) };
		}
		pal->CopyColors(0, colors.begin(), colors.begin() + n);
	}
	uint32_t masks[4] = { 0xFFu, 0xFFu << 8, 0xFFu << 16, 0xFFu << 24 };
	if (isV3or5 && compression == 3) {
		s.Seek(14 + 40);
		for (auto& m : masks) s.ReadU32(m);
	}
	auto shiftOf = [](uint32_t m) { return m == 0xFFu << 24 ? 24 : m == 0xFFu << 16 ? 16 : m == 0xFFu << 8 ? 8 : 0; };

	size_t rowLen;
	switch (bits) {
		case 32: case 24: case 16: case 8: rowLen = size_t(w) * bits / 8; break;
		case 4: rowLen = w >> 1; break;
		default:
			Log(LogLevel::Error, "BMPImporter", "BitCount " + std::to_string(bits) + " is not supported.");
			return false;
	}
	if (rowLen & 3) rowLen += 4 - (rowLen & 3);
	if (!s.Seek(dataOffset) || s.Size() - dataOffset < rowLen * h) return false;
	const uint8_t* src = s.Ptr();
	if (bits == 32 || bits == 24) {
		img.paletted = false;
		img.pixels.resize(size_t(w) * h * 4);
		for (uint32_t row = 0; row < h; ++row) {
			const uint8_t* line = src + rowLen * (h - 1 - row); // bottom-up
			uint8_t* dst = &img.pixels[size_t(row) * w * 4];
			for (uint32_t x = 0; x < w; ++x) {
				if (bits == 32) {
					uint32_t v;
					std::memcpy(&v, line + x * 4, 4);
					dst[x * 4 + 0] = uint8_t((v & masks[0]) >> shiftOf(masks[0]));
					dst[x * 4 + 1] = uint8_t((v & masks[1]) >> shiftOf(masks[1]));
					dst[x * 4 + 2] = uint8_t((v & masks[2]) >> shiftOf(masks[2]));
					dst[x * 4 + 3] = isV3or5 ? uint8_t((v & masks[3]) >> shiftOf(masks[3])) : 0xff;
				} else { // stored BGR
					dst[x * 4 + 0] = line[x * 3 + 2];
					dst[x * 4 + 1] = line[x * 3 + 1];
					dst[x * 4 + 2] = line[x * 3 + 0];
					dst[x * 4 + 3] = 0xff;
				}
			}
		}
		bitCount = 32;
	} else if (bits == 8 || bits == 4) {
		img.paletted = true;
		img.pixels.resize(size_t(w) * h);
		for (uint32_t row = 0; row < h; ++row) {
			const uint8_t* line = src + rowLen * (h - 1 - row);
			uint8_t* dst = &img.pixels[size_t(row) * w];
			for (uint32_t x = 0; x < w; ++x) {
				dst[x] = bits == 8 ? line[x] : ((x & 1) ? (line[x / 2] & 15) : (line[x / 2] >> 4));
			}
		}
		img.palette = pal;
		img.colorKey = 0;
		img.hasColorKey = (*pal)[0] == ColorGreen;
		bitCount = 8;
	} else {
		Log(LogLevel::Error, "BMPImporter", "16-bit bitmaps are not supported.");
		return false; // GemRB reads 16-bit rows but never builds a sprite from them
	}
	return true;
}

Image BmpFile::GetImage() const { return img; }

uint8_t BmpFile::GetIndex(int x, int y) const
{
	if (!img.paletted || x < 0 || y < 0 || x >= img.width || y >= img.height) return 0;
	return img.pixels[size_t(y) * img.width + x];
}

} // namespace ie
