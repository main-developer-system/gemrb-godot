// SPDX-License-Identifier: GPL-2.0-or-later
// Interface parts that stand in for GemRB plugins not ported yet (music, movies). The GUI
// script engine is in guiscripts/GUIScriptEngine.cpp.
#include "Interface.h"
#include "Log.h"
#include "ScriptEngine.h"

#include <mutex>
#include <set>
#include <string>

namespace ie {


}

#include "Video.h"

namespace ie {

// GemRB Interface.cpp: the video driver plugin. Godot draws, so none is loaded; the
// drawing code that calls it (Map::DrawMap and the like) is not run by the Godot side.
PluginHolder<Video> VideoDriver;

}

namespace ie {


}

namespace ie {

int Interface::PlayMovie(const ResRef& movieRef)
{
	static std::set<uint64_t> reported;
	if (reported.insert(movieRef.Key()).second) {
		Log(LogLevel::Message, "Interface", "Movie {} waits for the video stage; not played", movieRef);
	}
	return -1;
}

}
