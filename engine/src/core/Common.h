// SPDX-License-Identifier: GPL-2.0-or-later
// Small shared pieces of GemRB's includes/: globals.h number parsing, RNG.h,
// Region.h, EnumIndex.h and FixedSizeString, kept close to the originals so ported
// code reads the same.
#pragma once

#include "errors.h"

#include <strings.h>
// GemRB Strings/CString.h (non-Windows)
#ifndef strnicmp
#define strnicmp strncasecmp
#define stricmp  strcasecmp
#endif

#include <algorithm>
#include <array>
#include <cassert>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <format>
#include <stdexcept>
#include <limits>
#include <random>
#include <string>
#include <cwctype>
#include <type_traits>
#include <tuple>
#include <string_view>
#include <type_traits>

#include "EnumFlags.h"
#include "Platform.h"
#include "Region.h"

// includes/Platform.h: the Tracy profiler hooks; profiling is off in the port
#define TRACY(x)

namespace ie {

// Interface.cpp's fatal core exception (GemRB CIE: "core initialisation error")
struct CIE : std::runtime_error {
	using std::runtime_error::runtime_error;
};

// ---- time (GemRB globals.h) -------------------------------------------------
using tick_t = unsigned long; // milliseconds

#define CHARGE_COUNTERS 3 // globals.h

// Strings/String.h
using String = std::u16string;

// GemRB Strings/StringConversion.h: UTF-8 to and from the engine's UTF-16 String
String StringFromUtf8(std::string_view s);
// GemRB StringFromASCII: ASCII is a subset of UTF-8
inline String StringFromASCII(std::string_view s) { return StringFromUtf8(s); }
template<typename T, typename = decltype(std::declval<const T&>().c_str())>
inline String StringFromASCII(const T& s) { return StringFromUtf8(s.c_str()); }
std::string MBStringFromString(const String& s);
// fmt::format with a String format chosen at run time (std::format has no char16_t):
// formats in UTF-8 and converts back
template<typename... ARGS>
String FormatString(const String& fmt, ARGS&&... args)
{
	return StringFromUtf8(std::vformat(MBStringFromString(fmt), std::make_format_args(args...)));
}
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

template<typename T, std::enable_if_t<std::is_scalar<T>::value, bool> = true>
inline T Clamp(const T& n, const T& lower, const T& upper)
{
	return std::max(lower, std::min(n, upper));
}

// like static_cast, but clamps to the range DST supports
template<typename DST, typename SRC>
inline DST Clamp(const SRC& n)
{
	static_assert(sizeof(DST) <= sizeof(SRC), "Clamping a SRC smaller than DST has no effect.");
	return static_cast<DST>(Clamp<SRC>(n, std::numeric_limits<DST>::min(), std::numeric_limits<DST>::max()));
}

template<typename T, std::enable_if_t<std::is_base_of<BasePoint, T>::value, bool> = true>
inline T Clamp(const T& p, const T& lower, const T& upper)
{
	T ret;
	ret.x = std::max(lower.x, std::min(p.x, upper.x));
	ret.y = std::max(lower.y, std::min(p.y, upper.y));
	return ret;
}

// WARNING: fast, not overflow safe (GemRB globals.h)
template<typename T>
inline T CeilDiv(T dividend, T divisor)
{
	static_assert(std::is_integral<T>::value, "Only integral types allowed");
	if (std::is_unsigned<T>::value || divisor >= 0) {
		return (dividend + divisor - 1) / divisor;
	}
	return (dividend - divisor - 1) / divisor;
}

} // namespace ie
// EnumArray, EnumIterator, EnumBitset, EnumIndex: GemRB EnumIndex.h, copied whole
#include "EnumIndex.h"
namespace ie {

// ---- FixedSizeString (GemRB Strings/StringView + FixedSizeString) -------------
// Case-preserving, compares case-insensitively, silently truncates to N chars.
// GemRB StringView and DataStream strpos_t
using StringView = std::string_view;
using strpos_t = size_t;
// GemRB System/VFS.h path_t
using path_t = std::string;

// GemRB YesNo
inline std::string YesNo(bool test)
{
	return test ? "Yes" : "No";
}

// GemRB AppendFormat
template<typename... Args>
std::string& AppendFormat(std::string& str, std::format_string<Args...> fmt, Args&&... args)
{
	return str += std::format(fmt, std::forward<Args>(args)...);
}

// GemRB Strings/String.h StringToLower / StringToUpper (any string type: std::string,
// String, FixedString)
template<typename CIT, typename IT>
IT StringToLower(CIT it, CIT end, IT dest)
{
	for (; it != end; ++it, ++dest) {
		*dest = static_cast<std::remove_reference_t<decltype(*dest)>>(std::towlower(*it));
	}
	return dest;
}

template<typename T>
void StringToLower(T& str)
{
	StringToLower(std::begin(str), std::end(str), std::begin(str));
}

template<typename CIT, typename IT>
IT StringToUpper(CIT it, CIT end, IT dest)
{
	for (; it != end; ++it, ++dest) {
		*dest = static_cast<std::remove_reference_t<decltype(*dest)>>(std::towupper(*it));
	}
	return dest;
}

template<typename T>
void StringToUpper(T& str)
{
	StringToUpper(std::begin(str), std::end(str), std::begin(str));
}

// fmt::format(u"...") in GemRB: std::format has no char16_t, so the format is formatted
// as UTF-8 (String arguments too, through the formatter below) and turned back to UTF-16
// UTF-16 arguments (u"..." literals, char16_t) become Strings, which the formatter below writes
template<typename T>
auto FormatU16Arg(const T& a)
{
	if constexpr (std::is_same_v<T, char16_t>) {
		return std::u16string(1, a);
	} else if constexpr (std::is_convertible_v<const T&, std::u16string_view> && !std::is_same_v<T, std::u16string>) {
		return std::u16string(std::u16string_view(a));
	} else {
		return a;
	}
}

template<typename... Args>
std::u16string FormatU16(std::u16string_view fmt, const Args&... args)
{
	auto conv = std::make_tuple(FormatU16Arg(args)...);
	return std::apply([&](auto&... a) {
		return StringFromUtf8(std::vformat(MBStringFromString(String(fmt)), std::make_format_args(a...)));
	}, conv);
}

// a format string known only at run time; see FixedString::Format
struct RuntimeFormat {
	const char* f;
};

// GemRB Strings/String.h SubStr: a view into part of a string (or a fixed string)
template<typename STR>
std::string_view SubStr(const STR& str, size_t pos, size_t len = std::string_view::npos)
{
	std::string_view v(str.c_str());
	if (len == std::string_view::npos) len = v.length() - pos;
	assert(pos + len <= v.length());
	return v.substr(pos, len);
}

// GemRB Strings/String.h
#define WHITESPACE_STRING_W u"\n\t\r "
#define WHITESPACE_STRING "\n\t\r "

// GemRB Strings/String.h TrimString (LTrim + RTrim) over WHITESPACE_STRING "\n\t\r ";
// a string of whitespace only becomes empty
template<typename STR>
void TrimString(STR& string)
{
	using C = typename STR::value_type;
	static constexpr C ws[] = { C('\n'), C('\t'), C('\r'), C(' '), C(0) };
	const auto first = string.find_first_not_of(ws);
	if (first == STR::npos) {
		string.clear();
		return;
	}
	string.erase(string.find_last_not_of(ws) + 1);
	string.erase(0, first);
}

// GemRB Strings/String.h Count: how often delim occurs in str
template<typename STR>
size_t Count(const STR& str, typename STR::value_type delim = ',')
{
	size_t count = 0;
	for (auto cur = str.begin(); cur != str.end(); ++cur) {
		if (*cur == delim) {
			count++;
		}
	}
	return count;
}

template<size_t N>
class FixedString {
public:
	static constexpr size_t Size = N; // CString.h FixedSizeString::Size
	FixedString() = default;
	FixedString(std::string_view s) { Assign(s); } // NOLINT
	FixedString(const std::string& s) { Assign(std::string_view(s)); } // NOLINT
	FixedString(const char* s) { Assign(s ? std::string_view(s) : std::string_view()); } // NOLINT
	template<size_t M>
	FixedString(const FixedString<M>& o) { Assign(o.view()); } // NOLINT
	// CString.h FixedSizeString: true when not empty
	explicit operator bool() const noexcept { return buf[0] != 0; }
	// GemRB's FixedSizeString takes any of its string types; ResRef is one of them there
	template<typename S>
		requires requires(const S& s) { { s.c_str() } -> std::convertible_to<const char*>; } && (!std::is_convertible_v<const S&, std::string_view>)
	FixedString(const S& s) { Assign(std::string_view(s.c_str())); } // NOLINT

