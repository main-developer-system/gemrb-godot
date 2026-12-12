// SPDX-License-Identifier: GPL-2.0-or-later
// WED area layout (GemRB plugins/WEDImporter) and the tile map it builds
// (core/TileMap, core/TileOverlay, core/Tile). Rendering lives in the Godot layer;
// this is the data plus GemRB's draw rules, expressed so a shader can apply them.
#pragma once

#include "DataStream.h"
#include "ResRef.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ie {

// GemRB core/Polygon.h wall polygon flags.
enum WallFlags : uint8_t {
	WF_BASELINE = 1,
	WF_DITHER = 2,
	WF_HOVER = 4, // only on disk, converted to a baseline on load
	WF_COVERANIMS = 8,
	WF_DISABLED = 0x80,
};

struct Point16 { int x = 0, y = 0; };

struct WallPolygon {
	std::vector<Point16> points;
	int bboxX = 0, bboxY = 0, bboxW = 0, bboxH = 0;
	uint8_t flags = 0;
	bool hasBaseline = false;
	Point16 base0, base1;
};

// One cell of an overlay's grid (GemRB Tile): animation frames are TIS tile indices.
struct TileCell {
	std::vector<uint16_t> primary;   // tile indices (animated if > 1)
	int secondary = -1;              // tile index, or -1 (0xffff)
	uint8_t overlayMask = 0;         // "om": which overlays (bit z) show through this cell
	float fps = 15.0f;               // animspeed, 0 => ANI_DEFAULT_FRAMERATE
};

struct WedOverlay {
	int width = 0, height = 0; // in 64px cells
	ResRef tileset;
	uint16_t uniqueTileCount = 0, movementType = 0;
	uint32_t tilemapOffset = 0, tilOffset = 0;
};

struct WedDoor {
	ResRef name;
	bool closed = false;
	std::vector<uint16_t> cells; // indices into overlay 0's cell grid
	std::vector<int> openPolys, closedPolys; // indices into the polygon table
};

class WedFile {
public:
	bool Open(std::unique_ptr<DataStream> str, bool pstStateFlags = false);
	const std::vector<WedOverlay>& Overlays() const { return overlays; }
	std::vector<TileCell> ReadCells(size_t overlay) const;
	const std::vector<WedDoor>& Doors() const { return doors; }
	// GemRB polygonTable: walls first, then door polygons. Null entries were invalid.
	const std::vector<std::shared_ptr<WallPolygon>>& Polygons() const { return polygonTable; }
	// GemRB GetWallGroups: one group per 640x480 screen block of the area.
	std::vector<std::vector<int>> WallGroups() const;
	uint32_t WallPolygonCount() const { return wallPolygonsCount; }

private:
	void ReadWallPolygons(bool pst);
	std::unique_ptr<DataStream> str;
	std::vector<WedOverlay> overlays;
	std::vector<WedDoor> doors;
	std::vector<std::shared_ptr<WallPolygon>> polygonTable;
	uint32_t doorsOffset = 0, doorTilesOffset = 0;
	uint32_t wallPolygonsCount = 0, polygonsOffset = 0, verticesOffset = 0, wallGroupsOffset = 0, pltOffset = 0;
	uint32_t doorPolygonsCount = 0;
};

} // namespace ie
