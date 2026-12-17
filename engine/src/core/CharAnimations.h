// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once


#include "Animation.h"
#include "EnumIndex.h"
#include "Images.h" // Palette
#include "Orientation.h"
#include "ie_types.h"

#include <array>
#include <memory>

namespace ie {

class GameData;

#define AV_PREFIX1     0
#define AV_PREFIX2     1
#define AV_PREFIX3     2
#define AV_PREFIX4     3
#define AV_ANIMTYPE    4
#define AV_CIRCLESIZE  5
#define AV_USE_PALETTE 6
#define AV_SIZE        7

#define MAX_ANIMS 19

#define IE_ANI_ATTACK           0
#define IE_ANI_AWAKE            1
#define IE_ANI_CAST             2
#define IE_ANI_CONJURE          3
#define IE_ANI_DAMAGE           4
#define IE_ANI_DIE              5
#define IE_ANI_HEAD_TURN        6
#define IE_ANI_READY            7
#define IE_ANI_SHOOT            8
#define IE_ANI_TWITCH           9
#define IE_ANI_WALK             10
#define IE_ANI_ATTACK_SLASH     11
#define IE_ANI_ATTACK_BACKSLASH 12
#define IE_ANI_ATTACK_JAB       13
#define IE_ANI_EMERGE           14
#define IE_ANI_HIDE             15
#define IE_ANI_RUN              15 //pst has no hide, i hope
#define IE_ANI_SLEEP            16
#define IE_ANI_GET_UP           17
#define IE_ANI_PST_START        18
// NOTE: update MAX_ANIMS if you add more!

//BG2, IWD animation types
#define IE_ANI_CODE_MIRROR   0
#define IE_ANI_ONE_FILE      1
#define IE_ANI_FOUR_FILES    2
#define IE_ANI_TWO_FILES     3
#define IE_ANI_CODE_MIRROR_2 4
#define IE_ANI_SIX_FILES_2   5 //MOGR
#define IE_ANI_TWENTYTWO     6
#define IE_ANI_BIRD          7
#define IE_ANI_SIX_FILES     8 //MCAR/MWYV
#define IE_ANI_TWO_FILES_3   9 //iwd animations
#define IE_ANI_TWO_FILES_2   10 //low res bg1 anim
#define IE_ANI_FOUR_FRAMES   11 //wyvern anims
#define IE_ANI_NINE_FRAMES   12 //dragon anims
#define IE_ANI_FRAGMENT      13 //fragment animation
#define IE_ANI_FOUR_FILES_2  14 //METT
#define IE_ANI_CODE_MIRROR_3 15 //MSPS
#define IE_ANI_TWO_FILES_3B  16 //iwd animations (eg. MBBM)
#define IE_ANI_TWO_PIECE     17 //MAKH
#define IE_ANI_FOUR_FILES_3  18 //mostly civilians
#define IE_ANI_TWO_FILES_4   19
#define IE_ANI_FOUR_FRAMES_2 20 //MDEM
#define IE_ANI_TWO_FILES_5   21 //MMEL
#define IE_ANI_TWO_FILES_3C  22 //iwd animations (eg. MWDR)

//PST animation types
#define IE_ANI_PST_ANIMATION_1 56 //full animation
#define IE_ANI_PST_GHOST       57 //no orientations
#define IE_ANI_PST_STAND       58 //has orientations
#define IE_ANI_PST_ANIMATION_2 59 //full animation std-->stc
#define IE_ANI_PST_ANIMATION_3 60 //full animation stc-->std

//armour levels
#define IE_ANI_NO_ARMOR     0
#define IE_ANI_LIGHT_ARMOR  1
#define IE_ANI_MEDIUM_ARMOR 2
#define IE_ANI_HEAVY_ARMOR  3

#define IE_ANI_WEAPON_1H      0
#define IE_ANI_WEAPON_2H      1
#define IE_ANI_WEAPON_2W      2
#define IE_ANI_WEAPON_INVALID 100

#define IE_ANI_RANGED_BOW   0
#define IE_ANI_RANGED_XBOW  1
#define IE_ANI_RANGED_THROW 2

//special flags
#define AV_NO_BODY_HEAT    1
#define AV_BUFFET_IMMUNITY 0x1000

enum class PaletteType : uint8_t {
	MAIN,
	MAIN_2,
	MAIN_3,
	MAIN_4,
	MAIN_5,
	WEAPON,
	OFFHAND,
	HELMET,
	MAX,

	count = MAX
};

struct AvatarStruct {
	/* entries from avatars.2da */
	unsigned int AnimID = 0;
	FixedString<8> PaletteType;
	FixedString<8> Prefixes[4];
	unsigned char AnimationType = 0;
	unsigned char CircleSize = 0;
	char Size = 0;

