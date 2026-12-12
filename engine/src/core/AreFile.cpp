// SPDX-License-Identifier: GPL-2.0-or-later
// Port of GemRB plugins/AREImporter/AREImporter.cpp, reading side (BG/BG2 layout).
#include "AreFile.h"

#include "GameData.h"
#include "Log.h"
#include "ResourceManager.h"

#include <cstring>

namespace ie {

namespace {
template<typename T>
T Rd(DataStream& s) { T v {}; s.ReadLE(v); return v; }
ResRef RdRef(DataStream& s) { std::string r; s.ReadFixed(r, 8); while (!r.empty() && r.back() == ' ') r.pop_back(); return ResRef(r); }
std::string RdVar(DataStream& s) { std::string r; s.ReadFixed(r, 32); while (!r.empty() && r.back() == ' ') r.pop_back(); return r; }
Point RdPoint(DataStream& s) { int16_t x = Rd<int16_t>(s), y = Rd<int16_t>(s); return Point(x, y); }
// DataStream::ReadRegion(r, true): stored as min and max corners
Region RdRegionPts(DataStream& s)
{
	Region r;
	r.origin = RdPoint(s);
	r.w = Rd<uint16_t>(s) - r.x;
	r.h = Rd<uint16_t>(s) - r.y;
	return r;
}
std::vector<Point> RdPoints(DataStream& s, size_t off, size_t count)
{
	std::vector<Point> pts(count);
	s.Seek(off);
	for (auto& p : pts) p = RdPoint(s);
	return pts;
}
// GemRB makes polygons with the stored bbox when given, else computes it
ArePolygon MakePoly(std::vector<Point> pts, const Region* bbox)
{
	return std::make_shared<Gem_Polygon>(std::move(pts), bbox);
}
}

bool AreFile::Open(std::unique_ptr<DataStream> sp, GameData& gd, AreData& a)
{
	if (!sp) return false;
	DataStream& s = *sp;
	char sig[8] = {};
	s.Read(sig, 8);
	if (strncmp(sig, "AREAV1.0", 8) == 0) {
		a.version = AREVersion::V1_0;
	} else if (strncmp(sig, "AREAV9.1", 8) == 0) {
		a.version = AREVersion::V9_1;
		Log(LogLevel::Error, "AREImporter", "ARE V9.1 (IWD2) comes with stage 14");
		return false;
	} else {
		return false;
	}
	const bool pst = gd.HasFeature("AutomapINI");
	if (pst) {
		Log(LogLevel::Error, "AREImporter", "PST areas come with stage 14");
		return false;
	}

	// Import
	a.wed = RdRef(s);
	a.lastSave = Rd<uint32_t>(s);
	a.areaFlags = Rd<uint32_t>(s);
	s.Seek(0x48);
	a.areaType = Rd<uint16_t>(s);
	a.rain = Rd<uint16_t>(s);
	a.snow = Rd<uint16_t>(s);
	a.fog = Rd<uint16_t>(s);
	a.lightning = Rd<uint16_t>(s);
	a.unknownWind = Rd<uint16_t>(s);

	uint32_t ActorStubOffset = Rd<uint32_t>(s);
	uint16_t ActorCount = Rd<uint16_t>(s);
	uint16_t InfoPointsCount = Rd<uint16_t>(s);
	uint32_t InfoPointsOffset = Rd<uint32_t>(s);
	uint32_t SpawnOffset = Rd<uint32_t>(s);
	uint32_t SpawnCount = Rd<uint32_t>(s);
	uint32_t EntrancesOffset = Rd<uint32_t>(s);
	uint32_t EntrancesCount = Rd<uint32_t>(s);
	uint32_t ContainersOffset = Rd<uint32_t>(s);
	uint16_t ContainersCount = Rd<uint16_t>(s);
	uint16_t ItemsCount = Rd<uint16_t>(s);
	(void) ItemsCount;
	uint32_t ItemsOffset = Rd<uint32_t>(s);
	uint32_t VerticesOffset = Rd<uint32_t>(s);
	uint16_t VerticesCount = Rd<uint16_t>(s);
	(void) VerticesCount;
	uint16_t AmbiCount = Rd<uint16_t>(s);
	uint32_t AmbiOffset = Rd<uint32_t>(s);
	uint32_t VariablesOffset = Rd<uint32_t>(s);
	uint32_t VariablesCount = Rd<uint32_t>(s);
	Rd<uint32_t>(s); // unused TiledObjectFlagCount and TiledObjectFlagOffset
	a.script = RdRef(s);
	uint32_t ExploredBitmapSize = Rd<uint32_t>(s);
	uint32_t ExploredBitmapOffset = Rd<uint32_t>(s);
	uint32_t DoorsCount = Rd<uint32_t>(s);
	uint32_t DoorsOffset = Rd<uint32_t>(s);
	uint32_t AnimCount = Rd<uint32_t>(s);
	uint32_t AnimOffset = Rd<uint32_t>(s);
	uint32_t TileCount = Rd<uint32_t>(s);
	uint32_t TileOffset = Rd<uint32_t>(s);
	uint32_t SongHeader = Rd<uint32_t>(s);
	uint32_t RestHeader = Rd<uint32_t>(s);
	uint32_t NoteOffset = Rd<uint32_t>(s);
	uint32_t NoteCount = Rd<uint32_t>(s);
	uint32_t TrapOffset = Rd<uint32_t>(s);
	uint32_t TrapCount = Rd<uint32_t>(s);
	a.dream[0] = RdRef(s);
	a.dream[1] = RdRef(s);

	// GetSongs
	s.Seek(SongHeader);
	for (auto& song : a.songs) song = Rd<uint32_t>(s);
	a.dayAmbients.ambient1 = RdRef(s);
	a.dayAmbients.ambient2 = RdRef(s);
	a.dayAmbients.volume = Rd<uint32_t>(s);
	a.nightAmbients.ambient1 = RdRef(s);
	a.nightAmbients.ambient2 = RdRef(s);
	a.nightAmbients.volume = Rd<uint32_t>(s);
	a.reverb = Rd<uint32_t>(s);

	// GetRestHeader
	s.Seek(RestHeader + 32);
	for (auto& r : a.rest.strref) r = Rd<uint32_t>(s);
	for (auto& r : a.rest.creResRef) r = RdRef(s);
	a.rest.creatureNum = std::min<uint16_t>(Rd<uint16_t>(s), MAX_RESCOUNT);
	a.rest.difficulty = Rd<uint16_t>(s);
	a.rest.duration = Rd<uint32_t>(s);
	a.rest.randomWalkDistance = Rd<uint16_t>(s);
	a.rest.followDistance = Rd<uint16_t>(s);
	a.rest.maximum = Rd<uint16_t>(s);
	a.rest.enabled = Rd<uint16_t>(s);
	a.rest.dayChance = Rd<uint16_t>(s);
	a.rest.nightChance = Rd<uint16_t>(s);

	// GetInfoPoint
	const bool iwdScriptName = gd.HasFeature("IWD2ScriptName");
	const bool infoDialogs = gd.HasFeature("HasInfopointDialogs");
	for (int idx = 0; idx < InfoPointsCount; ++idx) {
		s.Seek(InfoPointsOffset + idx * 0xC4);
		AreRegion ip;
		ip.name = RdVar(s);
		ip.type = Rd<uint16_t>(s);
		ip.bbox = RdRegionPts(s);
		uint16_t vertexCount = Rd<uint16_t>(s);
		uint32_t firstVertex = Rd<uint32_t>(s);
		ip.triggerValue = Rd<uint32_t>(s);
		ip.cursor = Rd<uint32_t>(s);
		ip.destination = RdRef(s);
		ip.entrance = RdVar(s);
		ip.flags = Rd<uint32_t>(s);
		ip.overheadRef = Rd<uint32_t>(s);
		ip.trapDetectionDiff = Rd<uint16_t>(s);
		ip.trapRemovalDiff = Rd<uint16_t>(s);
		ip.trapped = Rd<uint16_t>(s);
		ip.trapDetected = Rd<uint16_t>(s);
		ip.trapLaunch = RdPoint(s);
		ip.key = RdRef(s);
		ip.script = RdRef(s);
		if (iwdScriptName) {
			ip.usePoint = RdPoint(s);
			ip.altPoint.x = Rd<int32_t>(s);
			ip.altPoint.y = Rd<int32_t>(s);
			s.Skip(26);
		} else {
			ip.usePoint = RdPoint(s);
			s.Skip(36);
		}
		if (infoDialogs) {
			ip.wav = RdRef(s);
			ip.talkPos = RdPoint(s);
			ip.dialogName = Rd<uint32_t>(s);
			ip.dialog = RdRef(s);
		}
		if (vertexCount <= 1) {
			if (ip.bbox.size.IsInvalid()) {
				ip.bbox = Region(ip.usePoint.x - 7, ip.usePoint.y - 5, 16, 12);
			}
		} else if (vertexCount == 2) {
			Log(LogLevel::Error, "AREImporter", "Encountered a bogus polygon with 2 vertices!");
			continue;
		} else {
			ip.poly = MakePoly(RdPoints(s, VerticesOffset + firstVertex * 4, vertexCount), ip.bbox.size.IsInvalid() ? nullptr : &ip.bbox);
			ip.bbox = ip.poly->BBox;
		}
		a.regions.push_back(std::move(ip));
	}

	// GetContainer
	for (int idx = 0; idx < ContainersCount; ++idx) {
		s.Seek(ContainersOffset + idx * 0xC0);
		AreContainer c;
		c.name = RdVar(s);
		c.pos = RdPoint(s);
		c.type = Rd<uint16_t>(s);
		c.lockDifficulty = Rd<uint16_t>(s);
		c.flags = Rd<uint32_t>(s);
		c.trapDetectionDiff = Rd<uint16_t>(s);
		c.trapRemovalDiff = Rd<uint16_t>(s);
		c.trapped = Rd<uint16_t>(s);
		c.trapDetected = Rd<uint16_t>(s);
		c.trapLaunch = RdPoint(s);
		c.bbox = RdRegionPts(s);
		uint32_t itemIndex = Rd<uint32_t>(s);
		uint32_t itemCount = Rd<uint32_t>(s);
		c.script = RdRef(s);
		uint32_t firstIndex = Rd<uint32_t>(s);
		uint16_t vertCount = Rd<uint16_t>(s);
		Rd<uint16_t>(s); // trigger range
		s.Skip(32); // owner's scriptname
		c.key = RdRef(s);
		s.Skip(4); // break difficulty
		c.openFail = Rd<uint32_t>(s);
		if (vertCount == 0) {
			if (c.bbox.size.IsInvalid()) {
				c.bbox = Region(c.pos.x - 7, c.pos.y - 5, 16, 12);
			}
		} else {
			c.poly = MakePoly(RdPoints(s, VerticesOffset + firstIndex * 4, vertCount), &c.bbox);
		}
		// core->ReadItem: the 20-byte CRE item record
		s.Seek(ItemsOffset + itemIndex * 0x14);
		while (itemCount--) {
			CREItem it;
			it.ItemResRef = RdRef(s);
			it.Expired = Rd<uint16_t>(s);
			for (auto& u : it.Usages) u = Rd<uint16_t>(s);
			it.Flags = Rd<uint32_t>(s);
			c.items.push_back(it);
		}
		a.containers.push_back(std::move(c));
	}

	// GetDoor
	for (uint32_t idx = 0; idx < DoorsCount; ++idx) {
		s.Seek(DoorsOffset + idx * 0xC8);
		AreDoor d;
		d.longName = RdVar(s);
		d.shortName = RdRef(s);
		d.flags = Rd<uint32_t>(s);
		if (a.areaType & AT_OUTDOOR) d.flags |= DOOR_TRANSPARENT;
		uint32_t openFirstVertex = Rd<uint32_t>(s);
		uint16_t openVerticesCount = Rd<uint16_t>(s);
		uint16_t closedVerticesCount = Rd<uint16_t>(s);
		uint32_t closedFirstVertex = Rd<uint32_t>(s);
		d.openBBox = RdRegionPts(s);
		d.closedBBox = RdRegionPts(s);
		uint32_t openFirstImpeded = Rd<uint32_t>(s);
		uint16_t openImpededCount = Rd<uint16_t>(s);
		uint16_t closedImpededCount = Rd<uint16_t>(s);
		uint32_t closedFirstImpeded = Rd<uint32_t>(s);
		d.hp = Rd<uint16_t>(s);
		d.ac = Rd<uint16_t>(s);
		d.openSound = RdRef(s);
		d.closeSound = RdRef(s);
		d.cursor = Rd<uint32_t>(s);
		d.trapDetect = Rd<uint16_t>(s);
		d.trapRemoval = Rd<uint16_t>(s);
		d.trapped = Rd<uint16_t>(s);
		d.trapDetected = Rd<uint16_t>(s);
		d.trapLaunch = RdPoint(s);
		d.key = RdRef(s);
		d.script = RdRef(s);
		d.discoveryDiff = Rd<uint32_t>(s);
		d.lockDifficulty = Rd<uint32_t>(s);
		d.toOpen[0] = RdPoint(s);
		d.toOpen[1] = RdPoint(s);
		d.lockedStrRef = Rd<uint32_t>(s);
		d.linkedInfo = RdVar(s);
		d.nameStrRef = Rd<uint32_t>(s);
		d.dialog = RdRef(s);
		if (openVerticesCount) {
			d.open = MakePoly(RdPoints(s, VerticesOffset + openFirstVertex * 4, openVerticesCount), &d.openBBox);
		}
		if (closedVerticesCount) {
			d.closed = MakePoly(RdPoints(s, VerticesOffset + closedFirstVertex * 4, closedVerticesCount), &d.closedBBox);
		}
		s.Seek(VerticesOffset + openFirstImpeded * 4);
		d.openImpeded.resize(openImpededCount);
		for (auto& p : d.openImpeded) { Point q = RdPoint(s); p = SearchmapPoint(q.x, q.y); }
		s.Seek(VerticesOffset + closedFirstImpeded * 4);
		d.closedImpeded.resize(closedImpededCount);
		for (auto& p : d.closedImpeded) { Point q = RdPoint(s); p = SearchmapPoint(q.x, q.y); }
		// GemRB rewrites a 0 locked string to -1 outside library use
		if (d.lockedStrRef == 0) d.lockedStrRef = 0xffffffff;
		a.doors.push_back(std::move(d));
	}

	// GetSpawnPoint
	for (uint32_t idx = 0; idx < SpawnCount; ++idx) {
		s.Seek(SpawnOffset + idx * 0xC8);
		AreSpawn sp;
		sp.name = RdVar(s);
		sp.pos = RdPoint(s);
		std::vector<ResRef> creatures(MAX_RESCOUNT);
		for (auto& c : creatures) c = RdRef(s);
		uint16_t creatureCount = std::min<uint16_t>(Rd<uint16_t>(s), MAX_RESCOUNT);
		creatures.resize(creatureCount);
		sp.creatures = std::move(creatures);
		sp.difficulty = Rd<uint16_t>(s);
		sp.frequency = Rd<uint16_t>(s);
		if (!sp.frequency) sp.frequency = 1;
		sp.method = Rd<uint16_t>(s);
		if (sp.method & 8 /*SPF_BGT*/) sp.difficulty /= 100;
		sp.duration = Rd<uint32_t>(s);
		sp.rwdist = Rd<uint16_t>(s);
		sp.owdist = Rd<uint16_t>(s);
		sp.maximum = Rd<uint16_t>(s);
		sp.enabled = Rd<uint16_t>(s);
		sp.appearance = Rd<uint32_t>(s);
		sp.dayChance = Rd<uint16_t>(s);
		sp.nightChance = Rd<uint16_t>(s);
		a.spawns.push_back(std::move(sp));
	}

	// GetActor
	s.Seek(ActorStubOffset);
	for (int i = 0; i < ActorCount; ++i) {
		AreActor ac;
		ac.name = RdVar(s);
		ac.pos = RdPoint(s);
		ac.destination = RdPoint(s);
		ac.flags = Rd<uint32_t>(s);
		ac.spawned = Rd<uint16_t>(s);
		ac.maybeStar = Rd<uint8_t>(s);
		ac.difficultyMargin = Rd<uint8_t>(s);
		s.Skip(4); // actor animation, unused
		ac.orientation = Rd<uint32_t>(s);
		ac.removalTime = Rd<uint32_t>(s);
		ac.maxDistance = Rd<uint16_t>(s);
		s.Skip(2);
		ac.schedule = Rd<uint32_t>(s);
		ac.talkCount = Rd<uint32_t>(s);
		ac.dialog = RdRef(s);
		ac.scripts[SCR_OVERRIDE] = RdRef(s);
		ac.scripts[SCR_GENERAL] = RdRef(s);
		ac.scripts[SCR_CLASS] = RdRef(s);
		ac.scripts[SCR_RACE] = RdRef(s);
		ac.scripts[SCR_DEFAULT] = RdRef(s);
		ac.scripts[SCR_SPECIFICS] = RdRef(s);
		ac.creResRef = RdRef(s);
		uint32_t creOffset = Rd<uint32_t>(s);
		uint32_t creSize = Rd<uint32_t>(s);
		ac.altName = RdVar(s);
		s.Skip(96);
		const size_t next = s.Tell();

		ac.embedded = creOffset != 0 && !(ac.flags & AF_CRE_NOT_LOADED);
		std::unique_ptr<DataStream> cs = ac.embedded ? s.Slice(creOffset, creSize) : gd.RM().Get(ac.creResRef, RES_CRE);
		auto cre = std::make_unique<CreData>();
		if (cs && CreFile().Open(*cs, gd, *cre)) {
			ac.cre = std::move(cre);
		} else {
			Log(LogLevel::Error, "AREImporter", std::format("Couldn't read actor: {}!", ac.creResRef.Str()));
		}
		s.Seek(next);
		a.actors.push_back(std::move(ac));
	}

	// GetAreaAnimation
	s.Seek(AnimOffset);
	for (uint32_t i = 0; i < AnimCount; ++i) {
		AreAnimation an;
		an.name = RdVar(s);
		an.pos = RdPoint(s);
		an.appearance = Rd<uint32_t>(s);
		an.bam = RdRef(s);
		an.sequence = Rd<uint16_t>(s);
		an.frame = Rd<uint16_t>(s);
		an.flags = Rd<uint32_t>(s);
		an.height = Rd<int16_t>(s);
		an.transparency = Rd<uint16_t>(s);
		an.startFrameRange = Rd<uint16_t>(s);
		an.startChance = Rd<uint8_t>(s);
		an.skipCycle = Rd<uint8_t>(s);
		an.palette = RdRef(s);
		an.unknown48 = Rd<uint32_t>(s);
		a.animations.push_back(std::move(an));
	}

	// entrances
	s.Seek(EntrancesOffset);
	for (uint32_t i = 0; i < EntrancesCount; ++i) {
		AreEntrance e;
		e.name = RdVar(s);
		e.pos = RdPoint(s);
		e.face = Rd<uint16_t>(s);
		s.Skip(66);
		a.entrances.push_back(std::move(e));
	}

	// variables
	s.Seek(VariablesOffset);
	for (uint32_t i = 0; i < VariablesCount; ++i) {
		std::string name = RdVar(s);
		s.Skip(8);
		uint32_t v = Rd<uint32_t>(s);
		s.Skip(40);
		a.variables.emplace_back(std::move(name), v);
	}

	// GetAmbient
	s.Seek(AmbiOffset);
	for (int i = 0; i < AmbiCount; ++i) {
		AreAmbient am;
		am.name = RdVar(s);
		am.origin = RdPoint(s);
		am.radius = Rd<uint16_t>(s);
		s.Skip(2);
		am.pitchVariance = Rd<uint32_t>(s);
		am.gainVariance = Rd<uint16_t>(s);
		am.gain = Rd<uint16_t>(s);
		ResRef sounds[MAX_RESCOUNT];
		for (auto& r : sounds) r = RdRef(s);
		uint16_t soundCount = std::min<uint16_t>(Rd<uint16_t>(s), MAX_RESCOUNT);
		s.Skip(2);
		am.interval = Rd<uint32_t>(s) * 1000;
		am.intervalVariance = Rd<uint32_t>(s) * 1000;
		am.appearance = Rd<uint32_t>(s);
		am.flags = Rd<uint32_t>(s);
		s.Skip(64);
		for (int j = 0; j < soundCount; ++j) am.sounds.push_back(sounds[j]);
		a.ambients.push_back(std::move(am));
	}

	// GetAutomapNotes (non-PST)
	s.Seek(NoteOffset);
	for (uint32_t i = 0; i < NoteCount; ++i) {
		AreNote n;
		n.pos = RdPoint(s);
		n.strref = Rd<uint32_t>(s);
		Rd<uint16_t>(s); // location
		n.color = Rd<uint16_t>(s);
		s.Skip(40);
		a.notes.push_back(n);
	}

	// GetTrap
	for (uint32_t i = 0; i < TrapCount; ++i) {
		s.Seek(TrapOffset + i * 0x1C);
		AreTrap t;
		t.name = RdRef(s);
		uint32_t effOffset = Rd<uint32_t>(s);
		uint16_t size = Rd<uint16_t>(s);
		if (size % 0x108) {
			Log(LogLevel::Error, "AREImporter", std::format("TrapEffectSize in game: {} != {}. Clearing it", size, size / 0x108 * 0x108));
			continue;
		}
		t.projectile = Rd<uint16_t>(s);
		t.ticks = Rd<uint32_t>(s);
		t.pos = RdPoint(s);
		s.Skip(2);
		t.targetType = Rd<uint8_t>(s);
		t.owner = Rd<uint8_t>(s);
		if (auto fx = s.Slice(effOffset, size)) {
			t.effects.assign(fx->Data(), fx->Data() + fx->Size());
		}
		a.traps.push_back(std::move(t));
	}

	// GetTile
	s.Seek(TileOffset);
	for (uint32_t i = 0; i < TileCount; ++i) {
		AreTile t;
		t.name = RdVar(s);
		t.id = RdRef(s);
		t.flags = Rd<uint32_t>(s);
		s.Skip(12 + 48);
		a.tiles.push_back(std::move(t));
	}

	// explored bitmap: the caller trims it to the map's size, as GemRB does
	if (auto ex = s.Slice(ExploredBitmapOffset, ExploredBitmapSize)) {
		a.explored.assign(ex->Data(), ex->Data() + ex->Size());
	}
	return true;
}

} // namespace ie
