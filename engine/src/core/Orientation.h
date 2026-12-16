// SPDX-License-Identifier: GPL-2.0-or-later
// Port of GemRB core/Orientation.h (+ pseudoAtan2 from core/Geometry.cpp).
#pragma once

#include "Common.h"
#include "Geometry.h"

#include <cmath>
#include <cstring>

namespace ie {

/*
	  NW  NNW  N  NNE  NE
	NW 006 007 008 009 010 NE
	WNW 005    |      011 ENE
	W 004     xxx     012 E
	WSW 003    |      013 ESE
	SW 002 001 000 015 014 SE
	  SW  SSW  S  SSE  SE
*/
enum orient_t : uint8_t {
	S = 0, SSW, SW, WSW, W, WNW, NW, NNW, N, NNE, NE, ENE, E, ESE, SE, SSE,
	INVALID = 16, MAX = 16
};
#define MAX_ORIENT 0x10

static const unsigned char SixteenToNine[MAX_ORIENT] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 7, 6, 5, 4, 3, 2, 1 };
static const unsigned char SixteenToFive[MAX_ORIENT] = { 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 3, 3, 2, 2, 1, 1 };

inline orient_t RandomOrientation() { return orient_t(RAND(0, MAX_ORIENT - 1)); }
inline orient_t ClampToOrientation(int i) { return orient_t(i & (MAX_ORIENT - 1)); }
inline orient_t ReduceToHalf(orient_t o) { return ClampToOrientation(o & ~1); }
inline orient_t ReflectOrientation(orient_t o) { return orient_t(o ^ 8); }
inline orient_t FlipOrientation(orient_t o) { return orient_t(16 - o); }
inline orient_t NextOrientation(orient_t o, int step = 1) { return ClampToOrientation(o + step); }
inline orient_t PrevOrientation(orient_t o, int step = 1) { return ClampToOrientation(o - step); }

// GemRB Geometry.cpp pseudoAtan2: rcor's rational approximation (kept for parity).
inline float pseudoAtan2(float y, float x)
{
	const uint32_t signMask = 0x80000000;
	const float b = 0.596227F;
	if (x == 0 && y == 0) return float(-M_PI_2);
	uint32_t xb, yb;
	std::memcpy(&xb, &x, 4);
	std::memcpy(&yb, &y, 4);
	uint32_t xS = signMask & xb, yS = signMask & yb;
	float q = float((~xS & yS) >> 29 | xS >> 30);
	float bxy = std::fabs(b * x * y);
	float num = bxy + y * y;
	float atan1q = num / (x * x + bxy + num);
	uint32_t ab;
	std::memcpy(&ab, &atan1q, 4);
	uint32_t uatan2q = (xS ^ yS) | ab;
	float r;
	std::memcpy(&r, &uatan2q, 4);
	return float((q + r) * M_PI_2);
}
inline float AngleFromPoints(float y, float x) { return pseudoAtan2(y, x); }

inline orient_t GetOrient(const Point& from, const Point& to)
{
	int deltaX = to.x - from.x;
	int deltaY = to.y - from.y;
	if (!deltaX) return deltaY >= 0 ? S : N;
	float angle = AngleFromPoints(float(-deltaY), float(deltaX));
	constexpr float M_PI_8 = float(M_PI / 8);
	float segment = std::fmod(angle + M_PI_8 / 2 + 2 * float(M_PI), 2.0F * float(M_PI));
	return PrevOrientation(E, int(segment / M_PI_8));
}

inline Point OrientedOffset(orient_t face, int offset)
{
	int x, y;
	if (face >= WNW && face <= ENE) y = -1;
	else if (face == W || face == E) y = 0;
	else y = 1;
	if (face >= SSW && face <= NNW) x = -1;
	else if (face == S || face == N) x = 0;
	else x = 1;
	return Point(x * offset, y * offset);
}

inline orient_t GetNextFace(orient_t old, orient_t next)
{
	if (old != next) {
		if (ClampToOrientation(next - old) <= MAX_ORIENT / 2) old = NextOrientation(old);
		else old = PrevOrientation(old);
	}
	return old;
}

inline orient_t GetMathyOrientation(orient_t face) { return PrevOrientation(E, face); }

} // namespace ie
