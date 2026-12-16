// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB AREImporter MakeTileProps and PathFinderCosts: the per-area search, material,
// height and light maps packed into TileProps.
#pragma once

#include "ResRef.h"
#include "TileProps.h"

#include <optional>

namespace ie {

class GameData;

// terrain.2da: which PathMapFlags each of the 16 searchmap materials stands for,
// and the base and extra step costs (GemRB AREImporter PathFinderCosts).
struct PathFinderCosts {
	PathMapFlags Passable[16] = {
		PathMapFlags::NO_SEE,
		PathMapFlags::PASSABLE,
		PathMapFlags::PASSABLE,
		PathMapFlags::PASSABLE,
		PathMapFlags::PASSABLE,
		PathMapFlags::PASSABLE,
		PathMapFlags::PASSABLE,
		PathMapFlags::PASSABLE,
		PathMapFlags::IMPASSABLE,
		PathMapFlags::PASSABLE,
		PathMapFlags::SIDEWALL,
		PathMapFlags::IMPASSABLE,
		PathMapFlags::IMPASSABLE,
		PathMapFlags::IMPASSABLE,
		PathMapFlags::PASSABLE | PathMapFlags::TRAVEL,
		PathMapFlags::PASSABLE
	};
	int NormalCost = 10;
	int AdditionalCost = 4;

	explicit PathFinderCosts(GameData& gd);
};

// Builds the props for an area whose WED is wedref and whose tile map measures
// mapPixels. dayOrNight picks the LM (day) or LN (night) lightmap.
// Returns nothing when a map is missing; GemRB throws "No lightmap/searchmap/heightmap available."
std::optional<TileProps> MakeAreaTileProps(GameData& gd, const ResRef& wedref, const Size& mapPixels, bool dayOrNight);

} // namespace ie
