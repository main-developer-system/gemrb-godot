// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Interface.h"
#include "GameData.h"
#include "WMPImporter.h"

#include "GameData.h"
#include "ImageMgr.h"

#include "Log.h"

using namespace ie;

WMPImporter::~WMPImporter(void)
{
	delete str1;
	delete str2;
}

bool WMPImporter::Open(DataStream* stream1, DataStream* stream2)
{
	if (stream1 == nullptr && stream2 == nullptr) {
		return false;
	}
	delete str1;
	delete str2;
	str1 = stream1;
	str2 = stream2;

	char Signature[8];

	if (str1) {
		str1->Read(Signature, 8);
		if (strncmp(Signature, "WMAPV1.0", 8) != 0) {
			Log(LogLevel::Error, "WMPImporter", "'{}' is not a valid WMP File",
			    stream1->filename);
			return false;
		}
		str1->ReadDword(WorldMapsCount1);
		str1->ReadDword(WorldMapsOffset1);
	} else {
		WorldMapsCount1 = 0;
		WorldMapsOffset1 = 0;
	}

	if (str2) {
		str2->Read(Signature, 8);
		if (strncmp(Signature, "WMAPV1.0", 8) != 0) {
			Log(LogLevel::Error, "WMPImporter", "'{}' is not a valid WMP File",
			    stream2->filename);
			return false;
		}
		str2->ReadDword(WorldMapsCount2);
		str2->ReadDword(WorldMapsOffset2);
	} else {
		WorldMapsCount2 = 0;
		WorldMapsOffset2 = 0;
	}

	WorldMapsCount = WorldMapsCount1 + WorldMapsCount2;
	return true;
}

std::unique_ptr<WorldMapArray> WMPImporter::GetWorldMapArray() const
{
	assert(WorldMapsCount == WorldMapsCount1 + WorldMapsCount2);

	auto ma = std::make_unique<WorldMapArray>(WorldMapsCount);
	for (unsigned int i = 0; i < WorldMapsCount1; i++) {
		WorldMap* m = ma->NewWorldMap(i);
		GetWorldMap(str1, m, i);
	}

	for (unsigned int i = 0; i < WorldMapsCount2; i++) {
		WorldMap* m = ma->NewWorldMap(i + WorldMapsCount1);
		GetWorldMap(str2, m, i);
	}
	return ma;
}

void WMPImporter::GetWorldMap(DataStream* str, WorldMap* m, unsigned int index) const
{
	unsigned int WorldMapsOffset;
	ieDword AreaEntriesCount, AreaEntriesOffset, AreaLinksCount, AreaLinksOffset;

	if (index && str == str2) {
		WorldMapsOffset = WorldMapsOffset2;
	} else {
		WorldMapsOffset = WorldMapsOffset1;
	}

	str->Seek(WorldMapsOffset + index * 184, GEM_STREAM_START);
	str->ReadResRef(m->MapResRef);
	str->ReadDword(m->Width);
	str->ReadDword(m->Height);
	str->ReadDword(m->MapNumber);
	str->ReadStrRef(m->AreaName);
	str->ReadDword(m->unknown1);
	str->ReadDword(m->unknown2);
	str->ReadDword(AreaEntriesCount);
	str->ReadDword(AreaEntriesOffset);
	str->ReadDword(AreaLinksOffset);
	str->ReadDword(AreaLinksCount);
	str->ReadResRef(m->MapIconResRef);
	str->ReadDword(m->Flags);
	str->Read(m->endGarbage.data(), m->endGarbage.size());

	// Load map bitmap
	ResourceHolder<ImageMgr> mos = core->gamedata->GetResourceHolder<ImageMgr>(m->MapResRef);
	if (!mos) {
		error("WMPImporter", "Worldmap image not found.");
	} else {
		m->SetMapMOS(mos->GetSprite2D());
		if (!m->GetMapMOS()) {
			error("WMPImporter", "Worldmap image malformed!");
		}
	}

	// Load location icon bam
	auto af = core->gamedata->GetFactoryResourceAs<AnimationFactory>(m->MapIconResRef, IE_BAM_CLASS_ID);
	if (af) {
		m->SetMapIcons(std::move(af));
	}

	str->Seek(AreaEntriesOffset, GEM_STREAM_START);


	WMPAreaLink al;
	for (unsigned int i = 0; i < AreaEntriesCount; i++) {
		m->SetAreaEntry(i, GetAreaEntry(str));
	}

	str->Seek(AreaLinksOffset, GEM_STREAM_START);
	for (unsigned int i = 0; i < AreaLinksCount; i++) {
		m->SetAreaLink(i, GetAreaLink(str, &al));
	}
}

