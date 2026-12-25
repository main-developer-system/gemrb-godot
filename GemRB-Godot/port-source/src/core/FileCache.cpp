// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include "FileCache.h"

#include "FileStream.h"
#include "Interface.h"
#include "Log.h"
#include "VFS.h"
#include "ZLibManager.h"
#include "globals.h"

namespace ie {

DataStream* CacheCompressedStream(DataStream* stream, const path_t& filename, int length, bool overwrite)
{
	path_t fname = ExtractFileFromPath(filename);
	path_t path = PathJoin(core->config.CachePath, fname);

	if (overwrite || !FileExists(path)) {
		FileStream out;
		if (!out.Create(path)) {
			Log(LogLevel::Error, "FileCache", "Cannot write {}.", path);
			return NULL;
		}

		ZLibManager comp;
		if (comp.Decompress(&out, stream, length) != GEM_OK)
			return NULL;
	} else {
		stream->Seek(length, GEM_CURRENT_POS);
	}
	return FileStream::OpenFile(path);
}

}
