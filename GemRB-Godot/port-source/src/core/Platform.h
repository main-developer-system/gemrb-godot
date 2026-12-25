// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB includes/Platform.h subset: branch hints and inlining control.
#pragma once

#if defined(__GNUC__) || defined(__clang__)
	#define GEM_LIKELY(x)   __builtin_expect(!!(x), 1)
	#define GEM_UNLIKELY(x) __builtin_expect(!!(x), 0)
	#define GEM_NOINLINE    __attribute__((noinline))
#else
	#define GEM_LIKELY(x)   (x)
	#define GEM_UNLIKELY(x) (x)
	#define GEM_NOINLINE
#endif
