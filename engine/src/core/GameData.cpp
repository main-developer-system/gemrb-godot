// SPDX-License-Identifier: GPL-2.0-or-later
#include "GameData.h"

#include "ITMImporter.h"
#include "Item.h"
#include "Log.h"

namespace ie {

GameData::GameData(const ResourceManager& rm_, const std::string& gamePath, const std::string& type)
	: rm(rm_), gameType(type)
{
	if (auto s = rm.Get(ResRef("gemrb"), RES_INI)) gemrbIni.Open(*s);
	else Log(LogLevel::Error, "GameData", "gemrb.ini not found for game type " + type);

	// GemRB Interface::Init: resdata.ini or sounds.ini, by feature flag.
	bool hasResData = HasFeature("HasResDataIni");
	if (hasResData || HasFeature("HasSoundsIni")) {
		if (auto s = rm.Get(ResRef(hasResData ? "resdata" : "sounds"), RES_INI)) {
			resdata = std::make_unique<IniFile>();
			if (!resdata->Open(*s)) resdata.reset();
		}
	}

	// GemRB Interface::Init: LoadPalette<16/32/256>(Palette16/32/256 from gemrb.ini).
	LoadPalette<16>(gemrbIni.GetString("resources", "Palette16", "MPALETTE"), palettes16);
	LoadPalette<32>(gemrbIni.GetString("resources", "Palette32", "PAL32"), palettes32);
	LoadPalette<256>(gemrbIni.GetString("resources", "Palette256", "MPAL256"), palettes256);

	// GemRB Interface::InitializeVarsWithINI: defaults.ini, overridden by the game's ini.
	IniFile defaults, overrides;
	bool haveDefaults = false, haveOverrides = false;
	if (auto s = rm.Get(ResRef("defaults"), RES_INI)) haveDefaults = defaults.Open(*s);
	std::string cfg = gemrbIni.GetString("resources", "INIConfig", "baldur.ini");
	if (auto s = DataStream::OpenFile(ResolveCasePath(gamePath, cfg))) haveOverrides = overrides.Open(*s);
	if (haveDefaults) {
		for (const auto& group : defaults.Sections()) {
			for (const auto& key : group.keyOrder) {
				if (vars.count(key)) continue;
				int value = atoi(group.Get(key)->c_str());
				vars[key] = haveOverrides ? overrides.GetInt(group.name, key, value) : value;
			}
		}
	}
}

template<int SIZE>
bool GameData::LoadPalette(const std::string& resref, std::vector<ColorPal<SIZE>>& palettes)
{
	auto s = rm.Get(ResRef(resref), RES_BMP);
	if (!s) return false;
	BmpFile bmp;
	if (!bmp.Open(*s)) return false;
	Image img = bmp.GetImage();
	palettes.resize(img.height);
	int w = std::min(SIZE, img.width);
	for (int y = 0; y < img.height; ++y) {
		for (int x = 0; x < w; ++x) {
			Color c;
			if (img.paletted) {
				c = img.palette->colors[img.pixels[size_t(y) * img.width + x]];
			} else {
				const uint8_t* p = &img.pixels[(size_t(y) * img.width + x) * 4];
				c = Color { p[0], p[1], p[2], p[3] };
			}
			c.a = 0xff;
			palettes[y][x] = c;
		}
	}
	return true;
}

std::shared_ptr<const Table2DA> GameData::LoadTable(const ResRef& name, bool silent)
{
	std::lock_guard<std::mutex> g(lock);
	auto it = tables.find(name.Key());
	if (it != tables.end()) return it->second;
	std::shared_ptr<Table2DA> t;
	if (auto s = rm.Get(name, RES_2DA)) {
		t = std::make_shared<Table2DA>();
		if (!t->Open(*s)) t.reset();
	}
	if (!t && !silent) Log(LogLevel::Warning, "GameData", "Cannot find " + name.Str() + ".2da");
	tables[name.Key()] = t;
	return t;
}

std::shared_ptr<IdsTable> GameData::LoadSymbol(const ResRef& name)
{
	std::lock_guard<std::mutex> g(lock);
	auto it = symbols.find(name.Key());
	if (it != symbols.end()) return it->second;
	std::shared_ptr<IdsTable> t;
	if (auto s = rm.Get(name, RES_IDS)) {
		t = std::make_shared<IdsTable>();
		if (!t->Open(*s)) t.reset();
	}
	symbols[name.Key()] = t;
	return t;
}

std::shared_ptr<const AnimationFactory> GameData::GetFactory(const ResRef& ref, bool silent)
{
	{
		std::lock_guard<std::mutex> g(lock);
		auto it = factories.find(ref.Key());
		if (it != factories.end()) return it->second;
	}
	float fps = GetAnimationFPS(ref);
	std::shared_ptr<AnimationFactory> f;
	if (auto s = rm.Get(ref, RES_BAM)) {
		f = std::make_shared<AnimationFactory>(ref.Str(), std::move(s), fps);
		if (!f->Valid()) f.reset();
	}
	if (!f && !silent) Log(LogLevel::Warning, "GameData", "Cannot load BAM " + ref.Str());
	std::lock_guard<std::mutex> g(lock);
	factories[ref.Key()] = f;
	return f;
}

bool GameData::Exists(const ResRef& ref, uint16_t type, bool) const { return rm.Exists(ref, type); }

std::shared_ptr<const Palette> GameData::GetPalette(const ResRef& ref)
{
	std::lock_guard<std::mutex> g(lock);
	auto it = paletteCache.find(ref.Key());
	if (it != paletteCache.end()) return it->second;
	std::shared_ptr<const Palette> pal;
	if (auto s = rm.Get(ref, RES_BMP)) {
		BmpFile bmp;
		if (bmp.Open(*s)) {
			Image img = bmp.GetImage();
			if (img.paletted && img.palette) pal = img.palette;
		}
	}
	paletteCache[ref.Key()] = pal;
	return pal;
}

float GameData::GetAnimationFPS(const ResRef& anim)
{
	if (!animFPSLoaded) {
		animFPS = LoadTable(ResRef("animfps"), true);
		animFPSLoaded = true;
	}
	if (!animFPS) return ANI_DEFAULT_FRAMERATE;
	for (Table2DA::index_t i = 0; i < animFPS->GetRowCount(); ++i) {
		if (ResRef(animFPS->GetRowName(i)) != anim) continue;
		return float(strtounsigned<unsigned int>(animFPS->QueryField(i, 0).c_str()));
	}
	return ANI_DEFAULT_FRAMERATE;
}

int GameData::GetVar(const std::string& name, int def) const
{
	auto it = vars.find(name);
	return it == vars.end() ? def : it->second;
}

GameData::~GameData() = default;

Item* GameData::GetItem(const ResRef& resname, bool silent)
{
	if (resname.IsEmpty()) {
		return nullptr;
	}
	{
		std::lock_guard<std::mutex> g(lock);
		auto found = itemCache.find(resname.Key());
		if (found != itemCache.end()) {
			return found->second.get();
		}
	}
	// imported unlocked: the importer loads tables, which take the same lock
	auto str = rm.Get(resname, RES_ITM);
	if (!str) {
		if (!silent) Log(LogLevel::Error, "GameData", "Cannot find item {}.", resname);
		return nullptr;
	}
	ITMImporter sm;
	if (!sm.Open(str.release())) {
		return nullptr;
	}
	auto newItem = std::make_unique<Item>();
	newItem->Name = resname;
	sm.GetItem(newItem.get());
	std::lock_guard<std::mutex> g(lock);
	auto& slot = itemCache[resname.Key()];
	if (!slot) slot = std::move(newItem); // another thread may have loaded it meanwhile
	return slot.get();
}

bool GameData::ReadResRefTable(const ResRef& tableName, std::vector<ResRef>& data)
{
	if (!data.empty()) {
		data.clear();
	}
	auto tm = LoadTable(tableName);
	if (!tm) {
		Log(LogLevel::Error, "GameData", "Cannot find {}.2da.", tableName);
		return false;
	}

	Table2DA::index_t count = tm->GetRowCount();
	data.resize(count);
	for (Table2DA::index_t i = 0; i < count; i++) {
		data[i] = ResRef(tm->QueryField(i, 0));
		// * marks an empty resource
		if (data[i][0] == '*') {
			data[i] = ResRef();
		}
	}
	return true;
}

} // namespace ie
