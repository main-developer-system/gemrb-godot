// SPDX-FileCopyrightText: 2017 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "MapReverb.h"

#include "GameData.h"
#include "Map.h"

namespace ie {


Map::MapReverb::MapReverb(MapEnv env, const ResRef& mapref)
	: MapReverb(env, obtainProfile(mapref))
{}

Map::MapReverb::profile_t Map::MapReverb::loadProperties(const AutoTable& reverbs, id_t reverbIdx)
{
	if (reverbIdx > reverbs->GetRowCount()) {
		return EFX_PROFILE_REVERB_INVALID;
	}

	const ieVariable efxProfileName = reverbs->QueryField(reverbIdx, 0);

	/* Limited to values seemingly used. */
	if (efxProfileName == "ARENA") {
		MapReverbProperties _properties = { EFX_REVERB_ARENA, false };
		properties = _properties;
	} else if (efxProfileName == "AUDITORIUM") {
		MapReverbProperties _properties = { EFX_REVERB_AUDITORIUM, false };
		properties = _properties;
	} else if (efxProfileName == "CITY") {
		MapReverbProperties _properties = { EFX_REVERB_CITY, false };
		properties = _properties;
	} else if (efxProfileName == "FOREST") {
		MapReverbProperties _properties = { EFX_REVERB_FOREST, false };
		properties = _properties;
	} else if (efxProfileName == "ROOM") {
		MapReverbProperties _properties = { EFX_REVERB_ROOM, false };
		properties = _properties;
	}

	float decay = strtof(reverbs->QueryField(reverbIdx, 2).c_str(), nullptr);
	// EFX accepts 0.1 to 20 seconds; anything else (like the 0.0 of outdoor rows) keeps the profile's decay
	if (decay >= 0.1f && decay <= 20.0f) {
		properties.reverbData.flDecayTime = decay;
	}

	/* TODO: deal with DAMPING, REVERB_LEVEL, VOLUME */

	return reverbIdx;
}


}
