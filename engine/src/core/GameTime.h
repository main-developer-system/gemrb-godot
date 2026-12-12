// SPDX-License-Identifier: GPL-2.0-or-later
// Game time and what depends on it: GemRB TimeStruct (Interface.h), Schedule
// (Core.cpp + SCHEDULE_MASK) and Game::GetGlobalTint / ApplyGlobalTint.
#pragma once

#include "Images.h"

#include <cstdint>

namespace ie {

namespace GameTime {
// GemRB Interface::ReadGameTimeTable: 15 ticks a second, 300-second hours
constexpr unsigned defaultTicksPerSec = 15;
constexpr unsigned hour_sec = 300;
constexpr unsigned hour_size = hour_sec * defaultTicksPerSec;
constexpr unsigned day_sec = hour_sec * 24;
constexpr unsigned day_size = day_sec * defaultTicksPerSec;

inline int GetHour(unsigned time) { return int((time / defaultTicksPerSec) % day_sec / hour_sec); }
// one bit per hour, centred: bit h covers h:30 before to h:30 after (time is unsigned and
// wraps for the first half hour, as in GemRB)
inline uint32_t ScheduleMask(unsigned time) { return 1u << GetHour(time - hour_size / 2); }
inline bool Schedule(uint32_t schedule, unsigned time) { return (schedule & ScheduleMask(time)) != 0; }
inline bool IsDay(unsigned time)
{
	int h = GetHour(time);
	return !(h < 6 || h > 20);
}
} // namespace GameTime

// Map.h area type and flag bits the tint reads
constexpr uint16_t AREA_OUTDOOR = 1, AREA_DAYNIGHT = 2, AREA_WEATHER = 4, AREA_EXTENDED_NIGHT = 0x40;
constexpr uint32_t AREA_FLAG_DREAM = 8;

// Game::GetGlobalTint: nullptr when the area has no tint now
inline const Color* GlobalTint(uint16_t areaType, uint32_t areaFlags, unsigned gameTime)
{
	static const Color DreamTint(0xf0, 0xe0, 0xd0, 0x10); // light brown scale
	static const Color NightTint(0x80, 0x80, 0xe0, 0x40); // dark, bluish
	static const Color DuskTint(0xe0, 0x80, 0x80, 0x40);  // dark, reddish
	if (areaFlags & AREA_FLAG_DREAM) return &DreamTint;
	if ((areaType & (AREA_OUTDOOR | AREA_DAYNIGHT | AREA_EXTENDED_NIGHT)) == (AREA_OUTDOOR | AREA_DAYNIGHT)) {
		int daynight = GameTime::GetHour(gameTime);
		if (daynight < 2 || daynight > 22) return &NightTint;
		if (daynight > 20 || daynight < 4) return &DuskTint;
	}
	return nullptr; // rain has no tint in bg1 or bg2
}

// Pixels.h ShaderTint
inline void ShaderTint(const Color& tint, Color& c)
{
	c.r = uint8_t((tint.r * c.r) >> 8);
	c.g = uint8_t((tint.g * c.g) >> 8);
	c.b = uint8_t((tint.b * c.b) >> 8);
}

// Game::ApplyGlobalTint. colorMod: whether the blit already had BlitFlags::COLOR_MOD
// (if not, the global tint replaces the tint instead of multiplying it).
inline void ApplyGlobalTint(const Color* globalTint, Color& tint, bool& colorMod)
{
	if (!globalTint) return;
	if (colorMod) {
		ShaderTint(*globalTint, tint);
	} else {
		colorMod = true;
		tint = *globalTint;
		tint.a = 255;
	}
}

} // namespace ie
