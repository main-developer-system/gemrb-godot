// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/TileOverlay: the part of a tile overlay the game state touches. GemRB's
// overlay also owns the tile sprites and draws them; ours are drawn by the Godot area
// (IEArea), which reads tileIndex from here. Doors flip it (Door::ToggleTiles), as do
// the ChangeTileState script actions.
#pragma once

#include <cstdint>
#include <vector>

namespace ie {

struct Tile {
	// which of the tile's two looks shows (0 or 1: a door's open and closed art)
	uint8_t tileIndex = 0;
};

class TileOverlay {
public:
	explicit TileOverlay(size_t count) : tiles(count) {}
	std::vector<Tile> tiles;
};

} // namespace ie
