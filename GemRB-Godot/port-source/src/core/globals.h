// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

/**
 * @file globals.h
 * Some global definitions and includes
 * @author The GemRB Project
 */


#ifndef GLOBALS_H
#define GLOBALS_H

#include "Common.h"
#include "RGBAColor.h"
#include "ie_types.h"

#include "EnumFlags.h"
#include "Region.h"

#include "DataStream.h"
#include "GFFlags.h"
#include "ResRef.h"
#include "Variables.h"

#include <algorithm>
#include <bitset>
#include <chrono>
#include <climits>
#include <cmath>
#include <memory>
#include <type_traits>

namespace ie {

//Global Variables

/////feature flags
// GFFlags: GFFlags.h

//the number of item usage fields (used in CREItem and STOItem)

/////globally used functions

class Scriptable;
class Actor;

unsigned int Distance(const Point& pos, const Scriptable* b);
unsigned int PersonalDistance(const Point& p, const Scriptable* b);
unsigned int SquaredPersonalDistance(const Point& pos, const Scriptable* b);
unsigned int Distance(const Scriptable* a, const Scriptable* b);
unsigned int SquaredDistance(const Scriptable* a, const Scriptable* b);
unsigned int PersonalDistance(const Scriptable* a, const Scriptable* b);
unsigned int SquaredPersonalDistance(const Scriptable* a, const Scriptable* b);
unsigned int PersonalLineDistance(const Point& v, const Point& w, const Scriptable* s, float_t* proj);
float_t Feet2Pixels(int feet, float_t angle);
bool WithinAudibleRange(const Actor* actor, const Point& dest);
bool WithinRange(const Scriptable* actor, const Point& dest, int distance);
bool WithinPersonalRange(const Scriptable* actor, const Point& dest, int distance);
bool WithinPersonalRange(const Scriptable* scr1, const Scriptable* scr2, int distance);
int EARelation(const Scriptable* a, const Actor* b);
bool Schedule(ieDword schedule, ieDword time);

#define SCHEDULE_MASK(time) (1 << core->Time.GetHour(time - core->Time.hour_size / 2))

// tick_t, GetMilliseconds, strtosigned/strtounsigned, Clamp, CeilDiv, YesNo and the
// rest of GemRB globals.h: Common.h, which has carried them since stage 2

// GemRB includes/globals.h
template<typename T>
inline size_t CountBits(const T& i)
{
	// using a bitset is guaranteed to be portable
	// it is also usually much faster than a loop over the bits since it is often implemented with a CPU popcount instruction
	static std::bitset<sizeof(T) * CHAR_BIT> bits;
	bits = i;
	return bits.count();
}

}

#endif //! GLOBALS_H