WMPAreaEntry WMPImporter::GetAreaEntry(DataStream* str) const
{
	WMPAreaEntry ae;

	str->ReadResRef(ae.AreaName);
	str->ReadResRef(ae.AreaResRef);
	str->ReadVariable(ae.ScriptName);
	ieDword tmpDword;
	str->ReadDword(tmpDword);
	str->ReadDword(ae.IconSeq);
	//this should be set after iconseq is known
	ae.SetAreaStatus(tmpDword, BitOp::SET);
	ieDword coord;
	str->ReadDword(coord);
	ae.pos.x = coord;
	str->ReadDword(coord);
	ae.pos.y = coord;
	str->ReadStrRef(ae.LocCaptionName);
	str->ReadStrRef(ae.LocTooltipName);
	str->ReadResRef(ae.LoadScreenResRef);

	for (WMPDirection dir : EnumIterator<WMPDirection>()) {
		str->ReadDword(ae.AreaLinksIndex[dir]);
		str->ReadDword(ae.AreaLinksCount[dir]);
	}
	str->Seek(128, GEM_CURRENT_POS);

	return ae;
}

WMPAreaLink* WMPImporter::GetAreaLink(DataStream* str, WMPAreaLink* al) const
{
	str->ReadDword(al->AreaIndex);
	str->ReadVariable(al->DestEntryPoint);
	str->ReadDword(al->DistanceScale);
	str->ReadDword(al->DirectionFlags);
	for (auto& ref : al->EncounterAreaResRef) {
		str->ReadResRef(ref);
	}
	str->ReadDword(al->EncounterChance);
	str->Seek(128, GEM_CURRENT_POS);

	return al;
}

int WMPImporter::GetStoredFileSize(const WorldMapArray* wmap, unsigned int index)
{
	assert(!index || !wmap->IsSingle());

	int headersize = 16;
	int WorldMapsOffset;

	WorldMapsCount = wmap->GetMapCount();
	if (index > WorldMapsCount || index > 1) return 0;

	WorldMapsOffset = headersize;
	if (index) {
		WorldMapsCount2 = 0;
	} else {
		WorldMapsCount1 = 0;
	}

	for (unsigned int i = index; i < WorldMapsCount; i++) {
		if (index) {
			WorldMapsCount2++;
		} else {
			WorldMapsCount1++;
		}

		headersize += 184;
		const WorldMap* map = wmap->GetWorldMap(i);

		headersize += map->GetEntryCount() * 240;
		headersize += map->GetLinkCount() * 216;

		//put the first array into the first map
		//the rest into the second map if not single
		if (!wmap->IsSingle() && !index) {
			break;
		}
	}

	if (index) {
		WorldMapsOffset2 = WorldMapsOffset;
	} else {
		WorldMapsOffset1 = WorldMapsOffset;
	}
	return headersize;
}




int WMPImporter::PutMaps(DataStream* stream1, DataStream* stream2, const WorldMapArray* wmap) const
{
	int ret = PutMap(stream1, wmap, 0);
	if (ret) return ret;

	if (stream2 && !wmap->IsSingle()) {
		ret = PutMap(stream2, wmap, 1);
	}
	return ret;
}



#include "SClassID.h"

namespace ie {

// PluginMgr: the WMP class id makes a WMPImporter
template<>
PluginHolder<WorldMapMgr> MakePluginHolder<WorldMapMgr>(int classID)
{
	if (classID != IE_WMP_CLASS_ID) return nullptr;
	return std::make_shared<WMPImporter>();
}

}
