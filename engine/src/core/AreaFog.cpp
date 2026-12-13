// SPDX-License-Identifier: GPL-2.0-or-later
// Ports GemRB GameData.cpp Explore, Map.cpp FogMapSize / ExploreTile / ExploreMapChunk /
// UpdateFog and FogRenderer.cpp's geometry path.
#include "AreaFog.h"

#include "AreFile.h"
#include "PathFinder.h"

#include <algorithm>

namespace ie {

Explore::Explore(bool smallFog) noexcept
{
	LargeFog = !smallFog;

	// circle perimeter size for MaxVisibility
	int x = MaxVisibility;
	int y = 0;
	int xc = 1 - 2 * MaxVisibility;
	int yc = 1;
	int re = 0;
	while (x >= y) {
		VisibilityPerimeter += 8;
		y++;
		re += yc;
		yc += 2;
		if ((2 * re + xc) > 0) {
			x--;
			re += xc;
			xc += 2;
		}
	}

	for (int i = 0; i < MaxVisibility; i++) {
		VisibilityMasks[i].resize(VisibilityPerimeter);
	}

	x = MaxVisibility;
	y = 0;
	xc = 1 - 2 * MaxVisibility;
	yc = 1;
	re = 0;
	VisibilityPerimeter = 0;
	while (x >= y) {
		AddLOS(x, y, VisibilityPerimeter++);
		AddLOS(-x, y, VisibilityPerimeter++);
		AddLOS(-x, -y, VisibilityPerimeter++);
		AddLOS(x, -y, VisibilityPerimeter++);
		AddLOS(y, x, VisibilityPerimeter++);
		AddLOS(-y, x, VisibilityPerimeter++);
		AddLOS(-y, -x, VisibilityPerimeter++);
		AddLOS(y, -x, VisibilityPerimeter++);
		y++;
		re += yc;
		yc += 2;
		if ((2 * re + xc) > 0) {
			x--;
			re += xc;
			xc += 2;
		}
	}
}

void Explore::AddLOS(int destx, int desty, int slot)
{
	for (int i = 0; i < MaxVisibility; i++) {
		int x = (destx * i + MaxVisibility / 2) / MaxVisibility;
		int y = (desty * i + MaxVisibility / 2) / MaxVisibility;
		if (LargeFog) {
			x++;
			y++;
		}
		VisibilityMasks[i][slot].x = x;
		VisibilityMasks[i][slot].y = y;
	}
}

static Size FogSizeFor(const Size& cells, bool smallFog)
{
	// Ratio of bg tile size and fog tile size
	constexpr int CELL_RATIO = 2;
	const int largefog = !smallFog;
	return Size(cells.w * CELL_RATIO + largefog, cells.h * CELL_RATIO + largefog);
}

AreaFog::AreaFog(const Size& tileCells, bool smallFog)
	: explore(smallFog),
	  ExploredBitmap(FogSizeFor(tileCells, smallFog), uint8_t(0x00)),
	  VisibleBitmap(FogSizeFor(tileCells, smallFog), uint8_t(0x00)),
	  fogSize(FogSizeFor(tileCells, smallFog))
{}

void AreaFog::LoadExplored(const std::vector<uint8_t>& bytes)
{
	const size_t n = std::min(size_t(ExploredBitmap.Bytes()), bytes.size());
	std::copy_n(bytes.begin(), n, ExploredBitmap.data());
}

bool AreaFog::ExploreTile(const FogPoint& fogP, bool fogOnly)
{
	if (!fogSize.PointInside(fogP)) {
		return false;
	}
	ExploredBitmap[fogP] = true;
	if (!fogOnly) {
		VisibleBitmap[fogP] = true;
	}
	return true;
}

bool AreaFog::ExploreMapChunk(const TileProps& props, const SearchmapPoint& pos, int range, int los)
{
	SearchmapPoint tile;
	FogPoint fogTile;

	if (range > Explore::MaxVisibility) {
		range = Explore::MaxVisibility;
	}
	int p = explore.VisibilityPerimeter;
	bool explored = false;
	while (p--) {
		int Pass = 2;
		bool block = false;
		bool sidewall = false;
		bool fogOnly = false;
		for (int i = 0; i < range; i++) {
			tile = pos + explore.VisibilityMasks[i][p];
			fogTile = FogPoint(tile);

			if (!los) {
				explored |= ExploreTile(fogTile, fogOnly);
				continue;
			}

			if (!block) {
				const PathMapFlags type = PathFinder::GetBlockedTile(props, tile);
				if (bool(type & PathMapFlags::NO_SEE)) {
					block = true;
				} else if (bool(type & PathMapFlags::SIDEWALL)) {
					sidewall = true;
				} else if (sidewall) {
					block = true;
					// outdoor doors are automatically transparent (DOOR_TRANSPARENT)
					// as a heuristic, exclude cities to avoid unnecessary shrouding
				} else if (bool(type & PathMapFlags::DOOR_IMPASSABLE) && areaType & AT_OUTDOOR && !(areaType & AT_CITY)) {
					fogOnly = true;
				}
			}
			if (block) {
				Pass--;
				if (!Pass) break;
			}
			explored |= ExploreTile(fogTile, fogOnly);
		}
	}
	// TODO(stage 12): AudioSpatialMonitor::UpdateSoundEffects when something got explored
	return explored;
}

bool AreaFog::UpdateFog(const TileProps& props, const std::vector<FogViewer>& viewers)
{
	VisibleBitmap.fill(0);
	bool explored = false;
	for (const auto& v : viewers) {
		int vis2 = v.visualRange;
		if (v.blind || vis2 < 2) vis2 = 2; // can see only themselves
		explored |= ExploreMapChunk(props, v.SMPos, vis2 + v.circleSize, 1);
	}
	// TODO(stage 7): spawn points near explorers trigger (Map::TriggerSpawn)
	return explored;
}

// ---- FogRenderer, geometry mode ----

namespace {

enum Dir : uint8_t { FD_O = 0, FD_N = 1, FD_W = 2, FD_NW = 3, FD_S = 4, FD_SW = 6, FD_E = 8, FD_NE = 9, FD_SE = 12 };
constexpr int CELL_SIZE = 32;

struct FogBuilder {
	const Size& fogSize;
	FogMesh& out;
	float verts[24] {};

