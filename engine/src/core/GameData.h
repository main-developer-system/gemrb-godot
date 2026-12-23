// SPDX-License-Identifier: GPL-2.0-or-later
// The parts of GemRB core/GameData and core/Interface that game objects reach for:
// cached tables, BAM factories and palettes, the gemrb.ini feature flags, the
// palette bitmaps (Palette16/32/256), animfps.2da and resdata.ini.
#pragma once

#include <map>

#include "StringMap.h"
#include "Animation.h"
#include "DisplayMessage.h" // GemRB GameData.h includes it, so its users see displaymsg
#include "Item.h" // likewise (GemRB GameData.h)
#include "IniFile.h"
#include "ImageMgr.h"
#include "SoundMgr.h"
#include "PalettedImageMgr.h"
#include "ResourceManager.h"
#include "SClassID.h"
#include "Tables.h"

#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "Effect.h"
#include "SrcMgr.h"
#include "versions.h"

namespace ie {

// GemRB GameData.h: the seven eyes' spells (the order of opcode_params.h's EYE_ ids)
static const ResRef SevenEyes[7] = { "spin126", "spin127", "spin128", "spin129", "spin130", "spin131", "spin132" };

class ScriptedAnimation;
class VEFObject;

class Actor;

// GemRB InterfaceConfig.h
using variables_t = StringMap<int32_t>;

template<int SIZE>
using ColorPal = std::array<Color, SIZE>;

class Item;
class Spell;
class Scriptable;
class Store;
enum class Difficulty;
enum class GUIColors : uint8_t;

// GemRB GameData.h: the rule tables' types
struct IWDIDSEntry {
	ieDword value;
	ieWord stat = USHRT_MAX;
	DiffMode relation;
};

struct SpecialSpellType {
	ResRef resref;
	int flags;
	int amount;
	int bonus_limit;
};
enum SpecialSpell {
	Identify = 1, // any spell that cannot be cast from the menu
	Silence = 2, // any spell that can be cast in silence
	Surge = 4, // any spell that cannot be cast during a wild surge
	Rest = 8, // any spell that is cast upon rest if memorized
	HealAll = 16, // any healing spell that is cast upon rest at more than one target (healing circle, mass cure)
	AreaTarget = 32, // any spell that requires their ability header targets changed to area (knock)
	DeadTarget = 64, // any spell that can target dead actors despite its target type being 1 (pst)
	NoClone = 128, // any spell that shouldn't be copied to simulacra
};

struct SurgeSpell {
	ResRef spell;
	ieStrRef message;
};

// weapon styles and bonuses
enum class WS : uint16_t {
	None,
	TwoHanded,
	SingleWeapon,
	SwordAndShield,
	TwoWeapons,

	count
};
enum class WSB : uint16_t {
	DamageRight,
	DamageLeft,
	THAC0Left,
	THAC0Right,
	ACBase,
	ACMissile,
	Speed,
	CriticalRoll,

	count
};

// item usability array
struct ItemUseType {
	ResRef table; // which table contains the stat usability flags
	ieByte stat; // which actor stat we talk about
	ieByte mcol; // which column should be matched against the stat
	ieByte vcol; // which column has the bit value for it
	ieByte which; // which item dword should be used (1 = kit)
};

struct Explore {
	int LargeFog;
	// NOTE: iwds supported also much higher values than 30, but there is no known need for that #1460
	static constexpr int MaxVisibility = 30;
	int VisibilityPerimeter = 0; // calculated from MaxVisibility
	std::array<std::vector<SearchmapPoint>, MaxVisibility> VisibilityMasks;
	bool inited = false;

	void Init() noexcept;
	const Explore* Get() // used to delay init, so GFFlags can get loaded beforehand
	{
		if (!inited) {
			Init();
			inited = true;
		}
		return this;
	}

private:
	void AddLOS(int destx, int desty, int slot);
};

class MoviePlayer;

class GameData {
public:
	// GemRB GameData::GetEffect: an EFF resource, cached (InterfaceRules.cpp)
	std::unique_ptr<Effect> GetEffect(const ResRef& resname);
	ResRefMap<std::unique_ptr<Effect>> EffectCache;
	SrcMgr SrcManager;
	using index_t = Table2DA::index_t;
	GameData(const ResourceManager& rm, const std::string& gemrbDataPath, const std::string& gameType);
	~GameData(); // in the .cpp, where Item is complete

