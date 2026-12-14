// SPDX-FileCopyrightText: 2009 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "KeyMap.h"

#include "Interface.h"
#include "ScriptEngine.h"


#include <unordered_set>
#include <utility>

namespace ie {




const KeyMap::Function* KeyMap::LookupFunction(const StringView& key)
{
	return keymap.Get(key);
}

}