	void SetFogVerticesByOrigin(Point p)
	{
		// Triangle fan of 4: center
		verts[0] = verts[6] = verts[12] = verts[18] = float(p.x + CELL_SIZE / 2);
		verts[1] = verts[7] = verts[13] = verts[19] = float(p.y + CELL_SIZE / 2);
		// Top (l, r)
		verts[2] = float(p.x);
		verts[3] = float(p.y);
		verts[4] = float(p.x + CELL_SIZE);
		verts[5] = float(p.y);
		// Right (t, b)
		verts[8] = float(p.x + CELL_SIZE);
		verts[9] = float(p.y);
		verts[10] = float(p.x + CELL_SIZE);
		verts[11] = float(p.y + CELL_SIZE);
		// Bottom (r, l)
		verts[14] = float(p.x + CELL_SIZE);
		verts[15] = float(p.y + CELL_SIZE);
		verts[16] = float(p.x);
		verts[17] = float(p.y + CELL_SIZE);
		// left (b, t)
		verts[20] = float(p.x);
		verts[21] = float(p.y + CELL_SIZE);
		verts[22] = float(p.x);
		verts[23] = float(p.y);
	}

	void Emit(const uint8_t (&a)[12])
	{
		// four triangles: (center, edge start, edge end); skip fully transparent ones
		for (int t = 0; t < 4; ++t) {
			if (!a[t * 3] && !a[t * 3 + 1] && !a[t * 3 + 2]) continue;
			for (int k = 0; k < 3; ++k) {
				int i = t * 3 + k;
				out.xy.push_back(verts[i * 2]);
				out.xy.push_back(verts[i * 2 + 1]);
				out.alpha.push_back(a[i]);
			}
		}
	}

