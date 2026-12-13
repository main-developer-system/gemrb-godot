// SPDX-License-Identifier: GPL-2.0-or-later
// Fog of war, the parts of GemRB's Map, GameData (Explore) and FogRenderer that
// track and draw it: the explored and visible bitmaps (32x32 px cells), the party's
// sight lines (Map::ExploreMapChunk / UpdateFog) and FogRenderer's smoothed geometry
// mode, which here builds a triangle list in area coordinates for any renderer.
#pragma once

#include "Bitmap.h"
#include "Region.h"
#include "TileProps.h"

#include <array>
#include <vector>

namespace ie {

class FogPoint : public BasePoint {
public:
	using BasePoint::BasePoint;
	FogPoint() noexcept = default;
	explicit FogPoint(const Point& p)
	{
		x = p.x / 32; // FogRenderer::CELL_SIZE
		y = p.y / 32;
	}
	explicit FogPoint(const SearchmapPoint& p)
		: FogPoint(p.ToNavmapOrigin()) {}
	FogPoint operator+(const FogPoint& p) const noexcept { return FogPoint(x + p.x, y + p.y); }
};

// GameData.h Explore: the precomputed sight rays
struct Explore {
	int LargeFog = 1;
	// NOTE: iwds supported also much higher values than 30, but there is no known need for that #1460
	static constexpr int MaxVisibility = 30;
	int VisibilityPerimeter = 0; // calculated from MaxVisibility
	std::array<std::vector<SearchmapPoint>, MaxVisibility> VisibilityMasks;

	explicit Explore(bool smallFog) noexcept;

private:
	void AddLOS(int destx, int desty, int slot);
};

// what UpdateFog needs from one creature
struct FogViewer {
	SearchmapPoint SMPos;
	int visualRange = 28; // Scriptable::VOODOO_VISUAL_RANGE (BG2)
	int circleSize = 1;   // CharAnimations::GetCircleSize
	bool blind = false;   // STATE_BLIND
};

class AreaFog {
public:
	// Map::FogMapSize: two fog cells per 64 px tile, plus one more row and column with large fog
	AreaFog(const Size& tileCells, bool smallFog);

	const Explore explore;
	Bitmap ExploredBitmap;
	Bitmap VisibleBitmap;
	uint16_t areaType = 0; // for outdoor doors (AT_OUTDOOR, AT_CITY)

	Size FogMapSize() const { return fogSize; }
	// AREImporter: the explored bitmap is stored as is
	void LoadExplored(const std::vector<uint8_t>& bytes);
	void FillExplored(bool explored) { ExploredBitmap.fill(explored ? 0xff : 0x00); }
	bool IsVisible(const Point& p) const { return VisibleBitmap.GetAt(FogPoint(p), false); }
	bool IsExplored(const Point& p) const { return ExploredBitmap.GetAt(FogPoint(p), false); }

	bool ExploreTile(const FogPoint& p, bool fogOnly);
	bool ExploreMapChunk(const TileProps& props, const SearchmapPoint& pos, int range, int los);
	// Map::UpdateFog (outside cutscenes): returns true if any cell got explored
	bool UpdateFog(const TileProps& props, const std::vector<FogViewer>& viewers);

private:
	Size fogSize;
};

// FogRenderer in geometry mode (GemRB's default when the video driver draws raw
// geometry): black triangles with per-vertex alpha, fanned from each cell centre
struct FogMesh {
	std::vector<float> xy;          // 2 per vertex, area pixels
	std::vector<uint8_t> alpha;     // 1 per vertex, 0-255 (colour is always black)
	void Clear() { xy.clear(); alpha.clear(); }
};

void BuildFogMesh(const Bitmap* explored, const Bitmap* visible, const Size& fogSize, const Size& mapSize, int largeFog, FogMesh& out);

} // namespace ie
