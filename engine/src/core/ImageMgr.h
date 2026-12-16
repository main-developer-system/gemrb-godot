// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB ImageMgr.h, as far as the core reaches into it. GemRB's image importers turn
// MOS/BMP/PNG into Sprite2Ds for its video driver; here Godot decodes and draws images
// (Images.h, IEResources), and Sprite2D has no body until the GUI toolkit (stage 10).
// GetSprite2D therefore gives a Sprite2D that carries the image's size only (the map
// notes are placed by the small map's size); the Godot side draws the pixels.
#ifndef IMAGEMGR_H
#define IMAGEMGR_H

#include "Sprite2D.h"

#include <memory>

namespace ie {

class ImageMgr {
public:
	explicit ImageMgr(Size size) : size(size) {}
	Holder<Sprite2D> GetSprite2D() { return MakeHolder<Sprite2D>(Region(Point(), size)); }

private:
	Size size;
};

// GemRB ResourceHolder (Resource.h)
template<typename T>
using ResourceHolder = std::shared_ptr<T>;

} // namespace ie

#endif
