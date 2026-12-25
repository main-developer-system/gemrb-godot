// SPDX-License-Identifier: GPL-2.0-or-later
// A BIK movie's picture as RGBA. GemRB leaves this to SDL (SDL_UpdateYUVTexture), whose automatic
// mode takes BT.601 colors up to a height of 576 and BT.709 above, both with the video range.
#ifndef IE_BIK_YUV_H
#define IE_BIK_YUV_H

#include "../Region.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ie {

inline void CopyYUV(uint8_t* rgba, const Size& size, const Region& dest, const uint8_t* y, int yPitch, const uint8_t* u, int uPitch, const uint8_t* v, int vPitch)
{
	const bool hd = size.h > 576;
	const float rv = hd ? 1.7927f : 1.5960f, gu = hd ? 0.2132f : 0.3918f, gv = hd ? 0.5329f : 0.8130f, bu = hd ? 2.1124f : 2.0172f;
	const auto byte = [](float c) { return uint8_t(std::clamp(int(std::lround(c)), 0, 255)); };
	for (int py = 0; py < dest.h; ++py) {
		if (dest.y + py < 0 || dest.y + py >= size.h) continue;
		for (int px = 0; px < dest.w; ++px) {
			if (dest.x + px < 0 || dest.x + px >= size.w) continue;
			const float l = 1.1644f * float(y[py * yPitch + px] - 16);
			const float cu = float(u[py / 2 * uPitch + px / 2] - 128);
			const float cv = float(v[py / 2 * vPitch + px / 2] - 128);
			uint8_t* o = rgba + (size_t(dest.y + py) * size_t(size.w) + size_t(dest.x + px)) * 4;
			o[0] = byte(l + rv * cv);
			o[1] = byte(l - gu * cu - gv * cv);
			o[2] = byte(l + bu * cu);
			o[3] = 255;
		}
	}
}

}

#endif
