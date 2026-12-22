// SPDX-License-Identifier: GPL-2.0-or-later
#include "ResRef.h"

namespace ie {

namespace {
struct ExtEntry {
	uint16_t type;
	const char* ext;
};
// GemRB core/ResourceManager.cpp TypeExt table (key-file range types only).
constexpr ExtEntry kExts[] = {
	{ RES_2DA, "2da" }, { RES_ACM, "acm" }, { RES_ARE, "are" }, { RES_BAM, "bam" },
	{ RES_BCS, "bcs" }, { RES_BS, "bs" }, { RES_BMP, "bmp" }, { RES_PNG, "png" }, { RES_CHR, "chr" },
	{ RES_CHU, "chu" }, { RES_CRE, "cre" }, { RES_DLG, "dlg" }, { RES_EFF, "eff" },
	{ RES_GAM, "gam" }, { RES_IDS, "ids" }, { RES_INI, "ini" }, { RES_ITM, "itm" },
	{ RES_MOS, "mos" }, { RES_MUS, "mus" }, { RES_MVE, "mve" }, { 0x007, "ogg" },
	{ RES_PLT, "plt" }, { RES_PRO, "pro" }, { RES_PVRZ, "pvrz" }, { RES_SPL, "spl" },
	{ RES_SRC, "src" }, { RES_STO, "sto" }, { RES_TIS, "tis" }, { RES_TTF, "ttf" },
	{ 0x3FC, "vef" }, { RES_VVC, "vvc" }, { RES_WAV, "wav" }, { RES_WED, "wed" },
	{ RES_WFX, "wfx" }, { RES_WMP, "wmp" }, { 0x3FE, "bio" }, { RES_WBM, "wbm" },
};
} // namespace

const char* TypeExt(uint16_t type)
{
	for (const auto& e : kExts) {
		if (e.type == type) return e.ext;
	}
	return "";
}

uint16_t TypeFromExt(std::string_view ext)
{
	for (const auto& e : kExts) {
		std::string_view s(e.ext);
		if (s.size() != ext.size()) continue;
		bool same = true;
		for (size_t i = 0; i < s.size(); ++i) {
			char c = ext[i];
			if (c >= 'A' && c <= 'Z') c = char(c + 32);
			if (c != s[i]) { same = false; break; }
		}
		if (same) return e.type;
	}
	return 0;
}

} // namespace ie
