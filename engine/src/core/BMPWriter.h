// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/ImageWriter.h and plugins/BMPWriter: a sprite to a 24-bit BMP.
#ifndef BMPWRITER_H
#define BMPWRITER_H

#include "DataStream.h"
#include "Holder.h"
#include "Sprite2D.h"

namespace ie {

class BMPWriter {
public:
	void PutImage(DataStream* output, Holder<Sprite2D> sprite);
};

}

#endif
