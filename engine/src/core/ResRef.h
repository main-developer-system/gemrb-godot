// SPDX-License-Identifier: GPL-2.0-or-later
// ResRef: GemRB core/Resource.h + ie_types. An 8-char, case-insensitive resource name,
// stored lowercased and NUL-padded so it hashes and compares as one 64-bit word.
#pragma once

#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <string_view>

namespace ie {

class ResRef {
public:
	ResRef() = default;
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
	uint64_t Key() const { uint64_t k; std::memcpy(&k, chars, 8); return k; }
	bool IsEmpty() const { return chars[0] == '\0'; }
	std::string Str() const { return std::string(chars, strnlen(chars, 8)); }
	bool operator==(const ResRef& o) const { return Key() == o.Key(); }
	bool operator!=(const ResRef& o) const { return Key() != o.Key(); }

private:
	char chars[8] = {};
};

// Resource type ids, from GemRB GUIScripts/ie_restype.py and core/Resource.h.
enum : uint16_t {
	RES_BMP = 0x001, RES_MVE = 0x002, RES_WAV = 0x004, RES_WFX = 0x005, RES_PLT = 0x006,
	RES_BAM = 0x3E8, RES_WED = 0x3E9, RES_CHU = 0x3EA, RES_TIS = 0x3EB, RES_MOS = 0x3EC,
	RES_ITM = 0x3ED, RES_SPL = 0x3EE, RES_BCS = 0x3EF, RES_IDS = 0x3F0, RES_CRE = 0x3F1,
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
struct ResKeyHash {
	size_t operator()(const ResKey& k) const noexcept
	{
		return std::hash<uint64_t>()(k.ref.Key() * 31u + k.type);
	}
};

} // namespace ie
