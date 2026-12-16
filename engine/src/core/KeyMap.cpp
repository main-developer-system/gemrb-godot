// SPDX-FileCopyrightText: 2009 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "KeyMap.h"

#include "Interface.h"
#include "ScriptEngine.h"
#include "TableMgr.h"

#include "Log.h"
#include "FileStream.h"

#include <unordered_set>
#include <utility>

namespace ie {


//group can be:
//main gamecontrol
bool KeyMap::ResolveKey(unsigned short key, int group) const
{
	// FIXME: key is 2 bytes, but we ignore one. Some non english keyboards won't like this.
	char keystr[2] = { (char) key, 0 };
	if (key < 128) {
		Log(LogLevel::Message, "KeyMap", "Looking up key: {} ({}) ", key, keystr);
	} else {
		// We'd have to convert the codepoint into UTF-8 for non-ASCII numbers
		Log(LogLevel::Message, "KeyMap", "Looking up key: {}", key);
	}

	return ResolveName(keystr, group);
}

bool KeyMap::ResolveName(const StringView& name, int group) const
{
	auto lookup = keymap.Get(name);
	if (lookup == nullptr) {
		return false;
	}

	if (lookup->group != group) {
		return false;
	}

	Log(LogLevel::Message, "KeyMap", "RunFunction({}::{})", lookup->moduleName, lookup->function);
	core->GetGUIScriptEngine()->RunFunction(lookup->moduleName.c_str(), lookup->function.c_str());
	return true;
}

const KeyMap::Function* KeyMap::LookupFunction(const StringView& key)
{
	return keymap.Get(key);
}

}
