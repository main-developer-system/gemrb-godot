// SPDX-License-Identifier: GPL-2.0-or-later
// The parts of GemRB core/GameData and core/Interface that game objects reach for:
// cached tables, BAM factories and palettes, the gemrb.ini feature flags, the
// palette bitmaps (Palette16/32/256), animfps.2da and resdata.ini.
#pragma once

#include <map>

#include "StringMap.h"
#include "Animation.h"
#include "IniFile.h"
#include "ResourceManager.h"
#include "Tables.h"

#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace ie {

// GemRB InterfaceConfig.h
using variables_t = StringMap<int32_t>;

template<int SIZE>
using ColorPal = std::array<Color, SIZE>;

class Item;

class GameData {
public:
	GameData(const ResourceManager& rm, const std::string& gemrbDataPath, const std::string& gameType);
	~GameData(); // in the .cpp, where Item is complete

	const ResourceManager& RM() const { return rm; }
	const std::string& GameType() const { return gameType; }

	// GemRB GameData::LoadTable (cached; nullptr if missing).
	std::shared_ptr<const Table2DA> LoadTable(const ResRef& name, bool silent = false);
	// GameData::GetItem: an ITM, loaded once and cached; nullptr if missing
	Item* GetItem(const ResRef& resname, bool silent = false);
	void FreeItem(Item const* itm, const ResRef& name, bool free = false) {}

	// GameData::ReadResRefTable: column 0 of each row, "*" read as empty
	bool ReadResRefTable(const ResRef& tableName, std::vector<ResRef>& data);
	std::vector<ResRef> defaultSounds; // defsound.2da, indexed by DS_* (defsounds.h)

	// Interface::LoadSymbol + GetSymbol: an IDS table, cached; mutable because the script
	// engine adds gemact/gemtrig symbols to it, as GemRB does
	std::shared_ptr<IdsTable> LoadSymbol(const ResRef& name);
	// GemRB GetFactoryResourceAs<AnimationFactory>(ref, IE_BAM_CLASS_ID): cached.
	std::shared_ptr<const AnimationFactory> GetFactory(const ResRef& ref, bool silent = false);
	bool Exists(const ResRef& ref, uint16_t type, bool silent = false) const;
	// GemRB GameData::GetPalette: the palette of a (BMP) image, cached.
	std::shared_ptr<const Palette> GetPalette(const ResRef& ref);

	// GemRB Interface::HasFeature, from gemrb.ini [resources].
	bool HasFeature(const char* name) const { return gemrbIni.GetBool("resources", name, false); }
	// GameData::GetStepTime, from gemrb.ini (Interface::LoadGemRBINI); defaults to BG2's value
	int GetStepTime() const { return gemrbIni.GetInt("resources", "StepTime", 566); }
	const IniFile& GemRBIni() const { return gemrbIni; }
	// resdata.ini (EE) or sounds.ini; nullptr if the game has neither.
	const IniFile* GetResDataINI() const { return resdata ? &*resdata : nullptr; }

	const ColorPal<16>& GetPalette16(uint8_t idx) const { return idx >= palettes16.size() ? palettes16[0] : palettes16[idx]; }
	const ColorPal<32>& GetPalette32(uint8_t idx) const { return idx >= palettes32.size() ? palettes32[0] : palettes32[idx]; }
	const ColorPal<256>& GetPalette256(uint8_t idx) const { return idx >= palettes256.size() ? palettes256[0] : palettes256[idx]; }

	// GemRB Interface::GetAnimationFPS (animfps.2da).
	float GetAnimationFPS(const ResRef& anim);

	// GemRB's game dictionary values that rendering reads ("Translucent Shadows" ...).
	int GetVar(const std::string& name, int def = 0) const;
	void SetVar(const std::string& name, int value) { vars.Set(name, value); }
	variables_t vars; // GemRB Interface::vars (Interface::GetDictionary returns it): case-insensitive, as GemRB

private:
	template<int SIZE>
	bool LoadPalette(const std::string& resref, std::vector<ColorPal<SIZE>>& palettes);

	const ResourceManager& rm;
	std::string gameType;
	IniFile gemrbIni;
	std::unique_ptr<IniFile> resdata;
	std::vector<ColorPal<16>> palettes16;
	std::vector<ColorPal<32>> palettes32;
	std::vector<ColorPal<256>> palettes256;
	std::mutex lock;
	std::unordered_map<uint64_t, std::shared_ptr<const Table2DA>> tables;
	std::unordered_map<uint64_t, std::shared_ptr<IdsTable>> symbols;
	std::unordered_map<uint64_t, std::shared_ptr<const AnimationFactory>> factories;
	std::unordered_map<uint64_t, std::shared_ptr<const Palette>> paletteCache;
	std::unordered_map<uint64_t, std::unique_ptr<Item>> itemCache;
	std::shared_ptr<const Table2DA> animFPS;
	bool animFPSLoaded = false;
};

} // namespace ie
