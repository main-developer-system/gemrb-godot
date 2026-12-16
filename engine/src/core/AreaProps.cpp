// SPDX-License-Identifier: GPL-2.0-or-later
#include "AreaProps.h"

#include "GameData.h"
#include "Images.h"
#include "Common.h"
#include "Log.h"
#include "ResourceManager.h"

#include <cstdlib>

namespace ie {

PathFinderCosts::PathFinderCosts(GameData& gd)
{
	auto tm = gd.LoadTable(ResRef("terrain"));
	if (!tm) {
		return;
	}

	for (int i = 0; i < 16; i++) {
		const std::string& poi = tm->QueryField(0, i);
		if (!poi.empty() && poi[0] != '*') {
			Passable[i] = PathMapFlags(std::atoi(poi.c_str()));
		}
	}
	const std::string& normal = tm->QueryField(1, 0);
	if (!normal.empty() && normal[0] != '*') {
		NormalCost = std::atoi(normal.c_str());
	}
	const std::string& additional = tm->QueryField(1, 1);
	if (!additional.empty() && additional[0] != '*') {
		AdditionalCost = std::atoi(additional.c_str());
	}
}

namespace {

	// AREImporter LoadImageAs8bit: open a BMP and keep it as palette indices.
	// GemRB converts truecolor maps to 8 bit first; none of the IE games ship such
	// maps, so a truecolor one is reduced to its red channel with a grey palette.
	std::optional<Image> LoadImageAs8bit(GameData& gd, const ResRef& resref)
	{
		auto s = gd.RM().Get(resref, RES_BMP);
		if (!s) {
			return std::nullopt;
		}
		BmpFile bmp;
		if (!bmp.Open(*s)) {
			return std::nullopt;
		}
		Image img = bmp.GetImage();
		if (!img.paletted) {
			Image grey;
			grey.width = img.width;
			grey.height = img.height;
			grey.paletted = true;
			grey.pixels.resize(size_t(img.width) * img.height);
			for (size_t i = 0; i < grey.pixels.size(); ++i) {
				grey.pixels[i] = img.pixels[i * 4];
			}
			auto pal = std::make_shared<Palette>();
			for (int i = 0; i < 256; ++i) {
				pal->SetColor(i, Color(uint8_t(i), uint8_t(i), uint8_t(i), 255));
			}
			grey.palette = pal;
			return grey;
		}
		return img;
	}

	// smoverri.2da: per-area overrides of single searchmap cells (AREImporter OverrideMaterialMap)
	void OverrideMaterialMap(GameData& gd, const ResRef& wedRef, Image& searchMap)
	{
		auto smOverride = gd.LoadTable(ResRef("smoverri"), true);
		if (!smOverride) return;

		auto areaCount = smOverride->GetRowCount();
		for (decltype(areaCount) row = 0; row < areaCount; row++) {
			if (wedRef != ResRef(smOverride->GetRowName(row))) continue;

			int x = smOverride->QueryFieldSigned(row, 0);
			int y = smOverride->QueryFieldSigned(row, 1);
			uint8_t material = uint8_t(smOverride->QueryFieldSigned(row, 2));
			if (x >= 0 && y >= 0 && x < searchMap.width && y < searchMap.height) {
				searchMap.pixels[size_t(y) * searchMap.width + x] = material;
			}
		}
	}

} // namespace

std::optional<TileProps> MakeAreaTileProps(GameData& gd, const ResRef& wedref, const Size& mapPixels, bool dayOrNight)
{
	const std::string base = wedref.Str().substr(0, 6);
	ResRef TmpResRef(base + (dayOrNight ? "LM" : "LN"));

	auto lightmap = LoadImageAs8bit(gd, TmpResRef);
	if (!lightmap) {
		Log(ERROR, "AREImporter", "No lightmap available.");
		return std::nullopt;
	}

	TmpResRef = ResRef(base + "SR");

	auto searchmap = LoadImageAs8bit(gd, TmpResRef);
	if (!searchmap) {
		Log(ERROR, "AREImporter", "No searchmap available.");
		return std::nullopt;
	}
	OverrideMaterialMap(gd, wedref, *searchmap);

	TmpResRef = ResRef(base + "HT");

	auto heightmap = LoadImageAs8bit(gd, TmpResRef);
	if (!heightmap) {
		Log(ERROR, "AREImporter", "No heightmap available.");
		return std::nullopt;
	}

	const Size propsize(mapPixels.w / SEARCHMAP_TILE_WIDTH, CeilDiv(mapPixels.h, SEARCHMAP_TILE_HEIGHT));
	const PathFinderCosts costs(gd);

	std::vector<uint32_t> props(size_t(propsize.Area()));

	// Sadly, the original data is occasionally cropped poorly and some images are a few pixels
	// smaller than they ought to be (an example is BG2 AR0325), so cells outside a map keep defaults.
	for (int y = 0; y < propsize.h; ++y) {
		for (int x = 0; x < propsize.w; ++x) {
			uint8_t r = TileProps::defaultSearchMap;
			uint8_t g = TileProps::defaultMaterial;
			uint8_t b = TileProps::defaultElevation;
			uint8_t a = TileProps::defaultLighting;

			if (x < searchmap->width && y < searchmap->height) {
				uint8_t smval = searchmap->pixels[size_t(y) * searchmap->width + x];
				smval &= 0x0f; // GemRB asserts the high nibble is clear
				r = uint8_t(costs.Passable[smval]);
				g = smval;
			}
			if (x < heightmap->width && y < heightmap->height) {
				b = heightmap->palette->GetColorAt(heightmap->pixels[size_t(y) * heightmap->width + x]).r;
			}
			if (x < lightmap->width && y < lightmap->height) {
				a = lightmap->pixels[size_t(y) * lightmap->width + x];
			}

			props[size_t(y) * propsize.w + x] = (uint32_t(r) << 24) | (uint32_t(g) << 16) | (uint32_t(b) << 8) | a;
		}
	}

	auto lightPalette = std::make_shared<std::array<Color, 256>>();
	std::copy(lightmap->palette->cbegin(), lightmap->palette->cend(), lightPalette->begin());
	return TileProps(propsize, std::move(props), std::move(lightPalette));
}

} // namespace ie
