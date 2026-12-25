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

namespace ie {

// GemRB StringConversion.cpp converts with iconv; UTF-8 and UTF-16 need no tables
String StringFromUtf8(std::string_view s)
{
	String out;
	out.reserve(s.size());
	for (size_t i = 0; i < s.size();) {
		uint32_t cp;
		unsigned char c = (unsigned char) s[i];
		int len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
		if (len == 0 || i + len > s.size()) { // invalid: take the byte as Latin-1
			cp = c;
			len = 1;
		} else if (len == 1) {
			cp = c;
		} else {
			cp = c & (0x7f >> len);
			for (int k = 1; k < len; ++k) cp = (cp << 6) | ((unsigned char) s[i + k] & 0x3f);
		}
		i += size_t(len);
		if (cp >= 0x10000) {
			cp -= 0x10000;
			out.push_back(char16_t(0xd800 + (cp >> 10)));
			out.push_back(char16_t(0xdc00 + (cp & 0x3ff)));
		} else {
			out.push_back(char16_t(cp));
		}
	}
	return out;
}

std::string MBStringFromString(const String& s)
{
	std::string out;
	out.reserve(s.size());
	for (size_t i = 0; i < s.size(); ++i) {
		uint32_t cp = s[i];
		if (cp >= 0xd800 && cp < 0xdc00 && i + 1 < s.size()) {
			cp = 0x10000 + ((cp - 0xd800) << 10) + (uint32_t(s[++i]) - 0xdc00);
		}
		if (cp < 0x80) {
			out.push_back(char(cp));
		} else if (cp < 0x800) {
			out.push_back(char(0xc0 | (cp >> 6)));
			out.push_back(char(0x80 | (cp & 0x3f)));
		} else if (cp < 0x10000) {
			out.push_back(char(0xe0 | (cp >> 12)));
			out.push_back(char(0x80 | ((cp >> 6) & 0x3f)));
			out.push_back(char(0x80 | (cp & 0x3f)));
		} else {
			out.push_back(char(0xf0 | (cp >> 18)));
			out.push_back(char(0x80 | ((cp >> 12) & 0x3f)));
			out.push_back(char(0x80 | ((cp >> 6) & 0x3f)));
			out.push_back(char(0x80 | (cp & 0x3f)));
		}
	}
	return out;
}

} // namespace ie
