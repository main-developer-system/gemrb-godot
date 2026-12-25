// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB plugins/BAMImporter/BAMFontManager: a Font from a BAM, one glyph per frame. GemRB
// reaches it through the plugin system (FontManager, BAMImporter::GetAnimationFactory);
// here the BAM's AnimationFactory comes from GameData's factory cache.
#ifndef BAMFONTMANAGER_H
#define BAMFONTMANAGER_H

#include "Font.h"
#include "ResRef.h"

namespace ie {

class GameData;

class BAMFontManager {
public:
	bool Import(GameData& gd, const ResRef& resRef);
	Holder<Font> GetFont(unsigned short ptSize, FontStyle style, bool background);

private:
	std::shared_ptr<const class AnimationFactory> af;
	bool isStateFont = false;
	ResRef resRef;
};

}

#endif
