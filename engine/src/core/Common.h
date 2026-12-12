// SPDX-License-Identifier: GPL-2.0-or-later
// Small shared pieces of GemRB's includes/: globals.h number parsing, RNG.h,
// Region.h, EnumIndex.h and FixedSizeString, kept close to the originals so ported
// code reads the same.
#pragma once

#include <algorithm>
#include <array>
#include <cassert>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <format>
#include <limits>
#include <random>
#include <string>
#include <string_view>
#include <type_traits>

namespace ie {

// ---- time (GemRB globals.h) -------------------------------------------------
using tick_t = unsigned long; // milliseconds
// GemRB reads the steady clock directly; the Godot layer may install its own source
// (for deterministic tests and screenshots).
tick_t GetMilliseconds();
void SetMillisecondsSource(tick_t (*fn)());

// ---- number parsing (GemRB globals.h) ---------------------------------------
template<typename T>
T strtosigned(const char* str, char** endptr = nullptr, int base = 0)
{
	static_assert(std::is_signed<T>::value);
	long ret = strtol(str, endptr, base);
	if (ret > std::numeric_limits<T>::max()) return std::numeric_limits<T>::max();
	if (ret < std::numeric_limits<T>::min()) return std::numeric_limits<T>::min();
	return static_cast<T>(ret);
}
template<typename T>
T strtounsigned(const char* str, char** endptr = nullptr, int base = 0)
{
	static_assert(std::is_unsigned<T>::value);
	unsigned long ret = strtoul(str, endptr, base);
	if (ret > std::numeric_limits<T>::max()) return std::numeric_limits<T>::max();
	return static_cast<T>(ret);
}
template<typename T>
inline bool valid_signednumber(const char* s, T& val)
{
	char* end = nullptr;
	val = strtosigned<T>(s, &end, 0);
	return end != s;
}
template<typename T>
inline bool valid_unsignednumber(const char* s, T& val)
{
	char* end = nullptr;
	val = strtounsigned<T>(s, &end, 0);
	return end != s;
}

// ---- RNG (GemRB core/RNG.h: mt19937_64 seeded from a hash of time()) ----------
class RNG {
public:
	static RNG& getInstance();
	template<typename NUM_T = int32_t>
	NUM_T rand(NUM_T min = 0, NUM_T max = std::numeric_limits<NUM_T>::max() - 1) noexcept
	{
		NUM_T signum = 1;
		if (min == max) return max;
		if (std::is_signed<NUM_T>::value && min == 0 && max < 0) {
			signum = -1;
			max = -max;
		}
		std::uniform_int_distribution<NUM_T> d(min, max);
		return signum * d(engine);
	}
	void Seed(uint64_t s) { engine.seed(s); }

private:
	RNG();
	std::mt19937_64 engine;
};
template<typename NUM_T = int32_t>
std::enable_if_t<sizeof(NUM_T) >= sizeof(short), NUM_T> RAND(NUM_T min = 0, NUM_T max = std::numeric_limits<NUM_T>::max() - 1) noexcept
{
	return RNG::getInstance().rand(min, max);
}
template<typename NUM_T>
std::enable_if_t<sizeof(NUM_T) < sizeof(short), NUM_T> RAND(NUM_T min = 0, NUM_T max = std::numeric_limits<NUM_T>::max() - 1) noexcept
{
	return NUM_T(RNG::getInstance().rand<short>(min, max));
}
inline bool RandomFlip() noexcept { return RNG::getInstance().rand(0, 1); }

// ---- geometry (GemRB Region.h) ----------------------------------------------
struct Point {
	int x = 0, y = 0;
	Point() = default;
	Point(int x_, int y_) : x(x_), y(y_) {}
	bool operator==(const Point& o) const { return x == o.x && y == o.y; }
	bool operator!=(const Point& o) const { return !(*this == o); }
	Point operator+(const Point& o) const { return { x + o.x, y + o.y }; }
	Point operator-(const Point& o) const { return { x - o.x, y - o.y }; }
};
struct Region {
	int x = 0, y = 0, w = 0, h = 0;
	Region() = default;
	Region(int x_, int y_, int w_, int h_) : x(x_), y(y_), w(w_), h(h_) {}
	bool IsEmpty() const { return w <= 0 || h <= 0; }
	// GemRB Region::ExpandToRegion
	void ExpandToRegion(const Region& r)
	{
		if (r.IsEmpty()) return;
		if (IsEmpty()) { *this = r; return; }
		int x2 = std::max(x + w, r.x + r.w), y2 = std::max(y + h, r.y + r.h);
		x = std::min(x, r.x);
		y = std::min(y, r.y);
		w = x2 - x;
		h = y2 - y;
	}
};

template<typename T>
constexpr const T& Clamp(const T& v, const T& lo, const T& hi) { return std::max(lo, std::min(v, hi)); }

// ---- EnumArray (GemRB EnumIndex.h) ------------------------------------------
template<typename E>
constexpr auto UnderType(E e) noexcept { return static_cast<std::underlying_type_t<E>>(e); }
// for (E e : EnumIterator<E>()) visits every value below E::count.
template<typename E>
struct EnumIterator {
	struct It {
		size_t i;
		E operator*() const { return E(i); }
		It& operator++() { ++i; return *this; }
		bool operator!=(const It& o) const { return i != o.i; }
	};
	It begin() const { return { 0 }; }
	It end() const { return { size_t(E::count) }; }
};
template<typename E, typename T>
struct EnumArray : std::array<T, size_t(E::count)> {
	using base = std::array<T, size_t(E::count)>;
	using base::operator[];
	T& operator[](E e) { return base::operator[](size_t(e)); }
	const T& operator[](E e) const { return base::operator[](size_t(e)); }
};

// ---- FixedSizeString (GemRB Strings/StringView + FixedSizeString) -------------
// Case-preserving, compares case-insensitively, silently truncates to N chars.
template<size_t N>
class FixedString {
public:
	FixedString() = default;
	FixedString(std::string_view s) { Assign(s); } // NOLINT
	FixedString(const std::string& s) { Assign(std::string_view(s)); } // NOLINT
	FixedString(const char* s) { Assign(s ? std::string_view(s) : std::string_view()); } // NOLINT
	template<size_t M>
	FixedString(const FixedString<M>& o) { Assign(o.view()); } // NOLINT

