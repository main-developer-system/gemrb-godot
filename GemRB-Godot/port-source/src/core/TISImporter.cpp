// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB plugins/TISImporter/TISImporter.cpp: Open and the tile animations as GemRB has
// them; GetTile(int) names the tile instead of decoding it (see TISImporter.h).

#include "TISImporter.h"

#include "Interface.h"
#include "Log.h"
#include "SClassID.h"

#include <cstring>

using namespace ie;

TISImporter::~TISImporter(void)
{
	delete str;
}

bool TISImporter::Open(DataStream* stream)
{
	if (stream == NULL) {
		return false;
	}
	delete str;
	str = stream;
	// the tiles name their TIS, so the Godot side can draw them (the stream is resref.tis)
	tisRef = ResRef(std::string_view(str->filename).substr(0, str->filename.find('.')));
	char Signature[8];
	str->Read(Signature, 8);
	headerShift = 0;
	if (Signature[0] == 'T' && Signature[1] == 'I' && Signature[2] == 'S') {
		if (strncmp(Signature, "TIS V1  ", 8) != 0) {
			Log(LogLevel::Error, "TISImporter", "Not a Valid TIS file!");
			return false;
		}
		str->ReadDword(TilesCount);
		str->ReadDword(TilesSectionLen);
		str->ReadDword(headerShift);
		str->ReadDword(TileSize);
		if (TilesSectionLen == 0xc) { // 0xc for PVR, 0x1400 for palette
			hasPVRData = true;
		}
	} else {
		if (core->HasFeature(GFFlags::HAS_EE_EFFECTS)) { // hack!
			hasPVRData = true;
			TilesSectionLen = 0xc;
		}
		str->Seek(str->Tell() - 8);
	}
	return true;
}

Tile* TISImporter::GetTile(const std::vector<ieWord>& indexes,
			   unsigned short* secondary)
{
	size_t count = indexes.size();
	std::vector<Animation::frame_t> frames;
	frames.reserve(count);
	for (size_t i = 0; i < count; i++) {
		frames.push_back(GetTile(indexes[i]));
	}

	Animation ani = Animation(std::move(frames), ANI_DEFAULT_FRAMERATE);
	//pause key stops animation
	ani.gameAnimation = true;
	//the turning crystal in ar3202 (bg1) requires animations to be synced
	ani.frameIdx = 0;

	if (secondary) {
		frames.clear();
		for (size_t i = 0; i < count; i++) {
			frames.push_back(GetTile(secondary[i]));
		}
		Animation sec = Animation(std::move(frames), ANI_DEFAULT_FRAMERATE);
		return new Tile(std::move(ani), std::move(sec));
	}
	return new Tile(std::move(ani));
}

Animation::frame_t TISImporter::GetTile(int index)
{
	// GetTilePaletted's and GetTilePVR's bounds: a tile past the data is the blank tile
	bool missing;
	if (hasPVRData) {
		strpos_t pos = headerShift + index * TilesSectionLen;
		missing = str->Size() < pos + 12;
	} else {
		strpos_t pos = index * (1024 + 4096) + headerShift;
		missing = str->Size() < pos + 1024 + 4096;
	}
	if (missing) {
		// original PS:T AR0609 and AR0612 report far more tiles than are actually present :(
		if (badTile == nullptr) {
			// we only want to generate a single bad tile on demand
			badTile = std::make_shared<Sprite>();
			badTile->frame = BadTileIndex;
			badTile->source = tisRef;
			badTile->Frame = Region(0, 0, 64, 64);
		}

		// try to only report error once per file
		static const TISImporter* last_corrupt = nullptr;
		if (last_corrupt != this) {
			Log(LogLevel::Error, "TISImporter", "Corrupt WED file encountered; couldn't find any more tiles at tile {}", index);
			last_corrupt = this;
		}

		return badTile;
	}

	auto tile = std::make_shared<Sprite>();
	tile->frame = uint16_t(index);
	tile->source = tisRef;
	tile->Frame = Region(0, 0, int(TileSize), int(TileSize));
	return tile;
}

namespace ie {

// PluginMgr: the TIS class id makes a TISImporter
template<>
PluginHolder<TileSetMgr> MakePluginHolder<TileSetMgr>(int classID)
{
	if (classID != IE_TIS_CLASS_ID) return nullptr;
	return std::make_shared<TISImporter>();
}

}
