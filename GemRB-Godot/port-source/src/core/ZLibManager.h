// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Compressor.h and plugins/ZLibManager
#ifndef ZLIBMANAGER_H
#define ZLIBMANAGER_H

#include "DataStream.h"

namespace ie {

class ZLibManager {
public:
	/** decompresses (inflates) source into dest; size_guess is the compressed length, 0 if unknown */
	int Decompress(DataStream* dest, DataStream* source, unsigned int size_guess = 0) const;
	/** compresses (deflates, best compression) the rest of source into dest */
	int Compress(DataStream* dest, DataStream* source) const;
};

}

#endif
