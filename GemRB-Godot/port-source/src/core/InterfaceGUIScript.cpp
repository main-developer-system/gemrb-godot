// SPDX-License-Identifier: GPL-2.0-or-later
// Interface's video driver and GemRB Interface::PlayMovie. The GUI script engine is in
// guiscripts/GUIScriptEngine.cpp.
#include "AmbientMgr.h"
#include "GameControl.h"
#include "GameData.h"
#include "Interface.h"
#include "Log.h"
#include "MVEPlayer.h"
#include "bik/BIKPlayer.h"
#include "MusicMgr.h"
#include "Playback.h"
#include "SClassID.h"
#include "ScriptEngine.h"
#include "Tables.h"
#include "Window.h"
#include "WindowManager.h"

#include <cctype>
#include <map>
#include <string>

#include "Video.h"

namespace ie {

// GemRB Interface.cpp: the video driver plugin. Godot draws, so none is loaded; the
// drawing code that calls it (Map::DrawMap and the like) is not run by the Godot side.
PluginHolder<Video> VideoDriver;

}

namespace ie {

// GemRB opens the plugin that knows the resource's type
std::shared_ptr<MoviePlayer> GameData::MovieHolder(const ResRef& name) const
{
	if (auto stream = rm.Get(name, IE_MVE_CLASS_ID)) {
		auto player = std::make_shared<MVEPlayer>();
		if (player->Open(std::move(stream))) return player;
		// a BIK movie under an MVE movie's name, as the later games have them
		auto bik = std::make_shared<BIKPlayer>();
		if (bik->Open(rm.Get(name, IE_MVE_CLASS_ID))) return bik;
		Log(LogLevel::Error, "Interface", "Movie {} cannot be read", name);
		return nullptr;
	}
	Log(LogLevel::Warning, "Interface", "Movie {} is not in the game's data", name);
	return nullptr;
}

/** Plays a Movie */
int Interface::PlayMovie(const ResRef& movieRef)
{
	if (IsStar(movieRef)) return -1;
	ResRef actualMovieRef = movieRef;

	//check whether there is an override for this movie
	std::string sound_resref;
	AutoTable mvesnd = gamedata->LoadTable("mvesnd", true);
	if (mvesnd) {
		TableMgr::index_t row = mvesnd->GetRowIndex(movieRef);
		if (row != TableMgr::npos) {
			TableMgr::index_t mvecol = mvesnd->GetColumnIndex("override");
			if (mvecol != TableMgr::npos) {
				actualMovieRef = mvesnd->QueryField(row, mvecol);
			}
			TableMgr::index_t sndcol = mvesnd->GetColumnIndex("sound_override");
			if (sndcol != TableMgr::npos) {
				sound_resref = mvesnd->QueryField(row, sndcol);
			}
		}
	}

	//shutting down music and ambients before movie
	if (music)
		music->HardEnd();
	GetAmbientManager().Deactivate();
	if (audioPlayback) audioPlayback->StopSpeech();

	moviePlayer = gamedata->MovieHolder(actualMovieRef);
	if (!moviePlayer) {
		return -1;
	}

	bool subtitles = gamedata->vars.Get("Display Movie Subtitles", 0) == 1; // IWD(2)/BG2
	subtitles |= gamedata->vars.Get("Display Subtitles", 0) == 1; // BG2
	subtitles |= gamedata->vars.Get("Subtitles", 0) == 1; // always present

	moviePlayer->EnableSubtitles(subtitles);

	class IESubtitles : public MoviePlayer::SubtitleSet {
		using FrameMap = std::map<size_t, ieStrRef>;
		FrameMap subs;
		mutable size_t nextSubFrame = 0;
		mutable String cachedSub;

	public:
		// default color taken from BGEE.lua
		IESubtitles(Holder<Font> fnt, const AutoTable& sttable, const Color& col = Color(0xe9, 0xe2, 0xca, 0xff))
			: MoviePlayer::SubtitleSet(std::move(fnt), col)
		{
			for (TableMgr::index_t i = 0; i < sttable->GetRowCount(); ++i) {
				const auto& rowName = sttable->GetRowName(i);
				if (!std::isdigit(rowName[0])) continue; // this skips the initial palette rows (red, blue, green)

				int frameField = sttable->QueryFieldSigned<int>(i, 0);
				ieStrRef strField = sttable->QueryFieldAsStrRef(i, 1);
				subs[frameField] = strField;
			}
		}

		size_t NextSubtitleFrame() const override
		{
			return nextSubFrame;
		}

		const String& SubtitleAtFrame(size_t frameNum) const override
		{
			// FIXME: we cant go backwards now... we dont need to, but this is ugly
			if (frameNum >= NextSubtitleFrame()) {
				FrameMap::const_iterator it;
				it = subs.upper_bound(frameNum);
				nextSubFrame = it == subs.end() ? size_t(-1) : it->first; // GemRB reads past the end after the last one
				if (it != subs.begin()) {
					--it;
				}
				cachedSub = core->GetString(it->second);
				Log(LogLevel::Message, "Interface", "Subtitle from picture {}: {}", frameNum, fmt::WideToChar { cachedSub });
			}

			return cachedSub;
		}
	};

	AutoTable sttable = gamedata->LoadTable(movieRef, true);
	auto font = GetFont(ResRef(gamedata->GemRBIni().GetString("resources", "MovieFont")));
	if (sttable && font && sttable->GetColumnName(0) == "Frame") {
		int r = sttable->QueryFieldSigned<int>("red", "frame");
		int g = sttable->QueryFieldSigned<int>("green", "frame");
		int b = sttable->QueryFieldSigned<int>("blue", "frame");

		if (r || g || b) {
			moviePlayer->SetSubtitles(std::make_unique<IESubtitles>(std::move(font), sttable, Color(r, g, b, 0xff)));
		} else {
			moviePlayer->SetSubtitles(std::make_unique<IESubtitles>(std::move(font), sttable));
		}
	}

	Holder<PlaybackHandle> soundOverride;
	if (!sound_resref.empty()) {
		soundOverride = GetAudioPlayback().Play(sound_resref, audioSettings.ConfigPresetMovie());
	}

	// clear whatever is currently on screen
	GameControl* gc = GetGameControl();
	bool inCutScene = false;
	if (gc) {
		inCutScene = gc->GetScreenFlags().Test(ScreenFlags::Cutscene);
	}
	SetCutSceneMode(true);

	Region screen(0, 0, config.Width, config.Height);
	Window* win = winmgr->MakeWindow(screen);
	win->SetFlags(Window::Borderless | Window::NoSounds, BitOp::OR);
	winmgr->PresentModalWindow(win);
	WindowManager::CursorFeedback cur = winmgr->SetCursorFeedback(WindowManager::MOUSE_NONE);
	winmgr->DrawWindows();

	const tick_t started = GetMilliseconds();
	moviePlayer->Play(win);
	Log(LogLevel::Message, "Interface", "Movie {} played for {} ms", actualMovieRef, GetMilliseconds() - started);
	win->Close();
	winmgr->SetCursorFeedback(cur);
	// only reset if it wasn't active before we started or if there's no game yet
	if (!inCutScene) {
		SetCutSceneMode(false);
	}
	if (soundOverride) {
		soundOverride->Stop();
	}

	//restarting music
	if (music)
		music->Start();
	GetAmbientManager().Activate();

	// make the movie available in the movies list immediately
	gamedata->vars.Set(movieRef.c_str(), 1);
	SaveConfig();
	return 0;
}

bool Interface::PlayingMovie() const
{
	return moviePlayer && moviePlayer->IsPlaying();
}

void Interface::StopMovie() const
{
	if (PlayingMovie()) moviePlayer->Stop();
}

}
