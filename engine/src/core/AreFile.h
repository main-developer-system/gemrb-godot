// SPDX-License-Identifier: GPL-2.0-or-later
// ARE files: GemRB plugins/AREImporter (Import + GetMap and its Get* readers), producing
// the raw area record a Map is built from, as CreFile does for creatures. What GemRB
// builds while importing (game scripts, projectiles, ambients, the actors themselves)
// is assembled from this by the area layer.
#pragma once

#include "CreFile.h"
#include "DataStream.h"
#include "Polygon.h"
#include "Region.h"
#include "ResRef.h"

#include <array>
#include <memory>
#include <string>
#include <vector>

#include "versions.h"

namespace ie {

// AREVersion is in versions.h; the value is the header growth

// Map.h AreaType bits (MapEnv)
#define AT_OUTDOOR        1
#define AT_DAYNIGHT       2
#define AT_WEATHER        4
#define AT_CITY           8
#define AT_FOREST         0x10
#define AT_DUNGEON        0x20
#define AT_EXTENDED_NIGHT 0x40
#define AT_CAN_REST_INDOORS 0x80
// area actor flags
#define AF_CRE_NOT_LOADED 1
#define AF_NAME_OVERRIDE  8
#define MAX_RESCOUNT 10

// Door flags (Door.h); IWD2 ones are remapped by FixIWD2DoorFlags (stage 14)
#define DOOR_OPEN            1
#define DOOR_LOCKED          2
#define DOOR_RESET           4
#define DOOR_DETECTABLE      8
#define DOOR_BROKEN          16
#define DOOR_CANTCLOSE       32
#define DOOR_LINKED          64
#define DOOR_SECRET          128
#define DOOR_FOUND           256
#define DOOR_TRANSPARENT     512
#define DOOR_KEY             1024
#define DOOR_SLIDE           2048
#define DOOR_WARNINGTEXTDISPLAYED 0x1000
#define DOOR_HIDDEN          8192
#define DOOR_USEUPKEY        0x4000
#define DOOR_LOCKEDINFOTEXT  0x8000
#define DOOR_WARNINGINFOTEXT 0x10000

using ArePolygon = std::shared_ptr<Gem_Polygon>; // nullptr where the object has none

struct AreRegion { // InfoPoint: trap, info or travel region
	std::string name;
	uint16_t type = 0;
	Region bbox;
	ArePolygon poly; // none if the region is a point (vertexCount <= 1)
	uint32_t triggerValue = 0, cursor = 0, flags = 0, overheadRef = 0xffffffff;
	ResRef destination;
	std::string entrance;
	uint16_t trapDetectionDiff = 0, trapRemovalDiff = 0, trapped = 0, trapDetected = 0;
	Point trapLaunch, usePoint, altPoint, talkPos;
	ResRef key, script, dialog, wav;
	uint32_t dialogName = 0xffffffff;
};

struct AreContainer {
	std::string name;
	Point pos;
	uint16_t type = 0, lockDifficulty = 0;
	uint32_t flags = 0;
	uint16_t trapDetectionDiff = 0, trapRemovalDiff = 0, trapped = 0, trapDetected = 0;
	Point trapLaunch;
	Region bbox;
	ArePolygon poly; // empty for piles
	std::vector<CREItem> items;
	ResRef script, key;
	uint32_t openFail = 0xffffffff;
};

struct AreDoor {
	std::string longName;
	ResRef shortName; // the WED door it animates
	uint32_t flags = 0;
	ArePolygon open, closed;
	Region openBBox, closedBBox;
	std::vector<SearchmapPoint> openImpeded, closedImpeded;
	uint16_t hp = 0, ac = 0;
	ResRef openSound, closeSound; // empty: GemRB's default door sounds
	uint32_t cursor = 0;
	uint16_t trapDetect = 0, trapRemoval = 0, trapped = 0, trapDetected = 0;
	Point trapLaunch;
	ResRef key, script, dialog;
	uint32_t discoveryDiff = 0, lockDifficulty = 0;
	Point toOpen[2];
	uint32_t lockedStrRef = 0xffffffff, nameStrRef = 0xffffffff;
	std::string linkedInfo;
};

struct AreSpawn {
	std::string name;
	Point pos;
	std::vector<ResRef> creatures;
	uint16_t difficulty = 0, frequency = 1, method = 0;
	uint32_t duration = 0;
	uint16_t rwdist = 0, owdist = 0, maximum = 0, enabled = 0;
	uint32_t appearance = 0;
	uint16_t dayChance = 0, nightChance = 0;
};

struct AreActor {
	std::string name; // the default name; the script name too with AF_NAME_OVERRIDE
	Point pos, destination;
	uint32_t flags = 0;
	uint16_t spawned = 0;
	uint8_t maybeStar = 0, difficultyMargin = 0;
	uint32_t orientation = 0, removalTime = 0;
	uint16_t maxDistance = 0;
	uint32_t schedule = 0, talkCount = 0;
	ResRef dialog;
	ResRef scripts[MAX_SCRIPTS];
	ResRef creResRef;
	std::string altName;
	// the creature: embedded in the area, or loaded from creResRef
	bool embedded = false;
	std::unique_ptr<CreData> cre; // nullptr if it could not be read
};

// AreaAnimation.h flags
enum : uint32_t {
	A_ANI_ACTIVE = 1, A_ANI_BLEND = 2, A_ANI_NO_SHADOW = 4, A_ANI_PLAYONCE = 8, A_ANI_SYNC = 16,
	A_ANI_RANDOM_START = 32, A_ANI_NO_WALL = 64, A_ANI_NOT_IN_FOG = 0x80, A_ANI_BACKGROUND = 0x100,
	A_ANI_ALLCYCLES = 0x200, A_ANI_PALETTE = 0x400, A_ANI_MIRROR = 0x800, A_ANI_COMBAT = 0x1000,
	A_ANI_PSTBIT14 = 0x2000
};

struct AreAnimation {
	std::string name;
	Point pos;
	uint32_t appearance = 0; // schedule bits, one per hour
	ResRef bam;
	uint16_t sequence = 0, frame = 0;
	uint32_t flags = 0;
	int16_t height = 0;
	uint16_t transparency = 0, startFrameRange = 0;
	uint8_t startChance = 0, skipCycle = 0;
	ResRef palette;
	uint32_t unknown48 = 0;
};

struct AreEntrance {
	std::string name;
	Point pos;
	uint16_t face = 0;
};

struct AreAmbient {
	std::string name;
	Point origin;
	uint16_t radius = 0;
	uint32_t pitchVariance = 0;
	uint16_t gainVariance = 0, gain = 0;
	std::vector<ResRef> sounds;
	uint32_t interval = 0, intervalVariance = 0; // ms, as GemRB stores them
	uint32_t appearance = 0, flags = 0;
};

struct AreNote {
	Point pos;
	uint32_t strref = 0xffffffff;
	uint16_t color = 0;
};

struct AreMainAmbients {
	ResRef ambient1, ambient2;
	uint32_t volume = 0;
};

struct AreRestHeader {
	std::array<uint32_t, MAX_RESCOUNT> strref {};
	std::array<ResRef, MAX_RESCOUNT> creResRef;
	uint16_t creatureNum = 0, difficulty = 0;
	uint32_t duration = 0;
	uint16_t randomWalkDistance = 0, followDistance = 0, maximum = 0, enabled = 0, dayChance = 0, nightChance = 0;
};

struct AreTile {
	std::string name;
	ResRef id;
	uint32_t flags = 0;
};

struct AreTrap { // saved unexploded projectiles (ToB)
	ResRef name;
	std::vector<uint8_t> effects; // raw EFF V2 bodies
	uint16_t projectile = 0;
	uint32_t ticks = 0;
	Point pos;
	uint8_t targetType = 0, owner = 0;
};

struct AreData {
	AREVersion version = AREVersion::V1_0;
	ResRef wed;
	uint32_t lastSave = 0, areaFlags = 0;
	uint16_t areaType = 0;
	uint16_t rain = 0, snow = 0, fog = 0, lightning = 0, unknownWind = 0;
	ResRef script, dream[2];
	std::array<uint32_t, 5> songs {};
	AreMainAmbients dayAmbients, nightAmbients;
	uint32_t reverb = 0;
	AreRestHeader rest;
	std::vector<AreRegion> regions;
	std::vector<AreContainer> containers;
	std::vector<AreDoor> doors;
	std::vector<AreSpawn> spawns;
	std::vector<AreActor> actors;
	std::vector<AreAnimation> animations;
	std::vector<AreEntrance> entrances;
	std::vector<std::pair<std::string, uint32_t>> variables;
	std::vector<AreAmbient> ambients;
	std::vector<AreNote> notes;
	std::vector<AreTrap> traps;
	std::vector<AreTile> tiles;
	std::vector<uint8_t> explored;
};

class AreFile {
public:
	// GemRB AREImporter::Import + GetMap. BG/BG2 (V1.0) only; PST's automap and
	// IWD2's V9.1 come with stage 14. Creatures are read through CreFile.
	bool Open(std::unique_ptr<DataStream> str, GameData& gd, AreData& out);
};

} // namespace ie
