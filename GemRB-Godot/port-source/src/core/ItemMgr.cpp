// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Interface.h"
#include "ItemMgr.h"

#include "GameData.h"

namespace ie {

ItemMgr::ItemMgr(void)
{
	tooltipTable = core->gamedata->LoadTable("tooltip", true);
	exclusionTable = core->gamedata->LoadTable("itemexcl", true);
	dialogTable = core->gamedata->LoadTable("itemdial", true);
}

}
