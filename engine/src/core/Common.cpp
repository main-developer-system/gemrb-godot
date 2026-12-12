// SPDX-License-Identifier: GPL-2.0-or-later
#include "Common.h"

#include <chrono>
#include <ctime>

namespace ie {

static tick_t SteadyMs()
{
	using namespace std::chrono;
	return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}
static tick_t (*msSource)() = &SteadyMs;
tick_t GetMilliseconds() { return msSource(); }
void SetMillisecondsSource(tick_t (*fn)()) { msSource = fn ? fn : &SteadyMs; }

// GemRB RNG::RNG: seed is a multiply-and-add hash of the bytes of time(NULL).
RNG::RNG()
{
	time_t now = time(nullptr);
	const unsigned char* ptr = (const unsigned char*) &now;
	uint32_t seed = 0;
	for (size_t i = 0; i < sizeof(now); ++i) {
		seed = seed * (std::numeric_limits<unsigned char>::max() + 2u) + ptr[i];
	}
	engine.seed(seed);
}
RNG& RNG::getInstance()
{
	static thread_local RNG instance;
	return instance;
}

} // namespace ie
