// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Audio: the playback interface the game objects call (AudioSettings.h, ported
// whole, has the channels, presets and configs); AudioPlayback::Play reports itself once per call site
// kind until the audio port (stage 12) plays the sound through Godot.
#pragma once

#include "AudioSettings.h"
#include "Region.h"
#include "ResRef.h"

#include <memory>
#include <string_view>
#include <vector>

namespace ie {

// GemRB Audio/Playback.h PlaybackHandle: no sound plays before the audio stage, so there is
// nothing to stop
class PlaybackHandle {
public:
	void Stop() {}
	// GemRB PlaybackHandle::GetLengthMs: no sound plays before the audio stage, so 0
	tick_t GetLengthMs() const { return 0; }
	bool IsPlaying() const { return false; }
	void SetPosition(const Point&) {}
	void StopLooping() {}
};

// GemRB Audio/AudioBackend.h, the part the game calls before sound arrives (stage 12): the
// listener follows the viewport (GameControl::MoveViewportUnlockedTo). The Godot audio
// backend replaces this with the whole interface.
class AudioBackend {
public:
	const AudioPoint& GetListenerPosition() const { return listener; }
	void SetListenerPosition(const AudioPoint& p) { listener = p; }

private:
	AudioPoint listener;
};

class AudioPlayback {
public:
	std::shared_ptr<PlaybackHandle> Play(std::string_view resource, AudioPreset preset, SFXChannel channel, const Point& point);
	std::shared_ptr<PlaybackHandle> Play(std::string_view resource, AudioPreset preset, SFXChannel channel);
	// GemRB's overloads that take a finished AudioSettings config
	std::shared_ptr<PlaybackHandle> Play(std::string_view resource, const AudioPlaybackConfig& config);
	// GemRB AudioPlayback::PlaySpeech: one speech source, a new line stops the last. Until the
	// audio backend arrives this plays like any other sound and returns no length.
	time_t PlaySpeech(std::string_view resource, const AudioPlaybackConfig& config, bool /*interrupt*/ = true)
	{
		Play(resource, config);
		return 0;
	}
	std::shared_ptr<PlaybackHandle> PlayDirectional(std::string_view resource, SFXChannel channel, const Point& point, orient_t orientation);
	std::shared_ptr<PlaybackHandle> PlayDirectional(const ResRef& resource, SFXChannel channel, const Point& point, orient_t orientation)
	{
		return PlayDirectional(std::string_view(resource.c_str()), channel, point, orientation);
	}
	std::shared_ptr<PlaybackHandle> PlayDefaultSound(size_t index, const AudioPlaybackConfig& config)
	{
		if (index >= defaultSounds.size()) {
			return {};
		}
		return Play(std::string_view(defaultSounds[index].c_str()), config);
	}
	// a literal converts to both a view and a ResRef: GemRB's Play takes a StringView
	std::shared_ptr<PlaybackHandle> Play(const char* resource, AudioPreset preset, SFXChannel channel, const Point& point)
	{
		return Play(std::string_view(resource), preset, channel, point);
	}
	std::shared_ptr<PlaybackHandle> Play(const char* resource, AudioPreset preset, SFXChannel channel)
	{
		return Play(std::string_view(resource), preset, channel);
	}
	// script strings (FixedString) convert to both a view and a ResRef: GemRB takes them as a view
	template<size_t N>
	std::shared_ptr<PlaybackHandle> Play(const FixedString<N>& resource, AudioPreset preset, SFXChannel channel, const Point& point)
	{
		return Play(resource.view(), preset, channel, point);
	}
	template<size_t N>
	std::shared_ptr<PlaybackHandle> Play(const FixedString<N>& resource, AudioPreset preset, SFXChannel channel)
	{
		return Play(resource.view(), preset, channel);
	}
	std::shared_ptr<PlaybackHandle> Play(const ResRef& resource, AudioPreset preset, SFXChannel channel, const Point& point)
	{
		return Play(std::string_view(resource.c_str()), preset, channel, point);
	}
	std::shared_ptr<PlaybackHandle> Play(const ResRef& resource, const AudioPlaybackConfig& config)
	{
		return Play(std::string_view(resource.c_str()), config);
	}
	std::shared_ptr<PlaybackHandle> Play(const ResRef& resource, AudioPreset preset, SFXChannel channel)
	{
		return Play(std::string_view(resource.c_str()), preset, channel);
	}
	// AudioPlayback::PlayDefaultSound: a defsound.2da entry (DS_* in defsounds.h)
	std::shared_ptr<PlaybackHandle> PlayDefaultSound(size_t index, SFXChannel channel = SFXChannel::GUI)
	{
		if (index >= defaultSounds.size()) {
			return {};
		}
		return Play(defaultSounds[index], AudioPreset::ScreenAction, channel);
	}
	std::vector<ResRef> defaultSounds; // Interface::Init fills it, as GemRB's constructor does

	// the sound most recently asked for, so tests can see what would have played
	ResRef lastRequested;
	Point lastPoint;
	size_t requests = 0;
};

} // namespace ie