	void Assign(std::string_view s)
	{
		std::memset(buf, 0, sizeof(buf));
		size_t n = std::min(s.size(), N);
		for (size_t i = 0; i < n && s[i]; ++i) buf[i] = s[i];
	}
	template<typename... Args>
	void Format(std::format_string<Args...> fmt, Args&&... args)
	{
		Assign(std::format(fmt, std::forward<Args>(args)...));
	}
	template<size_t M>
	void Append(const FixedString<M>& s) { Append(s.view()); }
	void Append(std::string_view s) { Assign(std::string(view()) + std::string(s)); }
	void Reset() { std::memset(buf, 0, sizeof(buf)); }
	size_t length() const { return strnlen(buf, N); }
	bool IsEmpty() const { return buf[0] == 0; }
	std::string_view view() const { return { buf, length() }; }
	std::string str() const { return std::string(view()); }
	const char* c_str() const { return buf; }
	char* begin() { return buf; }
	const char* begin() const { return buf; }
	char& operator[](size_t i) { return buf[i]; }
	char operator[](size_t i) const { return buf[i]; }
	bool operator==(std::string_view o) const
	{
		auto v = view();
		if (v.size() != o.size()) return false;
		for (size_t i = 0; i < v.size(); ++i)
			if (std::tolower((unsigned char) v[i]) != std::tolower((unsigned char) o[i])) return false;
		return true;
	}
	bool operator!=(std::string_view o) const { return !(*this == o); }
	template<size_t M>
	bool operator==(const FixedString<M>& o) const { return *this == o.view(); }
	template<size_t M>
	bool operator!=(const FixedString<M>& o) const { return !(*this == o.view()); }
	bool operator==(const char* o) const { return *this == std::string_view(o); }
	bool operator!=(const char* o) const { return !(*this == std::string_view(o)); }

private:
	char buf[N + 1] = {}; // +1 keeps it NUL terminated, like GemRB
};
inline bool IsStar(std::string_view s) { return !s.empty() && s[0] == '*'; }
template<size_t N>
inline bool IsStar(const FixedString<N>& s) { return s[0] == '*'; }

} // namespace ie

template<size_t N>
struct std::formatter<ie::FixedString<N>> : std::formatter<std::string_view> {
	auto format(const ie::FixedString<N>& s, std::format_context& ctx) const
	{
		return std::formatter<std::string_view>::format(s.view(), ctx);
	}
};