	// GemRB GameData: stores are read once (STOImporter) and kept until saved
	Store* GetStore(const ResRef& resRef);
	/** saves a store to the cache and frees it */
	void SaveStore(Store* store);
	/** saves all stores in the cache */
	void SaveAllStores();
	using StoreMap = ResRefMap<Store*>;
	StoreMap stores;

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
	// GemRB GameData::GetBAMSprite: one frame of a BAM (cycle -1: by frame index alone)
	Holder<Sprite2D> GetBAMSprite(const ResRef& resRef, int cycle, int frame, bool silent = false);
	// GemRB GameData::GetAnySprite: a BAM frame, else a static image
	Holder<Sprite2D> GetAnySprite(const ResRef& resRef, int cycle, int frame, bool silent = true);
	// GemRB GameData::GetFactoryResourceAs / AddFactoryResource. Only BAMs are factory
	// resources in the ported core (GemRB also caches BMP image factories, a drawing matter).
	template<typename T>
	std::shared_ptr<T> GetFactoryResourceAs(const ResRef& resName, uint16_t type, bool silent = false)
	{
		static_assert(std::is_same_v<std::remove_const_t<T>, AnimationFactory>, "only BAM factories are cached");
		if (resName.IsEmpty() || type != IE_BAM_CLASS_ID) return nullptr;
		return std::const_pointer_cast<std::remove_const_t<T>>(GetFactory(resName, silent));
	}
	template<typename T, typename... ARGS>
	std::shared_ptr<T> AddFactoryResource(ARGS&&... args)
	{
		static_assert(std::is_same_v<std::remove_const_t<T>, AnimationFactory>, "only BAM factories are cached");
		auto obj = std::make_shared<T>(std::forward<ARGS>(args)...);
		std::lock_guard<std::mutex> g(lock);
		factories[ResRef(obj->ResRefName()).Key()] = obj;
		return obj;
	}
	bool Exists(const ResRef& ref, uint16_t type, bool silent = false) const;
	// GemRB ResourceManager::GetResourceStream (GameData is a ResourceManager there): the
	// caller owns the stream; nullptr, with an error unless silent, if it is missing
	DataStream* GetResourceStream(const ResRef& name, uint16_t type, bool silent = false) const;
	Actor* GetCreature(const ResRef& creature, unsigned int PartySlot = 0);
	/** GemRB GameData::LoadCreature: into the party or the NPCs; the slot it got, or -1 */
	int LoadCreature(const ResRef& creature, unsigned int PartySlot, bool character = false, CREVersion versionOverride = CREVersion::GemRB);
	// GemRB GameData::GetSpell / FreeSpell: an SPL through the SPL importer, cached
	const Spell* GetSpell(const ResRef& resname, bool silent = false);
	void FreeSpell(const Spell* spl, const ResRef& name, bool free = false) {}

	// GemRB GameData's game rule queries (GameDataRules.cpp, ported by name with
	// tools/port_interface_part.py from the list in tools/gamedata/Rules.txt)
	int GetRacialTHAC0Bonus(ieDword proficiency, const std::string& raceName);
	bool HasInfravision(const std::string& raceName);
	int GetSpellAbilityDie(const Actor* target, int which);
	int GetTrapSaveBonus(ieDword level, int cls);
	int GetTrapLimit(Scriptable* trapper);
	int GetSummoningLimit(ieDword sex);
	int GetWeaponStyleAPRBonus(int row, int col);
	int GetReputationMod(int column);
	int GetAreaAlias(const ResRef& areaName);
	int GetSpecialSpell(const ResRef& resref);
	const std::vector<SpecialSpellType>& GetSpecialSpells() const { return SpecialSpells; }
	int CheckSpecialSpell(const ResRef& resRef, const Actor* actor);
	const SurgeSpell& GetSurgeSpell(unsigned int idx);
	const IWDIDSEntry& GetSpellProt(index_t idx);
	ResRef GetFist(int cls, int level);
	int GetMonkBonus(int bonusType, int level, const Actor* actor = nullptr);
	int GetWeaponStyleBonus(WS style, int stars, WSB bonusType);
	int GetWSpecialBonus(int bonusType, int stars);
	const std::vector<int>& GetBonusSpells(int ability);
	ieByte GetItemAnimation(const ResRef& itemRef);
	const std::vector<ItemUseType>& GetItemUse();
	int GetMiscRule(const Table2DA::key_t& rowName);
	int GetDifficultyMod(ieDword mod, Difficulty difficulty);
	int GetXPBonus(ieDword bonusType, ieDword level);
	int GetVBData(const Table2DA::key_t& rowName);
	std::vector<ResRef> castingGlows;
	std::vector<ResRef> castingHits;
	std::vector<int> castingSounds;
	std::vector<ResRef> spellHits;
	Explore Visibility;
	// GemRB: VVC/BAM effects, item sounds
	std::unique_ptr<ScriptedAnimation> GetScriptedAnimation(const ResRef& resRef, bool doublehint);
	std::unique_ptr<VEFObject> GetVEFObject(const ResRef& vefRef, bool doublehint);
	bool GetItemSound(ResRef& Sound, ieDword ItemType, FixedString<2> ID, ieDword Col); // ID: CharAnimations AnimRef
	int GetSwingCount(ieDword ItemType);
	void ReadItemSounds();
	std::map<size_t, std::vector<ResRef>> ItemSounds;
	// GemRB ResourceManager::GetResourceHolder. Only images come through it in the ported
	// core, and those are Godot's to decode (ImageMgr.h): the holder is there when the
	// image is (as GemRB's would be), and its sprite carries the image size only.
	// PLT paper dolls come through it too, as GemRB's PalettedImageMgr (PalettedImageMgr.h).
	template<typename T, typename NAME>
	ResourceHolder<T> GetResourceHolder(const NAME& name, bool silent = false, ieWord = 0) const
	{
		if constexpr (std::is_same_v<T, PalettedImageMgr>) {
			return PalettedHolder(ResRef(name), silent);
		} else if constexpr (std::is_same_v<T, SoundMgr>) {
			return SoundHolder(std::string(name.c_str()), silent);
		} else {
			static_assert(std::is_same_v<T, ImageMgr>, "only images and sounds are fetched as resource holders");
			return ImageHolder(ResRef(name));
		}
	}
	ResourceHolder<ImageMgr> ImageHolder(const ResRef& name) const;
	// a sound by name, or by folder/name under the game's sounds folder (IWD2's sound sets)
	ResourceHolder<SoundMgr> SoundHolder(const std::string& name, bool silent) const;
	bool SoundExists(const std::string& name) const;
	// a movie, by the player for its type (GetResourceHolder<MoviePlayer>)
	std::shared_ptr<MoviePlayer> MovieHolder(const ResRef& name) const;
	ResourceHolder<PalettedImageMgr> PalettedHolder(const ResRef& name, bool silent) const;
	// GemRB GameData::GetPalette: the palette of a (BMP) image, cached.
	std::shared_ptr<Palette> GetPalette(const ResRef& ref); // GemRB returns Holder<Palette>

