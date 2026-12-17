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

#include "MusicMgr.h"

namespace ie {

namespace {

// the music manager until the audio stage: it remembers the current playlist (the
// Godot side reads it from there when music arrives) and reports nothing playing
class PendingMusic : public MusicMgr {
public:
	void End() override {}
	void HardEnd() override {}
	void Start() override {}
	bool Init() override { return true; }
	bool OpenPlaylist(const ieVariable& name) override
	{
		current = name;
		return true;
	}
	int SwitchPlayList(const ieVariable& name, bool) override
	{
		current = name;
		return 0;
	}
	void PlayNext() override {}
	bool IsPlaying() override { return false; }
	bool IsCurrentPlayList(const ieVariable& name) override { return current == name; }

private:
	ieVariable current;
};

}

PluginHolder<MusicMgr> Interface::GetMusicMgr() const
{
	static PluginHolder<MusicMgr> music = std::make_shared<PendingMusic>();
	return music;
}

}

#include <set>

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
