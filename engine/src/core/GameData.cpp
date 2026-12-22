// SPDX-License-Identifier: GPL-2.0-or-later
#include "GameData.h"
#include "FileStream.h"
#include "PalettedImageMgr.h"
#include "script/ScriptUnported.h"
#include "StoreMgr.h"
#include "Store.h"

#include "ActorMgr.h"
#include "Spell.h"
#include "SpellMgr.h"
#include "SClassID.h"

#include "ITMImporter.h"
#include "Item.h"
#include "Log.h"
#include "ImageMgr.h"
#include "Video.h"
#include <cstring>
#include <filesystem>
#include <fstream>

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
	configPath = gamePath;
	iniConfig = cfg;
	// read from our version of the config if it is present (Interface::Init)
	std::string gemCfg = "gem-" + cfg;
	if (auto s = DataStream::OpenFile(ResolveCasePath(gamePath, gemCfg))) {
		haveOverrides = overrides.Open(*s);
	} else if (auto s2 = DataStream::OpenFile(ResolveCasePath(gamePath, cfg))) {
		haveOverrides = overrides.Open(*s2);
	}
	if (haveDefaults) {
		for (const auto& group : defaults.Sections()) {
			for (const auto& key : group.keyOrder) {
				if (vars.Contains(key)) continue;
				int value = atoi(group.Get(key)->c_str());
				vars.Set(key, haveOverrides ? overrides.GetInt(group.name, key, value) : value);
			}
		}
	}
}

