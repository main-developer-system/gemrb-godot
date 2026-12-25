// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB RNG.h: RNG and RAND live in Common.h
#pragma once
#include "Common.h"
#include "Region.h"

namespace ie {

inline Point RandomPoint(int xmin = 0, int xmax = std::numeric_limits<int>::max() - 1,
			 int ymin = 0, int ymax = std::numeric_limits<int>::max() - 1)
{
	auto x = RAND(xmin, xmax);
	auto y = RAND(ymin, ymax);
	return Point(x, y);
}

}
