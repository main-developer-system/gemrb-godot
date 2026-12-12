// SPDX-License-Identifier: GPL-2.0-or-later
#include "WedFile.h"

#include "Log.h"

namespace ie {

static constexpr uint32_t kPolySize = 0x12;
static constexpr uint32_t kDoorSize = 0x1A;

bool WedFile::Open(std::unique_ptr<DataStream> s, bool pst)
{
	if (!s) return false;
	str = std::move(s);
	char sig[8];
	if (!str->Read(sig, 8) || std::memcmp(sig, "WED V1.3", 8) != 0) {
		Log(LogLevel::Error, "WEDImporter", "This file is not a valid WED File!");
		return false;
	}
	uint32_t overlaysCount, doorsCount, overlaysOffset, secHeaderOffset;
	str->ReadU32(overlaysCount);
	str->ReadU32(doorsCount);
	str->ReadU32(overlaysOffset);
	str->ReadU32(secHeaderOffset);
	str->ReadU32(doorsOffset);
	str->ReadU32(doorTilesOffset);

	str->Seek(overlaysOffset);
	overlays.resize(overlaysCount);
	for (auto& o : overlays) {
		uint16_t w, h;
		std::string ts;
		str->ReadU16(w);
		str->ReadU16(h);
		str->ReadFixed(ts, 8);
		str->ReadU16(o.uniqueTileCount);
		str->ReadU16(o.movementType);
		str->ReadU32(o.tilemapOffset);
		str->ReadU32(o.tilOffset);
		o.width = w;
		o.height = h;
		o.tileset = ResRef(ts);
	}

	str->Seek(secHeaderOffset);
	str->ReadU32(wallPolygonsCount);
	str->ReadU32(polygonsOffset);
	str->ReadU32(verticesOffset);
	str->ReadU32(wallGroupsOffset);
	str->ReadU32(pltOffset);

	// Doors (GemRB GetDoorIndices reads these on demand; we read them all once).
	doors.resize(doorsCount);
	for (uint32_t i = 0; i < doorsCount; ++i) {
		WedDoor& d = doors[i];
		std::string name;
		uint16_t closed, tileStart, tileCount, openCount, closedCount;
		uint32_t openOffset, closedOffset;
		str->Seek(doorsOffset + i * kDoorSize);
		str->ReadFixed(name, 8);
		str->ReadU16(closed);
		str->ReadU16(tileStart);
		str->ReadU16(tileCount);
		str->ReadU16(openCount);
		str->ReadU16(closedCount);
		str->ReadU32(openOffset);
		str->ReadU32(closedOffset);
		d.name = ResRef(name);
		d.closed = closed != 0;
		str->Seek(doorTilesOffset + size_t(tileStart) * 2);
		d.cells.resize(tileCount);
		for (auto& c : d.cells) str->ReadU16(c);
		auto addRange = [&](std::vector<int>& out, uint32_t offset, uint16_t count) {
			// GemRB GetDoorPolygonCount tolerates misaligned headers by rounding up
			uint32_t base = offset - polygonsOffset;
			if (base % kPolySize) {
				base += kPolySize;
				Log(LogLevel::Warning, "WEDImporter", "Found broken door polygon header!");
			}
			uint32_t polycount = base / kPolySize + count - wallPolygonsCount;
			if (polycount > doorPolygonsCount) doorPolygonsCount = polycount;
			size_t first = (offset - polygonsOffset) / kPolySize;
			for (uint16_t k = 0; k < count; ++k) out.push_back(int(first + k));
		};
		addRange(d.openPolys, openOffset, openCount);
		addRange(d.closedPolys, closedOffset, closedCount);
	}
	ReadWallPolygons(pst);
	// Drop door polygon references to entries that failed to load (MakeGroupFromTableEntries).
	for (auto& d : doors) {
		for (auto* v : { &d.openPolys, &d.closedPolys }) {
			std::vector<int> keep;
			for (int idx : *v) {
				if (idx >= 0 && size_t(idx) < polygonTable.size() && polygonTable[idx]) keep.push_back(idx);
			}
			*v = std::move(keep);
		}
	}
	return true;
}

std::vector<TileCell> WedFile::ReadCells(size_t index) const
{
	std::vector<TileCell> cells;
	if (index >= overlays.size()) return cells;
	const WedOverlay& o = overlays[index];
	cells.resize(size_t(o.width) * o.height);
	for (size_t i = 0; i < cells.size(); ++i) {
		TileCell& c = cells[i];
		uint16_t start, count, secondary;
		uint8_t mask, speed;
		str->Seek(o.tilemapOffset + i * 10);
		str->ReadU16(start);
		str->ReadU16(count);
		str->ReadU16(secondary);
		str->ReadU8(mask);
		str->ReadU8(speed);
		c.fps = speed ? float(speed) : 15.0f;
		c.overlayMask = mask;
		c.secondary = secondary == 0xffff ? -1 : secondary;
		str->Seek(o.tilOffset + size_t(start) * 2);
		c.primary.resize(count);
		for (auto& t : c.primary) str->ReadU16(t);
	}
	return cells;
}

void WedFile::ReadWallPolygons(bool pst)
{
	uint32_t count = wallPolygonsCount + doorPolygonsCount;
	struct Header { uint32_t first, n; uint8_t flags, height; int x, y, w, h; };
	std::vector<Header> headers(count);
	str->Seek(polygonsOffset);
	for (auto& h : headers) {
		uint16_t minX, maxX, minY, maxY;
		str->ReadU32(h.first);
		str->ReadU32(h.n);
		str->ReadU8(h.flags);
		str->ReadU8(h.height);
		// unlike the rest of the format, the rect is minX, maxX, minY, maxY
		str->ReadU16(minX);
		str->ReadU16(maxX);
		str->ReadU16(minY);
		str->ReadU16(maxY);
		h.x = minX;
		h.w = int(maxX) - minX;
		h.y = minY;
		h.h = int(maxY) - minY;
	}
	polygonTable.assign(count, nullptr);
	for (uint32_t i = 0; i < count; ++i) {
		const Header& h = headers[i];
		uint32_t n = h.n;
		if (n < 3) continue; // "danger, danger"
		str->Seek(verticesOffset + size_t(h.first) * 4);
		uint8_t flags = h.flags & ~(WF_BASELINE | WF_HOVER);
		auto poly = std::make_shared<WallPolygon>();
		auto readPoint = [&](Point16& p) {
			int16_t x, y;
			str->ReadLE(x);
			str->ReadLE(y);
			p.x = x;
			p.y = y;
		};
		if (h.flags & WF_HOVER) {
			n -= 2;
			readPoint(poly->base0);
			readPoint(poly->base1);
			flags |= WF_BASELINE;
		}
		poly->points.resize(n);
		for (auto& p : poly->points) readPoint(p);
		if (!(flags & WF_BASELINE) && (h.flags & WF_BASELINE)) {
			poly->base0 = poly->points[0];
			poly->base1 = poly->points[1];
			flags |= WF_BASELINE;
		}
		if (h.w <= 0 || h.h <= 0) continue; // PST AR0600 has a 0-height polygon
		poly->bboxX = h.x;
		poly->bboxY = h.y;
		poly->bboxW = h.w;
		poly->bboxH = h.h;
		poly->hasBaseline = (flags & WF_BASELINE) != 0;
		if (pst) flags |= WF_COVERANIMS;
		poly->flags = flags;
		polygonTable[i] = std::move(poly);
	}
}

std::vector<std::vector<int>> WedFile::WallGroups() const
{
	std::vector<std::vector<int>> groups;
	if (overlays.empty()) return groups;
	size_t pltSize = (verticesOffset > pltOffset ? verticesOffset - pltOffset : pltOffset - verticesOffset) / 2;
	std::vector<uint16_t> plt(pltSize);
	str->Seek(pltOffset);
	for (auto& v : plt) str->ReadU16(v);
	auto ceilInt = [](int v, int div) { return v % div == 0 ? v / div : (v + (div - v % div)) / div; };
	size_t groupSize = size_t(ceilInt(overlays[0].width, 10)) * ceilInt(overlays[0].height * 2, 15);
	str->Seek(wallGroupsOffset);
	groups.resize(groupSize);
	for (auto& g : groups) {
		uint16_t index, count;
		str->ReadU16(index);
		str->ReadU16(count);
		for (uint32_t j = index; j < uint32_t(index) + count; ++j) {
			if (j >= plt.size()) break;
			uint16_t p = plt[j];
			if (p < polygonTable.size() && polygonTable[p]) g.push_back(p);
		}
	}
	return groups;
}

} // namespace ie