	void DrawFogCellVertices(Point p, int direction, bool halftrans)
	{
		SetFogVerticesByOrigin(p);

		// don't always make center vertices dark, see below
		uint16_t halvingBits = 1 | (1 << 3) | (1 << 6) | (1 << 9);
		uint16_t fillBits = halvingBits;

		if (direction & FD_N) fillBits |= (3 << 1) | (1 << 4) | (1 << 11);
		if (direction & FD_S) fillBits |= (3 << 7) | (1 << 5) | (1 << 10);
		if (direction & FD_E) fillBits |= (3 << 4) | (1 << 2) | (1 << 7);
		if (direction & FD_W) fillBits |= (3 << 10) | (1 << 1) | (1 << 8);

		const uint8_t base = halftrans ? 128 : 255;
		uint8_t a[12];
		for (int i = 0; i < 12; ++i) {
			a[i] = base;
			if ((fillBits & (1 << i)) == 0) {
				// 0xDB6 means that all outer vertices are requested, i. e. fill
				// otherwise take down the alpha a little as it would be too dark
				if ((halvingBits & (1 << i)) && fillBits != 0xDB6) {
					a[i] = base / 2;
				} else {
					a[i] = 0;
				}
			}
		}
		Emit(a);
	}

	void DrawFogSmoothing(Point p, int direction, bool halftrans, int adjacentDir)
	{
		SetFogVerticesByOrigin(p);
		uint16_t fillBits = 0;
		// adjacentDir: corners already darkened by this cell's edge pass are not darkened again
		if ((direction & FD_NW) == FD_NW && !(adjacentDir & FD_NW)) fillBits |= (1 << 1) | (1 << 11);
		if ((direction & FD_NE) == FD_NE && !(adjacentDir & FD_NE)) fillBits |= (1 << 2) | (1 << 4);
		if ((direction & FD_SE) == FD_SE && !(adjacentDir & FD_SE)) fillBits |= (1 << 5) | (1 << 7);
		if ((direction & FD_SW) == FD_SW && !(adjacentDir & FD_SW)) fillBits |= (1 << 8) | (1 << 10);
		const uint8_t base = halftrans ? 128 : 255;
		uint8_t a[12];
		for (int i = 0; i < 12; ++i) a[i] = (fillBits & (1 << i)) ? base : 0;
		Emit(a);
	}

