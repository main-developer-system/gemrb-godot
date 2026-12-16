// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "TileOverlay.h"

#include "Game.h" // for GetGlobalTint
#include "Interface.h"

namespace ie {

TileOverlay::TileOverlay(Size size) noexcept
	: size(size)
{}

void TileOverlay::AddTile(Tile&& tile)
{
	tiles.push_back(std::move(tile));
}



}