	// GemRB Interface::HasFeature, from gemrb.ini [resources].
	bool HasFeature(const char* name) const { return gemrbIni.GetBool("resources", name, false); }
	// GameData::GetStepTime, from gemrb.ini (Interface::LoadGemRBINI); defaults to BG2's value
	int GetStepTime() const { return gemrbIni.GetInt("resources", "StepTime", 566); }
	const IniFile& GemRBIni() const { return gemrbIni; }
	// resdata.ini (EE) or sounds.ini; nullptr if the game has neither.
	const IniFile* GetResDataINI() const { return resdata ? &*resdata : nullptr; }

	// GemRB GameData: the GUI colors of colors.2da, by name
	void PreloadColors();
	const Color& GetColor(const TableMgr::key_t& row) const;
	void ModifyColor(GUIColors idx, const Color& newColor);
	std::map<std::string, Color, std::less<>> colors;

	const ColorPal<16>& GetPalette16(uint8_t idx) const { return idx >= palettes16.size() ? palettes16[0] : palettes16[idx]; }
	const ColorPal<32>& GetPalette32(uint8_t idx) const { return idx >= palettes32.size() ? palettes32[0] : palettes32[idx]; }
	const ColorPal<256>& GetPalette256(uint8_t idx) const { return idx >= palettes256.size() ? palettes256[0] : palettes256[idx]; }

	// GemRB Interface::GetAnimationFPS (animfps.2da).
	float GetAnimationFPS(const ResRef& anim);

	// GemRB's game dictionary values that rendering reads ("Translucent Shadows" ...).
	int GetVar(const std::string& name, int def = 0) const;
	void SetVar(const std::string& name, int value) { vars.Set(name, value); }
	/** GemRB Interface::SaveConfig: writes the defaults.ini keys with their current values to gem-<INIConfig> in the game folder */
	bool SaveConfig() const;
	const std::string& IniConfig() const { return iniConfig; }
	const std::string& ConfigPath() const { return configPath; }
	variables_t vars; // GemRB Interface::vars (Interface::GetDictionary returns it): case-insensitive, as GemRB

private:
	template<int SIZE>
	bool LoadPalette(const std::string& resref, std::vector<ColorPal<SIZE>>& palettes);

	const ResourceManager& rm;
	std::string gameType;
	std::string configPath; // the game folder
	std::string iniConfig;  // INIConfig from gemrb.ini (baldur.ini...)
	IniFile gemrbIni;
	std::unique_ptr<IniFile> resdata;
	std::vector<ColorPal<16>> palettes16;
	std::vector<ColorPal<32>> palettes32;
	std::vector<ColorPal<256>> palettes256;
	std::mutex lock;
	std::unordered_map<uint64_t, std::shared_ptr<const Table2DA>> tables;
	std::unordered_map<uint64_t, std::shared_ptr<IdsTable>> symbols;
	std::unordered_map<uint64_t, std::shared_ptr<const AnimationFactory>> factories;
	std::unordered_map<uint64_t, std::shared_ptr<Palette>> paletteCache;
	std::unordered_map<uint64_t, std::unique_ptr<Item>> itemCache;
	std::shared_ptr<const Table2DA> animFPS;
	std::unordered_map<uint64_t, std::unique_ptr<Spell>> spellCache;
	// GemRB GameData's rule caches
	void ReadSpellProtTable();
	ResRefMap<ieDword> AreaAliasTable;
	std::vector<int> weaponStyleAPRBonus;
	std::vector<IWDIDSEntry> spellProt;
	std::vector<SpecialSpellType> SpecialSpells;
	std::vector<SurgeSpell> SurgeSpells;
	std::vector<std::vector<int>> bonusSpells;
	Size weaponStyleAPRBonusMax {};
	ResRefMap<ieByte> itemAnims;
	std::vector<ItemUseType> itemUse;
	bool animFPSLoaded = false;
};

} // namespace ie
