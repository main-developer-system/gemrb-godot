// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Compressor.h: the one compressor is ZLibManager (PLUGIN_COMPRESSION_ZLIB)
#ifndef COMPRESSOR_H
#define COMPRESSOR_H

#include "Plugin.h"
#include "SClassID.h"
#include "ZLibManager.h"

namespace ie {

using Compressor = ZLibManager;

template<>
inline PluginHolder<Compressor> MakePluginHolder<Compressor>(int classID)
{
	if (classID != PLUGIN_COMPRESSION_ZLIB) return nullptr;
	return std::make_shared<ZLibManager>();
}

}

#endif
