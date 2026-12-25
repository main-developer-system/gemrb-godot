// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef TILESETMGR_H
#define TILESETMGR_H


#include "Plugin.h"
#include "globals.h"
#include "Tile.h"

#include "DataStream.h"

namespace ie {

class TileSetMgr : public Plugin {
public:
	virtual bool Open(DataStream* stream) = 0;
	virtual Tile* GetTile(const std::vector<ieWord>& indexes,
			      unsigned short* secondary = NULL) = 0;
};


// the importer for this class id: TISImporter (TISImporter.h)
template<>
PluginHolder<TileSetMgr> MakePluginHolder<TileSetMgr>(int classID);

}

#endif
