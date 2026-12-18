// SPDX-FileCopyrightText: 2025 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef H_AUDIO_PLAYBACK
#define H_AUDIO_PLAYBACK

#include "AudioBackend.h"
#include "AudioSettings.h"
#include "BufferCache.h"

#include "ResRef.h"

#include <set>
#include <vector>

// still in use by Python
static constexpr uint8_t GEM_SND_SPEECH = 4;

namespace ie {

class Map;

class PlaybackHandle {
public:
	PlaybackHandle() = default;
	PlaybackHandle(Holder<SoundSourceHandle> source, time_t length, int32_t height = 0);

	time_t GetLengthMs() const;
	const Holder<SoundSourceHandle>& GetSourceHandle() const;
	bool IsPlaying() const;
	void SetPosition(const Point& p);
	void Stop();
	void StopLooping();

private:
	Holder<SoundSourceHandle> source;
	time_t length = 0;
	int32_t height = 0;
};

class AudioPlayback {
public:
	explicit AudioPlayback(const std::vector<ResRef>& defaultSounds);

	Holder<PlaybackHandle> Play(StringView resource, AudioPreset preset, SFXChannel channel, const Point& point);
	Holder<PlaybackHandle> Play(StringView resource, AudioPreset preset, SFXChannel channel);
	Holder<PlaybackHandle> Play(StringView resource, const AudioPlaybackConfig& config);
	Holder<PlaybackHandle> PlayDirectional(StringView resource, SFXChannel channel, const Point& point, orient_t orientation);
	Holder<PlaybackHandle> PlayDefaultSound(size_t index, SFXChannel channel);
	Holder<PlaybackHandle> PlayDefaultSound(size_t index, const AudioPlaybackConfig& config);
	time_t PlaySpeech(StringView resource, const AudioPlaybackConfig& config, bool interrupt = true);
	// GemRB's fixed strings and literals all turn into its StringView; here a literal would
	// also turn into a ResRef, so each kind has its own overload
	template<class S, class... Args>
		requires(!std::is_same_v<std::decay_t<S>, StringView>)
	Holder<PlaybackHandle> Play(const S& resource, Args&&... args)
	{
		return Play(View(resource), std::forward<Args>(args)...);
	}
	template<class S>
		requires(!std::is_same_v<std::decay_t<S>, StringView>)
	Holder<PlaybackHandle> PlayDirectional(const S& resource, SFXChannel channel, const Point& point, orient_t orientation)
	{
		return PlayDirectional(View(resource), channel, point, orientation);
	}
	void StopSpeech();

private:
	static StringView View(const char* s) { return s; }
	static StringView View(const std::string& s) { return s; }
	static StringView View(const ResRef& s) { return s.c_str(); }
	template<class S>
		requires requires(const S& s) { s.view(); }
	static StringView View(const S& s) { return s.view(); }

	AudioBufferCache bufferCache { 40 };
	Holder<SoundSourceHandle> speech;
	std::set<Holder<SoundSourceHandle>> activeSources;

	const std::vector<ResRef>& defaultSounds;

	void Housekeeping();
	BufferCacheEntry GetBuffer(StringView resource, const AudioPlaybackConfig& config);
};

}

#endif
