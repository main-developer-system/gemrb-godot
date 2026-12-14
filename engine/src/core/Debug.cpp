// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include "Debug.h"

#include <atomic>

namespace ie {

// read by the pathfinder worker threads too
static std::atomic<uint32_t> debugFlags { 0 };

bool InDebugMode(DebugMode modes) noexcept
{
	return debugFlags.load() & uint32_t(modes);
}

bool SetDebugMode(DebugMode modes, BitOp op) noexcept
{
	uint32_t flags = debugFlags.load();
	bool ok = SetBits(flags, uint32_t(modes), op);
	debugFlags.store(flags);
	return ok;
}

}
