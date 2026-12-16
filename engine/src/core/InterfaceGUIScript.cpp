// SPDX-License-Identifier: GPL-2.0-or-later
// Interface::GetGUIScriptEngine for the time before the GUI port (stage 10): GemRB's
// GUI scripts are Python modules (GUIWORLD, LoadScreen, PartyReform, Maze...), which
// this port turns into C++. The engine here takes each call the game logic makes and
// reports it, once per function, so nothing that would open a window is silent.
#include "Interface.h"
#include "Log.h"
#include "ScriptEngine.h"

#include <mutex>
#include <set>
#include <string>

namespace ie {

namespace {

class PendingGUIScripts : public ScriptEngine {
public:
	bool Init() override { return true; }
	bool LoadScript(const std::string&) override { return true; }
	Parameter RunFunction(const char* module, const char* function, const FunctionParameters&, bool) override
	{
		const std::string name = std::string(module ? module : "") + "." + (function ? function : "");
		std::lock_guard<std::mutex> g(lock);
		if (reported.insert(name).second) {
			Log(LogLevel::Warning, "GUIScript", "{} waits for the GUI port (stage 10)", name);
		}
		return Parameter();
	}
	bool ExecString(const std::string&, bool) override { return false; }

private:
	std::mutex lock;
	std::set<std::string> reported;
};

}

PluginHolder<ScriptEngine> Interface::GetGUIScriptEngine() const
{
	static PluginHolder<ScriptEngine> engine = std::make_shared<PendingGUIScripts>();
	return engine;
}

}

#include "Video.h"

namespace ie {

// GemRB Interface.cpp: the video driver plugin. Godot draws, so none is loaded; the
// drawing code that calls it (Map::DrawMap and the like) is not run by the Godot side.
PluginHolder<Video> VideoDriver;

}

namespace ie {

// Interface::ToggleViewsVisible / ToggleViewsEnabled: the window manager shows, hides,
// enables and disables window groups (the GUI port, stage 10); reported until then.
static void ReportViews(const char* what, const ResRef& group)
{
	static std::mutex lock;
	static std::set<std::string> reported;
	std::lock_guard<std::mutex> g(lock);
	const std::string name = std::string(what) + " " + group.c_str();
	if (reported.insert(name).second) {
		Log(LogLevel::Warning, "GUIScript", "{} waits for the GUI port (stage 10)", name);
	}
}

void Interface::ToggleViewsVisible(bool, const ResRef& group) const
{
	ReportViews("ToggleViewsVisible", group);
}

void Interface::ToggleViewsEnabled(bool, const ResRef& group) const
{
	ReportViews("ToggleViewsEnabled", group);
}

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
