// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB plugins/TISImporter. GemRB decodes each tile into a Sprite2D for its video
// driver. Godot decodes and draws the tiles here (IEArea, TisFile), so a tile's frames
// are Sprites naming their TIS tile (Sprite::frame) and the importer keeps GemRB's
// header reading, its tile animations and its handling of missing tiles.
#ifndef TISIMPORTER_H
#define TISIMPORTER_H

#include "TileSetMgr.h"

namespace ie {

class TISImporter : public TileSetMgr {
private:
	DataStream* str = nullptr;
	ieDword headerShift = 0;
	ieDword TilesCount = 0;
	ieDword TilesSectionLen = 0;
	ieDword TileSize = 64;
	bool hasPVRData = false;

	Animation::frame_t badTile; // blank tile to use to fill in bad data
	ResRef tisRef; // which TIS the tiles come from (the Godot side draws them)

public:
	// a frame whose index is this stands for GemRB's blank bad tile
	static constexpr uint16_t BadTileIndex = 0xffff;

	TISImporter() noexcept = default;
	TISImporter(const TISImporter&) = delete;
	~TISImporter() override;
	TISImporter& operator=(const TISImporter&) = delete;
	bool Open(DataStream* stream) override;
	Tile* GetTile(const std::vector<ieWord>& indexes,
		      unsigned short* secondary = NULL) override;
	Animation::frame_t GetTile(int index);
};

}

#endif
