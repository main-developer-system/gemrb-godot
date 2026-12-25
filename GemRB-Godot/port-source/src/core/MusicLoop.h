// SPDX-FileCopyrightText: 2025 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef H_AUDIO_MUSIC_LOOP
#define H_AUDIO_MUSIC_LOOP

#include "AudioBackend.h"
#include "Plugin.h"

#include <vector>

namespace ie {

class MusicLoop {
public:
	MusicLoop();
	MusicLoop(const MusicLoop&) = delete;
	~MusicLoop();

	void Load(ResourceHolder<SoundMgr> music);
	void ResetMusics();
	void Pause();
	void Resume();
	void Stop();
	void UpdateVolume();
	// GemRB runs this on a thread of its own (Loop), which reads the game's settings and
	// playlists with no lock; here the main loop calls it every frame
	void Update();

private:
	Holder<SoundStreamSourceHandle> streamHandle;
	std::vector<short> loadBuffer;

	ResourceHolder<SoundMgr> currentMusic;
	AudioBufferFormat currentFormat;

	bool rampUp = false;

	bool FillBuffers(uint16_t numBuffers);
};

}

#endif
