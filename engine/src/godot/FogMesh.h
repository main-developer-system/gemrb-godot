// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB FogRenderer.cpp, geometry path: the fog of war as black triangles with per-vertex
// alpha, built from the Map's ExploredBitmap and VisibleBitmap.
#pragma once

#include "Bitmap.h"
#include "Region.h"

#include <cstdint>
#include <vector>

namespace ie {

// FogRenderer in geometry mode (GemRB's default when the video driver draws raw
// geometry): black triangles with per-vertex alpha, fanned from each cell centre
struct FogMesh {
	std::vector<float> xy;          // 2 per vertex, area pixels
	std::vector<uint8_t> alpha;     // 1 per vertex, 0-255 (colour is always black)
	void Clear() { xy.clear(); alpha.clear(); }
};

void BuildFogMesh(const Bitmap* explored, const Bitmap* visible, const Size& fogSize, const Size& mapSize, int largeFog, FogMesh& out);


} // namespace ie
