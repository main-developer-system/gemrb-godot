// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Interface.cpp, its sound part.
#include "Interface.h"
#include "Log.h"
#include "SClassID.h"

namespace ie {

static const ieVariable star = "*";

bool Interface::ReadMusicTable(const ResRef& tablename, int col)
{
	AutoTable tm = gamedata->LoadTable(tablename);
	if (!tm)
		return false;

	for (TableMgr::index_t i = 0; i < tm->GetRowCount(); i++) {
		musiclist.emplace_back(tm->QueryField(i, col));
	}

	return true;
}

bool Interface::ReadSoundChannelsTable()
{
	AutoTable tm = gamedata->LoadTable("sndchann");
	if (!tm) {
		return false;
	}

	// reverb is currently ignored
	TableMgr::index_t ivol = tm->GetColumnIndex("VOLUME");
	for (TableMgr::index_t i = 0; i < tm->GetRowCount(); i++) {
		auto rowname = tm->GetRowName(i);
		// translate some alternative names for the IWDs
		if (rowname == "ACTION")
			rowname = "ACTIONS";
		else if (rowname == "SWING")
			rowname = "SWINGS";

		int volume = tm->QueryFieldSigned<int>(i, ivol);
		audioSettings.UpdateChannel(rowname, volume);
	}
	return true;
}

const ieVariable& Interface::GetMusicPlaylist(size_t SongType) const
{
	if (SongType >= musiclist.size()) return star;
	return musiclist[SongType];
}

void Interface::DisableMusicPlaylist(size_t SongType)
{
	if (SongType < musiclist.size()) {
		musiclist[SongType] = star;
	}
}

void Interface::InitAudio()
{
	ShutdownAudio();
	music = MakePluginHolder<MusicMgr>(IE_MUS_CLASS_ID);
	music->Init();

	musiclist.clear();
	bool ret;
	if (HasFeature(GFFlags::HAS_SONGLIST)) {
		ret = ReadMusicTable("songlist", 1);
	} else {
		/*since bg1 and pst has no .2da for songlist,
		we must supply one in the gemrb/override folder.
		It should be: music.2da, first column is a .mus filename*/
		ret = ReadMusicTable("music", 0);
	}
	if (!ret) {
		Log(LogLevel::Warning, "Core", "Didn't find music list.");
	}
	if (!ReadSoundChannelsTable()) {
		Log(LogLevel::Warning, "Core", "Failed to read channel table.");
	}
	audioSettings.SetScreenSize({ config.Width, config.Height });

	ambientManager = std::make_unique<AmbientMgr>();
	audioPlayback = std::make_unique<AudioPlayback>(gamedata->defaultSounds);
	audioSpatialMonitor = std::make_unique<SpatialMonitor>();
	musicLoop = std::make_unique<MusicLoop>();
}

void Interface::ShutdownAudio()
{
	audioSpatialMonitor.reset();
	audioPlayback.reset();
	ambientManager.reset();
	musicLoop.reset();
	music.reset();
}

void Interface::UpdateAudio()
{
	if (!musicLoop) return;
	ambientManager->Update();
	musicLoop->Update();
}

// a map may go before or after the core's audio (the tests load maps without it)
AmbientMgr& Interface::GetAmbientManager()
{
	if (!ambientManager) ambientManager = std::make_unique<AmbientMgr>();
	return *ambientManager;
}

MusicLoop& Interface::GetMusicLoop()
{
	return *musicLoop;
}

SpatialMonitor& Interface::GetAudioSpatialMonitor()
{
	return *audioSpatialMonitor;
}

AudioPlayback& Interface::GetAudioPlayback()
{
	return *audioPlayback;
}

}