	void Assign(std::string_view s)
	{
		std::memset(buf, 0, sizeof(buf));
		size_t n = std::min(s.size(), N);
		for (size_t i = 0; i < n && s[i]; ++i) buf[i] = s[i];
	}
	template<typename... Args>
	bool Format(std::format_string<Args...> fmt, Args&&... args) // false if it was cut, as GemRB's
	{
		std::string s = std::format(fmt, std::forward<Args>(args)...);
		Assign(s);
		return s.size() <= N;
	}
	// a format chosen at run time (GemRB's fmt takes those too), e.g. the death variable
	template<typename... Args>
	bool Format(RuntimeFormat fmt, Args&&... args)
	{
		std::string s = std::vformat(fmt.f, std::make_format_args(args...));
		Assign(s);
		return s.size() <= N;
	}
	template<size_t M>
	void Append(const FixedString<M>& s) { Append(s.view()); }
	void Append(std::string_view s) { Assign(std::string(view()) + std::string(s)); }
	void Reset() { std::memset(buf, 0, sizeof(buf)); }
	size_t length() const { return strnlen(buf, N); }
	bool IsEmpty() const { return buf[0] == 0; }
	// GemRB FixedSizeString::BeginsWith (case-insensitive: ieVariable's strnicmp)
	bool BeginsWith(std::string_view sv) const noexcept
	{
		if (sv.length() > N) return false;
		return strncasecmp(buf, sv.data(), sv.length()) == 0;
	}
	// GemRB's ResRef is one of its string types: BeginsWith takes it too
	template<typename S>
		requires requires(const S& s) { s.c_str(); }
	bool BeginsWith(const S& s) const noexcept
	{
		return BeginsWith(std::string_view(s.c_str()));
	}
	std::string_view view() const { return { buf, length() }; }
	std::string str() const { return std::string(view()); }
	const char* c_str() const { return buf; }
	char* begin() { return buf; }
	const char* begin() const { return buf; }
	char* end() { return buf + length(); }
	const char* end() const { return buf + length(); }
	// CString.h FixedSizeString: operator StringView
	operator std::string_view() const { return view(); } // NOLINT
	char& operator[](size_t i) { return buf[i]; }
	const char& operator[](size_t i) const { return buf[i]; }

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
	// GemRB compares its string types with each other (a window pack with a ResRef)
	template<typename S>
		requires requires(const S& s) { { s.c_str() } -> std::convertible_to<const char*>; } && (!std::is_convertible_v<const S&, std::string_view>)
	bool operator==(const S& o) const { return *this == std::string_view(o.c_str()); }
	bool operator!=(const char* o) const { return !(*this == std::string_view(o)); }
	// GemRB FixedSizeString::operator<, with its strnicmp: case-insensitive order (std::map keys)
	template<size_t M>
	bool operator<(const FixedString<M>& o) const
	{
		std::string_view a = view(), b = o.view();
		size_t n = std::min(a.size(), b.size());
		for (size_t i = 0; i < n; ++i) {
			int ca = std::tolower((unsigned char) a[i]), cb = std::tolower((unsigned char) b[i]);
			if (ca != cb) return ca < cb;
		}
		return a.size() < b.size();
	}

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

// fmt/ranges.h: GemRB logs std::arrays as "[a, b, c]"
template<typename T, size_t N>
struct std::formatter<std::array<T, N>> : std::formatter<std::string_view> {
	auto format(const std::array<T, N>& a, std::format_context& ctx) const
	{
		std::string s = "[";
		for (size_t i = 0; i < N; ++i) {
			if (i) s += ", ";
			s += std::format("{}", a[i]);
		}
		s += "]";
		return std::formatter<std::string_view>::format(s, ctx);
	}
};

// fmt formats a scoped enum as its underlying number (GemRB relies on that, e.g. Verbal
// in Actor's logs); std::format needs to be told
template<typename E>
	requires std::is_enum_v<E>
struct std::formatter<E> : std::formatter<std::underlying_type_t<E>> {
	auto format(E e, std::format_context& ctx) const
	{
		return std::formatter<std::underlying_type_t<E>>::format(std::underlying_type_t<E>(e), ctx);
	}
};

// fmt formats GemRB's UTF-16 String; std::format writes it as UTF-8
template<>
struct std::formatter<std::u16string> : std::formatter<std::string_view> {
	auto format(const std::u16string& s, std::format_context& ctx) const
	{
		return std::formatter<std::string_view>::format(ie::MBStringFromString(s), ctx);
	}
};

// fmt prints an exception as its what() (GemRB logs caught exceptions that way)
template<typename E>
	requires std::is_base_of_v<std::exception, E>
struct std::formatter<E> : std::formatter<std::string_view> {
	auto format(const E& e, std::format_context& ctx) const
	{
		return std::formatter<std::string_view>::format(e.what(), ctx);
	}
};

// GemRB Strings/StringConversion.h: fmt::WideToChar logs a String as multibyte text
namespace fmt {

struct WideToChar {
	const ie::String& string;
};

// fmt::println, as GemRB's dumps print (std::println arrives with C++23)
template<typename... ARGS>
void println(std::format_string<ARGS...> f, ARGS&&... args)
{
	std::string s = std::format(f, std::forward<ARGS>(args)...);
	s += '\n';
	std::fputs(s.c_str(), stdout);
}

}

template<>
struct std::formatter<fmt::WideToChar> : std::formatter<std::string_view> {
	auto format(const fmt::WideToChar& wstr, std::format_context& ctx) const
	{
		return std::formatter<std::string_view>::format(ie::MBStringFromString(wstr.string), ctx);
	}
};
