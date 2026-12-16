// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB ImageMgr.h, as far as the core reaches into it. GemRB's image importers turn
// MOS/BMP/PNG into Sprite2Ds for its video driver; here Images.h decodes MOS and BMP and
// GetSprite2D hands the pixels to the video driver the same way. PNG is decoded by Godot
// (IEResources), so a PNG ImageMgr carries the size only.
#ifndef IMAGEMGR_H
#define IMAGEMGR_H

#include "Images.h"
#include "Sprite2D.h"

#include <memory>

namespace ie {

class ImageMgr {
public:
	explicit ImageMgr(Size size) : size(size) {}
	explicit ImageMgr(Image img) : size(img.width, img.height), image(std::move(img)), decoded(true) {}
	Holder<Sprite2D> GetSprite2D();

private:
	Size size;
	Image image;
	bool decoded = false;
};

// GemRB ResourceHolder (Resource.h)
template<typename T>
using ResourceHolder = std::shared_ptr<T>;

} // namespace ie

#endif
