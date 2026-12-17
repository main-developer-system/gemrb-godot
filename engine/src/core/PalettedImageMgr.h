// SPDX-FileCopyrightText: 2006 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/PalettedImageMgr.h and plugins/PLTImporter: the PLT false-color paper dolls.
// GemRB loads a PLT through its plugin manager; here GameData::GetResourceHolder makes
// the importer directly, the only PalettedImageMgr there is.
#ifndef PALETTEDIMAGEMGR_H
#define PALETTEDIMAGEMGR_H

#include "Sprite2D.h"
#include "ie_types.h"

namespace ie {

class DataStream;

/**
 * Base class for Paletted Imqge plugins
 *
 * This represents a false color image that is combined with
 * color data to generate a real image.
 */
class PalettedImageMgr {
public:
	virtual ~PalettedImageMgr() = default;
	virtual bool Import(DataStream* stream) = 0;
	/**
	 * Returns a @ref{Sprite2D} that has been colored with the given palette.
	 *
	 * @param[in] type Type of palette to use.
	 * @param[in] paletteIndex Array of palettes to use.
	 */
	virtual Holder<Sprite2D> GetSprite2D(unsigned int type, ieDword paletteIndex[8]) = 0;
};

class PLTImporter : public PalettedImageMgr {
private:
	ieDword Width = 0;
	ieDword Height = 0;
	void* pixels = nullptr;

public:
	PLTImporter() noexcept = default;
	PLTImporter(const PLTImporter&) = delete;
	~PLTImporter() override;
	PLTImporter& operator=(const PLTImporter&) = delete;
	bool Import(DataStream* stream) override;
	Holder<Sprite2D> GetSprite2D(unsigned int type, ieDword paletteIndex[8]) override;
};

}

#endif
