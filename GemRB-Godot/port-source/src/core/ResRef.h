// SPDX-License-Identifier: GPL-2.0-or-later
// ResRef: GemRB core/Resource.h + ie_types. An 8-char, case-insensitive resource name,
// stored lowercased and NUL-padded so it hashes and compares as one 64-bit word.
#pragma once

#include <unordered_map>
#include <cstdint>
#include <cstring>
#include <functional>
#include <iterator>
#include <string>
#include <format>
#include <string>
#include <string_view>
#include <utility>

namespace ie {

class ResRef {
public:
	ResRef() = default;
	static constexpr size_t Size = 8; // CString.h FixedSizeString::Size
	ResRef(std::string_view s) // NOLINT(google-explicit-constructor)
	{
		size_t n = s.size() < 8 ? s.size() : 8;
		for (size_t i = 0; i < n; ++i) {
			char c = s[i];
			if (c == '\0') break;
			if (c >= 'A' && c <= 'Z') c = char(c + 32);
			chars[i] = c;
		}
	}
	ResRef(const char* s) : ResRef(std::string_view(s ? s : "")) {} // NOLINT(google-explicit-constructor)
	ResRef(const std::string& s) : ResRef(std::string_view(s)) {} // NOLINT(google-explicit-constructor)
	// from GemRB's other fixed strings (script parameters, variable names), first 8 chars
	template<class S>
		requires requires(const S& s) { s.view(); }
	ResRef(const S& s) : ResRef(s.view()) {} // NOLINT(google-explicit-constructor)
	// GemRB FixedSizeString::Format: formats into this, false if it was cut to 8
	template<class... Args>
	bool Format(std::format_string<Args...> f, Args&&... args)
	{
		std::string s = std::format(f, std::forward<Args>(args)...);
		*this = ResRef(s);
		return s.size() <= 8;
	}
	// GemRB FixedSizeString::Append: adds to the end, cut at 8 (lowercased as everywhere here)
	void Append(std::string_view s)
	{
		std::string whole = std::string(begin(), length()) + std::string(s);
		*this = ResRef(std::string_view(whole));
	}
	// NUL terminated only for a ResRef made as one (not one read through a script union)
	const char* c_str() const { return chars; }
	// GemRB's ResRef converts to its StringView (functional casts in the ported code)
	explicit operator std::string_view() const { return std::string_view(chars); }
	// lowercased here too: a ResRef read through a script parameter union keeps the
	// script's case, and GemRB compares resrefs without case
	// GemRB FixedSizeString's raw buffer access, for the text parser
	char* begin() { return chars; }
	const char* begin() const { return chars; }
	char* end() { return chars + length(); }
	const char* end() const { return chars + length(); }
	std::reverse_iterator<char*> rbegin() { return std::reverse_iterator<char*>(end()); }
	std::reverse_iterator<const char*> rbegin() const { return std::reverse_iterator<const char*>(end()); }
	std::reverse_iterator<char*> rend() { return std::reverse_iterator<char*>(begin()); }
	std::reverse_iterator<const char*> rend() const { return std::reverse_iterator<const char*>(begin()); }
	const char* bufend() const { return chars + 8; }
	// CString.h FixedSizeString::IsASCII
	bool IsASCII() const noexcept
	{
		for (int i = 0; i < 8 && chars[i]; ++i) {
			if (chars[i] < 0) return false;
		}
		return true;
	}
	char& operator[](size_t i) { return chars[i]; }
	const char& operator[](size_t i) const { return chars[i]; }
	uint64_t Key() const
	{
		char l[8] = {};
		for (int i = 0; i < 8 && chars[i]; ++i) l[i] = (chars[i] >= 'A' && chars[i] <= 'Z') ? char(chars[i] + 32) : chars[i];
		uint64_t k;
		std::memcpy(&k, l, 8);
		return k;
	}
	bool IsEmpty() const { return chars[0] == '\0'; }
	size_t length() const { return strnlen(chars, 8); }
	void Reset() { *this = ResRef(); } // FixedSizeString::Reset
	bool BeginsWith(std::string_view sv) const noexcept { return sv.size() <= 8 && strncasecmp(chars, sv.data(), sv.size()) == 0; }
	std::string Str() const { std::string s(chars, strnlen(chars, 8)); for (char& ch : s) if (ch >= 'A' && ch <= 'Z') ch = char(ch + 32); return s; }
	bool operator==(const ResRef& o) const { return Key() == o.Key(); }
	// GemRB FixedSizeString::operator< (strnicmp): case-insensitive order for maps
	bool operator<(const ResRef& o) const
	{
		for (size_t i = 0; i < 8; ++i) {
			int a = std::tolower((unsigned char) chars[i]), b = std::tolower((unsigned char) o.chars[i]);
			if (a != b) return a < b;
			if (!a) break;
		}
		return false;
	}
	bool operator!=(const ResRef& o) const { return Key() != o.Key(); }
	// GemRB FixedSizeString::operator bool: true when not empty
	explicit operator bool() const noexcept { return !IsEmpty(); }

private:
	char chars[9] = {}; // the ninth stays NUL, as in GemRB
};

// Resource type ids, from GemRB GUIScripts/ie_restype.py and core/Resource.h.
enum : uint16_t {
	RES_BMP = 0x001, RES_MVE = 0x002, RES_WAV = 0x004, RES_WFX = 0x005, RES_PLT = 0x006,
	RES_BAM = 0x3E8, RES_WED = 0x3E9, RES_CHU = 0x3EA, RES_TIS = 0x3EB, RES_MOS = 0x3EC,
	RES_ITM = 0x3ED, RES_SPL = 0x3EE, RES_BCS = 0x3EF, RES_BS = 0x3F9 /* player AI scripts, only in the scripts folder */, RES_IDS = 0x3F0, RES_CRE = 0x3F1,
	RES_ARE = 0x3F2, RES_DLG = 0x3F3, RES_2DA = 0x3F4, RES_GAM = 0x3F5, RES_STO = 0x3F6,
	RES_WMP = 0x3F7, RES_EFF = 0x3F8, RES_CHR = 0x3FA, RES_VVC = 0x3FB, RES_PRO = 0x3FD,
	RES_WBM = 0x3FF, RES_PVRZ = 0x404, RES_TTF = 0x40A, RES_PNG = 0x40B,
	RES_INI = 0x802, RES_SRC = 0x803, RES_MUS = 0xFFE, RES_ACM = 0xFFF,
};

// File extension for a type id (GemRB core/ResourceDesc / TypeExt). Empty if unknown.
const char* TypeExt(uint16_t type);
uint16_t TypeFromExt(std::string_view ext); // 0 if unknown

struct ResKey {
	ResRef ref;
	uint16_t type = 0;
	bool operator==(const ResKey& o) const { return ref == o.ref && type == o.type; }
};
struct ResRefHash {
	size_t operator()(const ResRef& r) const noexcept { return std::hash<uint64_t>()(r.Key()); }
};

// GemRB Resource.h ResRefMap
template<typename T>
using ResRefMap = std::unordered_map<ResRef, T, ResRefHash>;

struct ResKeyHash {
	size_t operator()(const ResKey& k) const noexcept
	{
		return std::hash<uint64_t>()(k.ref.Key() * 31u + k.type);
	}
};

// CString.h IsStar for resrefs: disabled table entries start with '*'
inline bool IsStar(const ResRef& s) { return s[0] == '*'; }

} // namespace ie

template<>
struct std::formatter<ie::ResRef> : std::formatter<std::string_view> {
	auto format(const ie::ResRef& r, std::format_context& ctx) const
	{
		const std::string s = r.Str();
		return std::formatter<std::string_view>::format(s, ctx);
	}
};