	void FillFog(Point p, int numRowItems, bool halftrans)
	{
		const float x0 = float(p.x), y0 = float(p.y), x1 = float(p.x + CELL_SIZE * numRowItems), y1 = float(p.y + CELL_SIZE);
		const uint8_t a = halftrans ? 128 : 255;
		const float q[12] = { x0, y0, x1, y0, x1, y1, x0, y0, x1, y1, x0, y1 };
		for (int i = 0; i < 6; ++i) {
			out.xy.push_back(q[i * 2]);
			out.xy.push_back(q[i * 2 + 1]);
			out.alpha.push_back(a);
		}
	}
};

bool Uncovered(const Bitmap* mask, int x, int y)
{
	if (!mask) return true;
	return mask->GetAt(FogPoint(x, y), false);
}

} // namespace

void BuildFogMesh(const Bitmap* explored, const Bitmap* visible, const Size& fogSize, const Size& mapSize, int largeFog, FogMesh& out)
{
	out.Clear();
	FogBuilder b { fogSize, out };
	// FogRenderer::DrawFog over the whole map; screen point = cell * 32 - largeFog * 16
	auto toArea = [&](int x, int y) { return Point(x * CELL_SIZE - largeFog * CELL_SIZE / 2, y * CELL_SIZE - largeFog * CELL_SIZE / 2); };

	// DrawVPBorders: GemRB fuzzes the map edge with an opaque half-cell whenever the
	// viewport overscans it; the area edge gets the same here (the black outside the
	// map is the clear colour)
	for (int x = 0; x < mapSize.w; x += CELL_SIZE) {
		b.DrawFogCellVertices(Point(x, 0), FD_N, false);
		b.DrawFogCellVertices(Point(x, mapSize.h - 8), FD_S, false);
	}
	for (int y = 0; y < mapSize.h; y += CELL_SIZE) {
		b.DrawFogCellVertices(Point(0, y), FD_W, false);
		b.DrawFogCellVertices(Point(mapSize.w - 8, y), FD_E, false);
	}

	for (int y = 0; y < fogSize.h; y++) {
		int unexploredQueue = 0;
		int shroudedQueue = 0;
		int x = 0;
		for (; x < fogSize.w; x++) {
			if (Uncovered(explored, x, y)) {
				if (unexploredQueue) {
					b.FillFog(toArea(x - unexploredQueue, y), unexploredQueue, false);
					unexploredQueue = 0;
				}

				if (Uncovered(visible, x, y)) {
					if (shroudedQueue) {
						b.FillFog(toArea(x - shroudedQueue, y), shroudedQueue, true);
						shroudedQueue = 0;
					}
					// DrawVisibleCell
					Point sp = toArea(x, y);
					int dirs = Uncovered(visible, x, y - 1) ? FD_O : FD_N;
					if (!Uncovered(visible, x - 1, y)) dirs |= FD_W;
					if (!Uncovered(visible, x, y + 1)) dirs |= FD_S;
					if (!Uncovered(visible, x + 1, y)) dirs |= FD_E;
					if (dirs != FD_O) b.DrawFogCellVertices(sp, dirs, true);
					int smooth = FD_O;
					if (!Uncovered(visible, x - 1, y - 1)) smooth |= FD_NW;
					if (!Uncovered(visible, x + 1, y - 1)) smooth |= FD_NE;
					if (smooth != FD_O) b.DrawFogSmoothing(sp, smooth, true, dirs);
					smooth = FD_O;
					if (!Uncovered(visible, x - 1, y + 1)) smooth |= FD_SW;
					if (!Uncovered(visible, x + 1, y + 1)) smooth |= FD_SE;
					if (smooth != FD_O) b.DrawFogSmoothing(sp, smooth, true, dirs);
				} else {
					// coalesce all horizontally adjacent shrouded cells
					++shroudedQueue;
				}

				// DrawExploredCell
				Point sp = toArea(x, y);
				int dirs = Uncovered(explored, x, y - 1) ? FD_O : FD_N;
				if (!Uncovered(explored, x - 1, y)) dirs |= FD_W;
				if (!Uncovered(explored, x, y + 1)) dirs |= FD_S;
				if (!Uncovered(explored, x + 1, y)) dirs |= FD_E;
				if (dirs != FD_O) b.DrawFogCellVertices(sp, dirs, false);
				dirs = FD_O;
				if (!Uncovered(explored, x - 1, y - 1)) dirs |= FD_NW;
				if (!Uncovered(explored, x + 1, y - 1)) dirs |= FD_NE;
				if (dirs != FD_O) b.DrawFogSmoothing(sp, dirs, false, FD_O);
				dirs = FD_O;
				if (!Uncovered(explored, x - 1, y + 1)) dirs |= FD_SW;
				if (!Uncovered(explored, x + 1, y + 1)) dirs |= FD_SE;
				if (dirs != FD_O) b.DrawFogSmoothing(sp, dirs, false, FD_O);
			} else {
				// coalesce all horizontally adjacent unexplored cells
				++unexploredQueue;
				if (shroudedQueue) {
					b.FillFog(toArea(x - shroudedQueue, y), shroudedQueue, true);
					shroudedQueue = 0;
				}
			}
		}

		if (shroudedQueue) {
			b.FillFog(toArea(x - (shroudedQueue + unexploredQueue), y), shroudedQueue, true);
		}
		if (unexploredQueue) {
			b.FillFog(toArea(x - unexploredQueue, y), unexploredQueue, false);
		}
	}
}

} // namespace ie
