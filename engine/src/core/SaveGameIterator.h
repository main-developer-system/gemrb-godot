// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/SaveGameIterator.h, the part the game calls before the saving stage: an
// autosave on area travel (Map::MoveToNewArea) reports itself and saves nothing yet. The
// saving stage ports the whole class over this.
#pragma once

#include "Holder.h"
#include "Sprite2D.h"

namespace ie {

class SaveGameIterator {
public:
	int CreateSaveGame(int index, bool mqs, Holder<Sprite2D> preview) const;
};

} // namespace ie
