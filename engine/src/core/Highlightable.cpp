// SPDX-FileCopyrightText: 2024 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Highlightable.h"

#include "defsounds.h"
#include "ie_stats.h"

#include "Interface.h"
#include "Map.h"

#include "GameControl.h"
#include "script/GSUtils.h"

namespace ie {

bool Highlightable::IsOver(const Point& place) const
{
	if (!outline) {
		return false;
	}
	return outline->PointIn(place);
}

void Highlightable::DrawOutline(Point origin) const
{
	if (!outline) {
		return;
	}
	origin = outline->BBox.origin - origin;

	bool highlightOutlineOnly = core->HasFeature(GFFlags::HIGHLIGHT_OUTLINE_ONLY);
	bool pstStateFlags = core->HasFeature(GFFlags::PST_STATE_FLAGS);

	if (!highlightOutlineOnly) {
		BlitFlags flag = BlitFlags::HALFTRANS | (pstStateFlags ? BlitFlags::MOD : BlitFlags::BLENDED);

		VideoDriver->DrawPolygon(outline.get(), origin, outlineColor, true, flag);
	}

	if (highlightOutlineOnly || !pstStateFlags) {
		VideoDriver->DrawPolygon(outline.get(), origin, outlineColor, false);
	}
}

void Highlightable::SetCursor(unsigned char cursorIndex)
{
	Cursor = cursorIndex;
}

// set some triggers so trap scripts can deliver their payload
bool Highlightable::TriggerTrap(int /*skill*/, ieDword ID)
{
	if (!Trapped) {
		return false;
	}
	// actually this could be script name[0]
	if (!Scripts[0] && EnterWav.IsEmpty()) {
		return false;
	}

	// the second part is a hack to deal with bg2's ar1401 lava floor trap ("muck"), which doesn't have the repeating bit set
	// just testing TrapDetectionDiff/TrapRemovalDiff is not good enough as DeadThiefProx in the initial bg2 chamber exit is
	// almost identical and would retrigger instead of being a one-off
	// at the same time iwd2 Saablic_Greeting in ar6200 shouldn't repeat, while being practically identical
	// should we always send Entered instead, also when !Trapped? Does not appear so, see history of InfoPoint::TriggerTrap
	if (TrapResets()) {
		AddTrigger(TriggerEntry(trigger_reset, GetGlobalID()));
	} else if (core->HasFeature(GFFlags::RULES_3ED) || scriptName != "muck") {
		Trapped = false;
	}

	// add these two last, so LastTrigger points to the trap triggerer (test case: iwd2 ar6100 walkway traps)
	AddTrigger(TriggerEntry(trigger_entered, ID));
	AddTrigger(TriggerEntry(trigger_traptriggered, ID)); // for that one user in bg2

	return true;
}





bool Highlightable::PossibleToSeeTrap() const
{
	return CanDetectTrap();
}

// trap that is visible on screen (marked by red)
// if TrapDetected is a bitflag, we could show traps selectively for
// players, really nice for multiplayer
bool Highlightable::VisibleTrap(int seeAll) const
{
	if (!Trapped) return false;
	if (!PossibleToSeeTrap()) return false;
	if (!Scripts[0]) return false;
	if (seeAll) return true;
	if (TrapDetected) return true;
	return false;
}


void Highlightable::SetTrapDetected(int detected)
{
	if (detected == TrapDetected)
		return;
	TrapDetected = detected;
	if (TrapDetected) {
		core->GetAudioPlayback().PlayDefaultSound(DS_FOUNDSECRET, SFXChannel::Hits);
		core->Autopause(AUTOPAUSE::TRAP, this);
	}
}


}
