// SPDX-License-Identifier: GPL-2.0-or-later
#include "SaveGameIterator.h"

#include "script/ScriptUnported.h"

namespace ie {

int SaveGameIterator::CreateSaveGame(int, bool, Holder<Sprite2D>) const
{
	ReportUnported("SaveGameIterator::CreateSaveGame (saving stage)");
	return -1;
}

} // namespace ie
