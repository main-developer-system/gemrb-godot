// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Debug.h: the debug channels the debug console (stage 12) switches on
#pragma once

#include "Variables.h"

#include <cstdint>

namespace ie {

enum class DebugMode : uint32_t {
	NONE = 0,
	REFERENCE = 1, // unused
	CUTSCENE = 2,
	VARIABLES = 4,
	ACTIONS = 8,
	TRIGGERS = 16,
	VIEWS = 32,
	WINDOWS = 64,
	FONTS = 128,
	TEXT = 256,
	PATHFINDER = 512,
	PROJECTILES = 1024,
};

bool InDebugMode(DebugMode modes) noexcept;
bool SetDebugMode(DebugMode modes, BitOp op = BitOp::SET) noexcept;

}
