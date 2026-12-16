// SPDX-License-Identifier: GPL-2.0-or-later
// The wall half of GemRB's Map drawing: wall groups (WallsIntersectingRegion) and the
// stencils that hide what stands behind a wall (DrawStencil, SetDrawingStencilFor*).
//
// GemRB draws a full-screen wall stencil each frame and a custom one per object that
// is both behind and in front of walls. Here every object that is behind any wall gets
// its own stencil over its drawing region (the same pixels either way: the screen
// stencil holds every wall, and an object only behind walls is behind all of those
// intersecting it). The stencil is kept while the object stays inside it and the walls
// in front of it are the same, so a walking creature rebuilds it only now and then.
#pragma once

#include "Polygon.h"
#include "Region.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace ie {

// BlitFlags stencil bits GemRB chooses per object (SDL20Video shader: the channel read,
// and whether any coverage dithers instead of fading)
enum class StencilChannel : uint8_t { None = 0, Red, Green, Blue, Alpha };

struct ObjectStencil {
	Region region;                  // map pixels the stencil covers
	std::vector<uint8_t> rgba;      // region.w * region.h, GemRB's channel layout
	std::vector<const WallPolygon*> walls; // the walls in front, as drawn
	uint32_t version = 0;           // bumped when the pixels change
};

// SetDrawingStencilForObject + DrawStencil for the walls GemRB's Map::WallsIntersectingRegion
// found (first: the walls in front of the object)
bool UpdateStencilFor(ObjectStencil& st, const Region& rgn, const WallPolygonSet& walls);

class AreaWalls {
public:
	AreaWalls() = default;
	AreaWalls(std::vector<std::shared_ptr<WallPolygon>> polygons, std::vector<std::vector<int>> groups, Size mapPixels);

	// GemRB Map::WallsIntersectingRegion: first = walls the point is behind (all of
	// them without a point), second = walls it is in front of.
	WallPolygonSet WallsIntersectingRegion(Region r, bool includeDisabled, const Point* loc = nullptr) const;
	bool BehindWall(const Point& pos, const Region& r) const { return !WallsIntersectingRegion(r, false, &pos).first.empty(); }

	// GemRB SetDrawingStencilForObject + DrawStencil: updates st for an object with
	// drawing region rgn standing at loc. Returns true if any wall is in front of it.
	bool UpdateStencil(ObjectStencil& st, const Region& rgn, const Point& loc) const;

	const std::vector<std::shared_ptr<WallPolygon>>& Polygons() const { return polygons; }

private:
	std::vector<std::shared_ptr<WallPolygon>> polygons;
	std::vector<WallPolygonGroup> wallGroups;
	Size mapSize;
};

} // namespace ie
