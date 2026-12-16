// SPDX-License-Identifier: GPL-2.0-or-later
// Port of GemRB core/Map.cpp: WallsIntersectingRegion, DrawStencil and the stencil
// caching of SetDrawingStencilForObject.
#include "AreaWalls.h"

#include "Common.h"

#include <algorithm>
#include <cstring>

namespace ie {

AreaWalls::AreaWalls(std::vector<std::shared_ptr<WallPolygon>> polys, std::vector<std::vector<int>> groups, Size mapPixels)
	: polygons(std::move(polys)), mapSize(mapPixels)
{
	wallGroups.reserve(groups.size());
	for (const auto& g : groups) {
		WallPolygonGroup grp;
		for (int idx : g) {
			if (idx >= 0 && size_t(idx) < polygons.size() && polygons[idx]) grp.push_back(polygons[idx]);
		}
		wallGroups.push_back(std::move(grp));
	}
}

WallPolygonSet AreaWalls::WallsIntersectingRegion(Region r, bool includeDisabled, const Point* loc) const
{
	// WallGroups are collections of polygons contained in 640x480 sections of the map
	constexpr uint32_t groupHeight = 480;
	constexpr uint32_t groupWidth = 640;

	if (r.x < 0) {
		r.w += r.x;
		r.x = 0;
	}
	if (r.y < 0) {
		r.h += r.y;
		r.y = 0;
	}

	uint32_t pitch = CeilDiv<uint32_t>(uint32_t(mapSize.w), groupWidth);
	uint32_t ymin = uint32_t(r.y) / groupHeight;
	uint32_t maxHeight = CeilDiv<uint32_t>(uint32_t(mapSize.h), groupHeight);
	uint32_t ymax = std::min(maxHeight, CeilDiv<uint32_t>(uint32_t(r.y + r.h), groupHeight));
	uint32_t xmin = uint32_t(r.x) / groupWidth;
	uint32_t xmax = std::min(pitch, CeilDiv<uint32_t>(uint32_t(r.x + r.w), groupWidth));

	WallPolygonSet set;
	WallPolygonGroup& infront = set.first;
	WallPolygonGroup& behind = set.second;

	for (uint32_t y = ymin; y < ymax; ++y) {
		for (uint32_t x = xmin; x < xmax; ++x) {
			size_t gi = size_t(y) * pitch + x;
			if (gi >= wallGroups.size()) continue;
			for (const auto& wp : wallGroups[gi]) {
				if ((wp->wallFlag & WF_DISABLED) && includeDisabled == false) {
					continue;
				}
				if (!r.IntersectsRegion(wp->BBox)) {
					continue;
				}
				if (loc == nullptr || wp->PointBehind(*loc)) {
					infront.push_back(wp);
				} else {
					behind.push_back(wp);
				}
			}
		}
	}
	return set;
}

bool AreaWalls::UpdateStencil(ObjectStencil& st, const Region& rgn, const Point& loc) const
{
	return UpdateStencilFor(st, rgn, WallsIntersectingRegion(rgn, false, &loc));
}

bool UpdateStencilFor(ObjectStencil& st, const Region& rgn, const WallPolygonSet& walls)
{
	if (walls.first.empty()) {
		st.walls.clear();
		return false;
	}
	std::vector<const WallPolygon*> ids;
	ids.reserve(walls.first.size());
	for (const auto& w : walls.first) ids.push_back(w.get());
	// a wall can sit in two groups: GemRB draws it twice, which changes nothing
	std::sort(ids.begin(), ids.end());
	ids.erase(std::unique(ids.begin(), ids.end()), ids.end());

	// GemRB keeps an object's stencil while it still covers the object (RectInside)
	if (ids == st.walls && st.region.RectInside(rgn)) return true;

	// some slack around the object so small moves keep the stencil
	constexpr int margin = 32;
	st.region = Region(rgn.x - margin, rgn.y - margin, rgn.w + 2 * margin, rgn.h + 2 * margin);
	st.walls = std::move(ids);
	st.rgba.assign(size_t(st.region.w) * size_t(st.region.h) * 4, 0);

	// DrawStencil:
	// the 'r' channel is for the native value for all walls
	// the 'g' channel is for the native value for only WF_COVERANIMS walls
	// the 'b' channel is for always opaque (always 0xff, 100% opaque)
	// the 'a' channel is for always dithered (always 0x80, 50% transparent)
	for (const WallPolygon* wp : st.walls) {
		uint8_t r = (wp->wallFlag & WF_DITHER) ? 0x80 : 0xff;
		uint8_t g = (wp->wallFlag & WF_COVERANIMS) ? r : 0;
		const uint8_t col[4] = { r, g, 0xff, 0x80 };
		// SDL20VideoDriver::DrawPolygonImp: each raster segment as an inclusive line;
		// the polygon is drawn opaquely, so the last wall drawn wins where they overlap
		const Point origin = wp->BBox.origin - st.region.origin;
		for (const auto& line : wp->rasterData) {
			for (const auto& seg : line) {
				int y = seg.first.y + origin.y;
				if (y < 0 || y >= st.region.h) continue;
				int x0 = std::max(0, seg.first.x + origin.x);
				int x1 = std::min(st.region.w - 1, seg.second.x + origin.x);
				uint8_t* row = st.rgba.data() + (size_t(y) * size_t(st.region.w)) * 4;
				for (int x = x0; x <= x1; ++x) memcpy(row + size_t(x) * 4, col, 4);
			}
		}
	}
	++st.version;
	return true;
}

} // namespace ie
