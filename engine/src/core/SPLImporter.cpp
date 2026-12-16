// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Interface.h"
#include "GameData.h"
#include "SPLImporter.h"

#include "EffectMgr.h"
#include "Interface.h"
#include "Plugin.h"
#include "SClassID.h"
#include "Tables.h"

#include "Log.h"

using namespace ie;



SPLImporter::~SPLImporter(void)
{
	delete str;
}

bool SPLImporter::Open(DataStream* stream)
{
	if (stream == nullptr) {
		return false;
	}
	delete str;
	str = stream;
	char Signature[8];
	str->Read(Signature, 8);
	if (strncmp(Signature, "SPL V1  ", 8) == 0) {
		version = 1;
	} else if (strncmp(Signature, "SPL V2.0", 8) == 0) {
		version = 20;
	} else {
		Log(LogLevel::Warning, "SPLImporter", "This file is not a valid SPL file! Actual signature: {}", Signature);
		return false;
	}

	return true;
}



std::unique_ptr<Effect> SPLImporter::GetFeature(const Spell* s)
{
	PluginHolder<EffectMgr> eM = MakePluginHolder<EffectMgr>(IE_EFF_CLASS_ID);
	eM->Open(str, false);
	auto fx = eM->GetEffect();
	fx->SourceRef = s->Name;
	fx->SourceType = 2;
	fx->PrimaryType = s->PrimaryType;
	fx->SecondaryType = s->SecondaryType;
	return fx;
}


#include "SClassID.h"

namespace ie {

// PluginMgr: the SPL class id makes an SPLImporter
template<>
PluginHolder<SpellMgr> MakePluginHolder<SpellMgr>(int classID)
{
	if (classID != IE_SPL_CLASS_ID) return nullptr;
	return std::make_shared<SPLImporter>();
}

}