	/* comes from bloodclr.2da */
	char BloodColor = 0;
	unsigned int Flags = 0;

	/* resdata.ini entries */
	unsigned int WalkScale = 0; /* 1000 / walkscale */
	unsigned int RunScale = 0; /* 1000 / runscale */
	int Bestiary = -1;

	/* comes from walksnd.2da */
	FixedString<8> WalkSound;
	uint8_t WalkSoundCount = 0;

	/* comes from stances.2da */
	unsigned char StanceOverride[MAX_ANIMS] {};

	FixedString<8> ShadowAnimation;
};

struct EquipResRefData;

using AnimRef = FixedString<2>;

// GemRB core/Palette.h

class CharAnimations {
public:
	// using shared_ptr<Animation> because several orientations can share the same animation
	using PartAnim = std::vector<std::shared_ptr<Animation>>;
	using OrientAnim = std::array<PartAnim, MAX_ORIENT>;
	using StanceAnim = std::array<OrientAnim, MAX_ANIMS>;

	const ieDword* Colors = nullptr; // these are the custom color indices
	RGBModifier ColorMods[UnderType(PaletteType::MAX) * 8]; // color modification effects
	tick_t lastModUpdate = 0;
	RGBModifier GlobalColorMod; // global color modification effect

	EnumArray<PaletteType, bool> change;
	EnumArray<PaletteType, std::shared_ptr<Palette>> PartPalettes;
	EnumArray<PaletteType, std::shared_ptr<Palette>> ModPartPalettes;
	std::shared_ptr<Palette> shadowPalette;
	size_t AvatarsRowNum;
	unsigned char ArmorType = 0, WeaponType = 0, RangedType = 0;
	FixedString<8> ResRefBase;
	EnumArray<PaletteType, FixedString<8>> PaletteResRef;
	unsigned char previousStanceID = 0;
	unsigned char nextStanceID = 0;
	unsigned char stanceID = 0;
	bool autoSwitchOnEnd = false;
	bool lockPalette = false;

	CharAnimations(GameData& gd, unsigned int AnimID, ieDword ArmourLevel);
	CharAnimations(unsigned int AnimID, ieDword ArmourLevel); // GemRB's: the engine's game data
	CharAnimations(const CharAnimations&) = delete;
	~CharAnimations();
	CharAnimations& operator=(const CharAnimations&) = delete;

	void SetArmourLevel(int ArmourLevel);
	void SetRangedType(int Ranged);
	void SetWeaponType(unsigned char WeaponType);
	void SetHelmetRef(AnimRef ref);
	void SetWeaponRef(AnimRef ref);
	void SetOffhandRef(AnimRef ref);
	void SetColors(const ieDword* Colors);
	void CheckColorMod();
	void SetupColors(PaletteType type);
	void LockPalette(const ieDword* Colors);

	// returns an array of animations of size GetTotalPartCount()
	const PartAnim* GetAnimation(unsigned char Stance, orient_t Orient);
	int GetTotalPartCount() const;
	const int* GetZOrder(unsigned char Orient) const;
	const PartAnim* GetShadowAnimation(unsigned char Stance, orient_t OXrient);

	// returns Palette for a given part (unlocked)
	std::shared_ptr<Palette> GetPartPalette(int part) const; // TODO: clean this up
	std::shared_ptr<Palette> GetShadowPalette() const;