bool GameData::SaveConfig() const
{
	std::string gemrbINI = iniConfig;
	if (iniConfig.compare(0, 4, "gem-") != 0) {
		gemrbINI = "gem-" + iniConfig;
	}
	const std::string iniPath = (std::filesystem::path(configPath) / gemrbINI).string();
	std::ofstream fs(iniPath, std::ios::binary | std::ios::trunc);
	if (!fs) {
		return false;
	}

	IniFile defaultsINI;
	auto s = rm.Get(ResRef("defaults"), RES_INI);
	if (s && defaultsINI.Open(*s)) {
		// dump the formatted default config options to the file
		std::string contents;
		for (const auto& group : defaultsINI.Sections()) {
			contents += "[" + group.name + "]\n";
			for (const auto& key : group.keyOrder) {
				contents += key + " = " + std::to_string(vars.Get(key, 0)) + "\n";
			}
		}
		fs.write(contents.data(), std::streamsize(contents.size()));
	} else {
		Log(LogLevel::Error, "Core", "Unable to open GemRB defaults. Cannot determine what values to write to " + iniPath + ".");
	}
	return true;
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
				c = (*img.palette)[img.pixels[size_t(y) * img.width + x]];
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

// GemRB ImageMgr::GetSprite2D: the importer's pixels in a sprite of the video driver
Holder<Sprite2D> ImageMgr::GetSprite2D()
{
	const Region frame(Point(), size);
	if (!decoded || !VideoDriver || image.width <= 0 || image.height <= 0) return MakeHolder<Sprite2D>(frame);
	const size_t bytes = image.pixels.size();
	void* px = malloc(bytes);
	std::memcpy(px, image.pixels.data(), bytes);
	if (image.paletted) {
		auto pal = image.palette ? std::make_shared<Palette>(*image.palette) : std::make_shared<Palette>();
		return VideoDriver->CreateSprite(frame, px, PixelFormat::Paletted8Bit(pal, image.hasColorKey, image.colorKey));
	}
	// Images.h RGBA8: bytes R, G, B, A. The truecolor images come from MOS and 24/32-bit BMP,
	// whose GemRB importers both key out pure green (MOSImporter, BMPImporter::GetSprite2D)
	static const PixelFormat rgba(0, 0, 0, 0, 0, 8, 16, 24, 0x000000FF, 0x0000FF00, 0x00FF0000, 0xFF000000, 4, 32, 0xFF00FF00, true, false, nullptr);
	return VideoDriver->CreateSprite(frame, px, rgba);
}

// GemRB's image importers by preference (ResourceManager tries them in this order):
// the size comes from each format's header, the pixels are Godot's (IEResources)
// GemRB's plugin manager makes a PLTImporter for an IE_PLT_CLASS_ID resource
ResourceHolder<PalettedImageMgr> GameData::PalettedHolder(const ResRef& name, bool silent) const
{
	auto s = rm.Get(name, IE_PLT_CLASS_ID);
	if (!s) {
		if (!silent) Log(LogLevel::Error, "ResourceManager", "Couldn't find '{}' (type {:#x}).", name, IE_PLT_CLASS_ID);
		return nullptr;
	}
	auto plt = std::make_shared<PLTImporter>();
	if (!plt->Import(s.get())) return nullptr;
	return plt;
}

ResourceHolder<ImageMgr> GameData::ImageHolder(const ResRef& name) const
{
	if (auto s = rm.Get(name, IE_BMP_CLASS_ID)) {
		BmpFile bmp;
		if (bmp.Open(*s)) return std::make_shared<ImageMgr>(bmp.GetImage());
		// BITMAPFILEHEADER (14) then BITMAPINFOHEADER: width at 18, height at 22 (negative: top-down)
		int32_t w = 0, h = 0;
		if (s->Seek(18) && s->ReadScalar(w) > 0 && s->ReadScalar(h) > 0) {
			return std::make_shared<ImageMgr>(Size(w, h < 0 ? -h : h));
		}
		return nullptr;
	}
	if (auto s = rm.Get(name, IE_MOS_CLASS_ID)) {
		MosFile mos;
		if (mos.Open(*s)) return std::make_shared<ImageMgr>(mos.GetImage());
		return nullptr;
	}
	if (auto s = rm.Get(name, IE_PNG_CLASS_ID)) {
		// IHDR follows the 8-byte signature and the chunk's length and type: big-endian width, height
		uint8_t b[8];
		if (s->Seek(16) && s->Read(b, 8)) {
			int w = (b[0] << 24) | (b[1] << 16) | (b[2] << 8) | b[3];
			int h = (b[4] << 24) | (b[5] << 16) | (b[6] << 8) | b[7];
			return std::make_shared<ImageMgr>(Size(w, h));
		}
	}
	return nullptr;
}

bool GameData::Exists(const ResRef& ref, uint16_t type, bool) const { return rm.Exists(ref, type); }

std::shared_ptr<Palette> GameData::GetPalette(const ResRef& ref)
{
	std::lock_guard<std::mutex> g(lock);
	auto it = paletteCache.find(ref.Key());
	if (it != paletteCache.end()) return it->second;
	std::shared_ptr<Palette> pal;
	if (auto s = rm.Get(ref, RES_BMP)) {
		BmpFile bmp;
		if (bmp.Open(*s)) {
			Image img = bmp.GetImage();
			if (img.paletted && img.palette) {
				// GemRB GameData::GetPalette: MakeHolder<Palette>(true), a named palette
				auto named = std::make_shared<Palette>(true);
				named->CopyColors(0, img.palette->cbegin(), img.palette->cend());
				pal = named;
			}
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
	return vars.Get(name, def);
}

DataStream* GameData::GetResourceStream(const ResRef& name, uint16_t type, bool silent) const
{
	auto str = rm.Get(name, type);
	if (!str && !silent) {
		Log(LogLevel::Error, "ResourceManager", "Couldn't find '{}' (type {:#x}).", name, type);
	}
	// GemRB KEYImporter::GetResource: a resource's stream is named resref.ext wherever it
	// came from
	if (str) {
		const char* ext = TypeExt(type);
		str->filename = std::string(name.c_str()) + "." + (ext ? ext : "");
	}
	return str.release();
}

// GemRB GameData::GetCreature
Actor* GameData::GetCreature(const ResRef& creature, unsigned int PartySlot)
{
	DataStream* ds = GetResourceStream(creature, IE_CRE_CLASS_ID);
	auto actormgr = GetImporter<ActorMgr>(IE_CRE_CLASS_ID, ds);
	if (!actormgr) {
		return 0;
	}
	Actor* actor = actormgr->GetActor(PartySlot);
	return actor;
}

// GemRB GameData::GetSpell, cached the way GetItem is here
const Spell* GameData::GetSpell(const ResRef& resname, bool silent)
{
	if (resname.IsEmpty()) {
		return nullptr;
	}
	{
		std::lock_guard<std::mutex> g(lock);
		auto found = spellCache.find(resname.Key());
		if (found != spellCache.end()) {
			return found->second.get();
		}
	}
	DataStream* str = GetResourceStream(resname, IE_SPL_CLASS_ID, silent);
	PluginHolder<SpellMgr> sm = MakePluginHolder<SpellMgr>(IE_SPL_CLASS_ID);
	if (!sm) {
		delete str;
		return nullptr;
	}
	if (!sm->Open(str)) {
		return nullptr;
	}

	auto newSpell = std::make_unique<Spell>();
	newSpell->Name = resname;
	sm->GetSpell(newSpell.get(), silent);
	std::lock_guard<std::mutex> g(lock);
	auto& slot = spellCache[resname.Key()];
	if (!slot) slot = std::move(newSpell);
	return slot.get();
}

GameData::~GameData()
{
	while (!stores.empty()) {
		Store* store = stores.begin()->second;
		stores.erase(stores.begin());
		delete store;
	}
}

Store* GameData::GetStore(const ResRef& resRef)
{
	StoreMap::iterator it = stores.find(resRef);
	if (it != stores.end()) {
		return it->second;
	}

	DataStream* str = GetResourceStream(resRef, IE_STO_CLASS_ID);
	PluginHolder<StoreMgr> sm = MakePluginHolder<StoreMgr>(IE_STO_CLASS_ID);
	if (sm == nullptr) {
		delete str;
		return nullptr;
	}
	if (!sm->Open(str)) {
		return nullptr;
	}

	Store* store = sm->GetStore(new Store());
	if (store == nullptr) {
		return nullptr;
	}

	store->Name = resRef;
	stores[store->Name] = store;
	return store;
}

void GameData::SaveStore(Store* store)
{
	if (!store)
		return;
	StoreMap::iterator it = stores.find(store->Name);
	if (it == stores.end()) {
		error("GameData", "Saving a store that wasn't cached.");
	}

	PluginHolder<StoreMgr> sm = MakePluginHolder<StoreMgr>(IE_STO_CLASS_ID);
	if (sm == nullptr) {
		error("GameData", "Can't save store to cache.");
	}

	FileStream str;

	if (!str.Create(store->Name.c_str(), IE_STO_CLASS_ID)) {
		error("GameData", "Can't create file while saving store.");
	}
	if (!sm->PutStore(&str, store)) {
		error("GameData", "Error saving store.");
	}

	stores.erase(it);
	delete store;
}

void GameData::SaveAllStores()
{
	while (!stores.empty()) {
		SaveStore(stores.begin()->second);
	}
}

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

namespace ie {

Holder<Sprite2D> GameData::GetBAMSprite(const ResRef& resRef, int cycle, int frame, bool silent)
{
	Holder<Sprite2D> tspr;
	auto af = GetFactory(resRef, silent);
	if (!af) return nullptr;
	if (cycle == -1)
		tspr = af->GetFrameWithoutCycle((unsigned short) frame);
	else
		tspr = af->GetFrame((unsigned short) frame, (unsigned char) cycle);
	return tspr;
}

}

namespace ie {

Holder<Sprite2D> GameData::GetAnySprite(const ResRef& resRef, int cycle, int frame, bool silent)
{
	Holder<Sprite2D> img = GetBAMSprite(resRef, cycle, frame, silent);
	if (img) return img;
	if (frame > 0) return nullptr;

	// try static image formats to support PNG
	ResourceHolder<ImageMgr> im = GetResourceHolder<ImageMgr>(resRef);
	if (im) {
		img = im->GetSprite2D();
	}
	return img;
}

}

namespace ie {

// preload converted colors
void GameData::PreloadColors()
{
	AutoTable colorTable = LoadTable("colors", true);
	assert(colorTable);
	for (TableMgr::index_t r = 0; r < colorTable->GetRowCount(); r++) {
		ieDword c = colorTable->QueryFieldUnsigned<ieDword>(r, 0);
		colors[colorTable->GetRowName(r)] = Color(c);
	}
}

const Color& GameData::GetColor(const TableMgr::key_t& row) const
{
	const auto it = colors.find(row);
	if (it != colors.end()) {
		return it->second;
	}
	return ColorRed;
}

void GameData::ModifyColor(GUIColors idx, const Color& newColor)
{
	colors[displaymsg->GetColorName(idx)] = newColor;
}

}
