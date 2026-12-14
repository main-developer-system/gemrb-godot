// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlobalTimer.h"

#include "Game.h"
#include "Interface.h"
#include "Map.h"

#include "GameControl.h"

namespace ie {


bool GlobalTimer::IsFading() const
{
	return fadeToCounter || fadeFromCounter != fadeFromMax; // add fadeOutFallback if needed, doesn't seem outright right
}

bool GlobalTimer::ViewportIsMoving() const
{
	return shakeCounter || (!goal.IsInvalid() && goal != currentVP.origin);
}








void GlobalTimer::SetFadeFromColor(tick_t Count, unsigned short factor)
{
	if (Count) {
		lastFadeDuration = Count;
	} else {
		Count = lastFadeDuration;
	}
	fadeOutFallback = 0;
	fadeFromCounter = 0;
	fadeFromMax = Count;
	fadeFromFactor = factor;
}


}
