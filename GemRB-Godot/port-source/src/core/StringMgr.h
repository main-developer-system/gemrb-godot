// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB StringMgr.h: the string flags. GemRB's StringMgr plugin interface is our TlkFile.
#ifndef STRINGMGR_H
#define STRINGMGR_H

#include "Common.h"
#include "EnumFlags.h"
#include "ResRef.h"

#include <cstdint>

namespace ie {

enum class STRING_FLAGS : uint32_t {
	NONE = 0,
	STRREFON = 1,
	SOUND = 2,
	SPEECH = 4,
	ALLOW_ZERO = 8, // 0 strref is allowed
	RESOLVE_TAGS = 16,
	STRREFOFF = 256,
	// iwd2 also used 0x8000 to mark removed ctlk entries for recycling
};

/**
 * @struct StringBlock
 * Text and its associated sound.
 */

struct StringBlock {
	String text;
	ResRef Sound;

	StringBlock() noexcept = default;

	StringBlock(String text, const ResRef& soundRef) noexcept
		: text(std::move(text)), Sound(soundRef) {}

	StringBlock(StringBlock&&) noexcept = default;
	StringBlock(const StringBlock&) = delete;
};

} // namespace ie

#endif
