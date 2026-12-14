// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB includes/globals.h GFFlags and core/Interface.cpp game_flags: the gemrb.ini
// [resources] switches that tell the engine which game it runs. Copied verbatim.
#pragma once

#include <cstddef>
#include <cstdint>

namespace ie {

enum class GFFlags : uint32_t {
	// this enum must begin at 0 for iteration
	HAS_KAPUTZ = 0, //pst
	ALL_STRINGS_TAGGED, //bg1, pst, iwd1
	HAS_SONGLIST, //bg2
	TEAM_MOVEMENT, //pst
	UPPER_BUTTON_TEXT, //bg2
	LOWER_LABEL_TEXT, //bg2
	HAS_PARTY_INI, //iwd2
	SOUNDFOLDERS, //iwd2
	IGNORE_BUTTON_FRAMES, // all?
	ONE_BYTE_ANIMID, // pst
	HAS_DPLAYER, // not pst
	HAS_EXPTABLE, // iwd, iwd2
	HAS_BEASTS_INI, //pst; also for quests.ini
	HAS_EE_EFFECTS, //ees
	HAS_PICK_SOUND, //pst
	IWD_MAP_DIMENSIONS, //iwd, iwd2
	AUTOMAP_INI, //pst
	SMALL_FOG, //bg1, pst
	REVERSE_DOOR, //pst
	PROTAGONIST_TALKS, //pst
	HAS_SPELLLIST, //iwd2
	IWD2_SCRIPTNAME, //iwd2, iwd, how
	DIALOGUE_SCROLLS, //pst
	KNOW_WORLD, //iwd2
	REVERSE_TOHIT, //all except iwd2
	SAVE_FOR_HALF, //pst
	CHARNAMEISGABBER, //iwd2
	MAGICBIT, //iwd, iwd2
	CHECK_ABILITIES, //bg2 (others?)
	CHALLENGERATING, //iwd2
	SPELLBOOKICONHACK, //bg2
	ENHANCED_EFFECTS, //iwd2 (maybe iwd/how too)
	DEATH_ON_ZERO_STAT, //not in iwd2
	SPAWN_INI, //pst, iwd, iwd2
	IWD2_DEATHVARFORMAT, //iwd branch (maybe pst)
	RESDATA_INI, //pst
	BREAKABLE_WEAPONS, //only bg1
	RULES_3ED, //iwd2
	LEVELSLOT_PER_CLASS, //iwd2
	SELECTIVE_MAGIC_RES, //bg2, iwd2, (how)
	HAS_HIDE_IN_SHADOWS, // bg2, iwd2
	AREA_VISITED_VAR, //iwd, iwd2
	PROPER_BACKSTAB, //bg2, iwd2, how?
	ONSCREEN_TEXT, //pst
	SPECIFIC_DMG_BONUS, //how, iwd2
	STRREF_SAVEGAME, //iwd2
	SIMPLE_DISRUPTION, // ToBEx: simplified disruption
	BIOGRAPHY_RES, //iwd branch
	NO_BIOGRAPHY, //pst
	STEAL_IS_ATTACK, //bg2 for sure
	CUTSCENE_AREASCRIPTS, //bg1, maybe more
	FLEXIBLE_WMAP, //iwd
	AUTOSEARCH_HIDDEN, //all except iwd2
	PST_STATE_FLAGS, //pst complicates this
	NO_DROP_CAN_MOVE, //bg1
	JOURNAL_HAS_SECTIONS, //bg2
	CASTING_SOUNDS, //all except pst and bg1
	CASTING_SOUNDS2, //bg2
	FORCE_AREA_SCRIPT, //how and iwd2 (maybe iwd1)
	AREA_OVERRIDE, //pst maze and other hardcode
	NO_NEW_VARIABLES, //pst
	SOUNDS_INI, //iwd/how/iwd2
	USEPOINT_400, //all except pst and iwd2
	USEPOINT_200, //iwd2
	HAS_FLOAT_MENU, //pst
	NO_UNDROPPABLE, //iwd,how
	START_ACTIVE, //bg1
	INFOPOINT_DIALOGS, //pst, but only bg1 has garbage there
	IMPLICIT_AREAANIM_BACKGROUND, //idw,how,iwd2
	HEAL_ON_100PLUS, //bg1, bg2, pst
	IN_PARTY_ALLOWS_DEAD, //all except bg2
	ZERO_TIMER_IS_VALID, // how, not bg2, other unknown
	SHOP_RECHARGE, // all?
	MELEEHEADER_USESPROJECTILE, // minimally bg2
	FORCE_DIALOGPAUSE, // all except if using v1.04 DLG files (bg2, special)
	RANDOM_BANTER_DIALOGS, // bg1
	FIXED_MORALE_OPCODE, // bg2
	HAPPINESS, // all except pst and iwd2
	EFFICIENT_OR, // does the OR trigger shortcircuit on success or not? Only in iwd2
	LAYERED_WATER_TILES, // TileOverlay for water has an extra half transparent layer (all but BG1)
	CLEARING_ACTIONOVERRIDE, // bg2, not iwd2
	DAMAGE_INNOCENT_REP, // not bg1
	HAS_WEAPON_SETS, // iwd2
	HIGHLIGHT_OUTLINE_ONLY, // all
	IWD_REST_SPAWNS, // iwd1, not bgs or iwdee
	HAS_CONTINUATION, // all but iwds
	SELLABLE_CRITS_NO_CONV, // bg1, iwd1
	BETTER_OF_HEARING, // all but bg1 and psts
	GREY_DISABLED_CONTROLS, // bg1
	NAME_EVERYONE_ON_TAB, // ees
	ORDERED_KNOWN_SPELLS, // bg2, ees

