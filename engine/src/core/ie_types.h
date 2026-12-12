// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB includes/ie_types.h subset: the fixed-width IE field types.
#pragma once

#include "Common.h"

#include <cstdint>

namespace ie {

using ieByte = unsigned char;
using ieByteSigned = signed char;
using ieWord = uint16_t;
using ieWordSigned = int16_t;
using ieDword = uint32_t;
using ieDwordSigned = int32_t;

using ieVariable = FixedString<32>;

} // namespace ie
