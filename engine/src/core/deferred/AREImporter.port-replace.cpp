#include "AreaProps.h"
// GemRB decodes the lightmap, searchmap and heightmap into Sprite2Ds and packs them into
// a props image through its video driver. AreaProps.cpp does the same per-pixel work
// (defaults for cropped maps, smoverri.2da overrides, terrain.2da passability) on our
// decoded images, and TileProps keeps the packed cells itself.
// replaces: static Holder<Sprite2D> LoadImageAs8bit(
// replaces: static void OverrideMaterialMap(
// replaces: static TileProps MakeTileProps(
static TileProps MakeTileProps(const TileMap* tm, const ResRef& wedref, bool day_or_night)
{
	auto props = ie::MakeAreaTileProps(*core->gamedata, wedref, tm->GetMapSize(), day_or_night);
	if (!props) {
		throw std::runtime_error("No lightmap, searchmap or heightmap available.");
	}
	return std::move(*props);
}