	static size_t GetAvatarsCount();
	static const AvatarStruct& GetAvatarStruct(size_t RowNum);
	unsigned int GetAnimationID() const;
	int GetCircleSize() const;
	const FixedString<8>& GetPaletteType() const;
	int GetAnimType() const;
	char GetSize() const;
	int GetBloodColor() const;
	unsigned int GetFlags() const;
	const FixedString<8>& GetWalkSound() const;
	int GetWalkSoundCount() const;
	const FixedString<8>& GetArmourLevel(int ArmourLevel) const;
	void PulseRGBModifiers();

private:
	void DropAnims();
	void InitAvatarsTable() const;
	int GetActorPartCount() const;
	void AddPSTSuffix(FixedString<8>& dest, unsigned char AnimID,
			  unsigned char& Cycle, orient_t Orient) const;
	void AddFFSuffix(FixedString<8>& dest, unsigned char AnimID,
			 unsigned char& Cycle, orient_t Orient, int Part) const;
	void AddFF2Suffix(FixedString<8>& dest, unsigned char AnimID,
			  unsigned char& Cycle, orient_t Orient, int Part) const;
	void AddHLSuffix(FixedString<8>& dest, unsigned char AnimID,
			 unsigned char& Cycle, orient_t Orient) const;
	void AddNFSuffix(FixedString<8>& dest, unsigned char AnimID,
			 unsigned char& Cycle, orient_t Orient, int Part) const;
	void AddVHR2Suffix(FixedString<8>& dest, unsigned char AnimID,
			   unsigned char& Cycle, orient_t Orient) const;
	void AddVHRSuffix(FixedString<8>& dest, unsigned char AnimID,
			  unsigned char& Cycle, orient_t Orient, EquipResRefData& equip) const;
	void AddVHR3Suffix(FixedString<8>& dest, unsigned char AnimID,
			   unsigned char& Cycle, orient_t Orient) const;
	void GetVHREquipmentRef(FixedString<8>& dest, unsigned char& Cycle,
				AnimRef equipRef, bool offhand, const EquipResRefData& equip) const;
	void AddSixSuffix(FixedString<8>& dest, unsigned char AnimID,
			  unsigned char& Cycle, orient_t Orient) const;
	void AddTwoPieceSuffix(FixedString<8>& dest, unsigned char AnimID,
			       unsigned char& Cycle, orient_t Orient, int Part) const;
	void AddMHRSuffix(FixedString<8>& dest, unsigned char AnimID,
			  unsigned char& Cycle, orient_t Orient, EquipResRefData& equip) const;
	void GetMHREquipmentRef(FixedString<8>& dest, unsigned char& Cycle,
				AnimRef equipRef, bool offhand, const EquipResRefData& equip) const;
	void AddMMRSuffix(FixedString<8>& dest, unsigned char AnimID,
			  unsigned char& Cycle, orient_t Orient, bool mirror) const;
	void AddMMR2Suffix(FixedString<8>& dest, unsigned char AnimID,
			   unsigned char& Cycle, orient_t Orient) const;
	void AddTwoFileSuffix(FixedString<8>& dest, unsigned char AnimID,
			      unsigned char& Cycle, orient_t Orient) const;
	void AddTwoFiles5Suffix(FixedString<8>& dest, unsigned char AnimID,
				unsigned char& Cycle, orient_t Orient) const;
	void AddLRSuffix(FixedString<8>& dest, unsigned char AnimID,
			 unsigned char& Cycle, orient_t Orient, EquipResRefData& equip) const;
	void AddLRSuffix2(FixedString<8>& dest, unsigned char StanceID,
			  unsigned char& Cycle, orient_t Orient, EquipResRefData& EquipData) const;
	void GetLREquipmentRef(FixedString<8>& dest, unsigned char& Cycle,
			       AnimRef equipRef, bool offhand, const EquipResRefData& equip) const;
	void AddLR2Suffix(FixedString<8>& dest, unsigned char AnimID,
			  unsigned char& Cycle, orient_t Orient) const;
	void AddLR3Suffix(FixedString<8>& dest, unsigned char AnimID,
			  unsigned char& Cycle, orient_t Orient) const;
	void GetAnimResRef(unsigned char AnimID, orient_t Orient,
			   FixedString<8>& dest, unsigned char& Cycle, int Part, EquipResRefData& equip) const;
	void GetEquipmentResRef(AnimRef equipRef, bool offhand,
				FixedString<8>& dest, unsigned char& Cycle, const EquipResRefData& equip) const;
	unsigned char MaybeOverrideStance(unsigned char stance) const;
	void MaybeUpdateMainPalette(const Animation&);

	using AvatarTable_t = std::vector<AvatarStruct>;
	// GemRB keeps one process-wide table; it is loaded on first use from that game's data.
	struct AvatarTableLoader final {
		AvatarTable_t table;
		static const AvatarTable_t& Get(GameData* gd = nullptr);

	private:
		explicit AvatarTableLoader(GameData& gd) noexcept;
	};

	GameData& gd;
	const AvatarTable_t& AvatarTable;


	StanceAnim Anims;
	StanceAnim shadowAnimations;

	AnimRef HelmetRef;
	AnimRef WeaponRef;
	AnimRef OffhandRef;
};

Palette SetupPaperdollColours(const GameData& gd, const ieDword* Colors, unsigned int type) noexcept;
// GemRB's signature, on the running game's data
Palette SetupPaperdollColours(const ieDword* Colors, unsigned int type) noexcept;
Holder<Sprite2D> GetPaperdollImage(const ResRef& resref, const ieDword* colors, Holder<Sprite2D>& picture2, unsigned int type);
Palette SetupRGBModification(const std::shared_ptr<Palette>& src, const RGBModifier* mods, PaletteType type) noexcept;
Palette SetupGlobalRGBModification(const std::shared_ptr<Palette>& src, const RGBModifier& mod) noexcept;


}