	count // must be last
};

// the gemrb.ini key of each flag, in enum order
inline constexpr const char* GameFlagNames[] = {
	"HasKaputz",
	"AllStringsTagged",
	"HasSongList",
	"TeamMovement",
	"UpperButtonText",
	"LowerLabelText",
	"HasPartyIni",
	"SoundFolders",
	"IgnoreButtonFrames",
	"OneByteAnimationID",
	"HasDPLAYER",
	"HasEXPTABLE",
	"HasBeastsIni",
	"HasEEEffects",
	"HasPickSound",
	"IWDMapDimensions",
	"AutomapINI",
	"SmallFog",
	"ReverseDoor",
	"ProtagonistTalks",
	"HasSpellList",
	"IWD2ScriptName",
	"DialogueScrolls",
	"KnowWorld",
	"ReverseToHit",
	"SaveForHalfDamage",
	"CharNameIsGabber",
	"MagicBit",
	"CheckAbilities",
	"ChallengeRating",
	"SpellBookIconHack",
	"EnhancedEffects",
	"DeathOnZeroStat",
	"SpawnIni",
	"IWD2DeathVarFormat",
	"HasResDataIni",
	"BreakableWeapons",
	"3EdRules",
	"LevelslotPerClass",
	"SelectiveMagicRes",
	"HasHideInShadows",
	"AreaVisitedVar",
	"ProperBackstab",
	"OnScreenText",
	"HasSpecificDamageBonus",
	"StrrefSaveGame",
	"SimplifiedDisruption",
	"BiographyIsRes",
	"NoBiography",
	"StealIsAttack",
	"CutsceneAreascripts",
	"FlexibleWorldmap",
	"AutoSearchHidden",
	"PSTStateFlags",
	"NoDropCanMove",
	"JournalHasSections",
	"CastingSounds",
	"EnhancedCastingSounds",
	"ForceAreaScript",
	"AreaOverride",
	"NoNewVariables",
	"HasSoundsIni",
	"HasNoNPCFlag",
	"HasUsePointFlag",
	"HasFloatMenu",
	"NoUndroppable",
	"StartActive",
	"HasInfopointDialogs",
	"ImplicitAreaAnimBackground",
	"HealOn100Plus",
	"InPartyAllowsDead",
	"ZeroTimerIsValid",
	"ShopsRechargeItems",
	"MeleeHeaderUsesProjectile",
	"ForceDialogPause",
	"RandomBanterDialogs",
	"FixedMoraleOpcode",
	"Happiness",
	"EfficientORTrigger",
	"LayeredWaterTiles",
	"ClearingActionOverride",
	"DamageInnocentRep",
	"HasWeaponSets",
	"HighlightOutlineOnly",
	"IWDRestSpawns",
	"HasContinuation",
	"SellableCritsNoConv",
	"BetterOfHearing",
	"GreyDisabledControls",
	"NameEveryoneOnTab",
	"OrderedKnownSpells",
};

static_assert(sizeof(GameFlagNames) / sizeof(GameFlagNames[0]) == size_t(GFFlags::count));

} // namespace ie
