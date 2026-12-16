// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Audio: the playback interface the game objects call. AudioSettings' channel
// and preset enums are GemRB's; AudioPlayback::Play reports itself once per call site
// kind until the audio port (stage 12) plays the sound through Godot.
#pragma once

#include "Region.h"
#include "ResRef.h"

#include <memory>
#include <string_view>
#include <vector>

namespace ie {

enum class SFXChannel : unsigned int {
	Narrator,
	MainAmbient, // AREA_AMB in the 2da
	Actions,
	Swings,
	Casting,
	GUI,
	Dialog,
	Char0,
	Char1, // all the other CharN are used derived from Char0
	Char2,
	Char3,
	Char4,
	Char5,
	Char6,
	Char7,
	Char8,
	Char9,
	Monster,
	Hits,
	Missile,
	AmbientLoop,
	AmbientOther,
	WalkChar,
	WalkMonster,
	Armor,

	count
};

enum class AudioPreset {
	Dialog,
	EnvVoice,
	ScreenAction,
	Spatial,
	SpatialVoice
};

// GemRB Audio/Playback.h PlaybackHandle: no sound plays before the audio stage, so there is
// nothing to stop
class PlaybackHandle {
public:
	void Stop() {}
};

// GemRB Audio/PlaybackConfig.h
struct AudioPoint {
	AudioPoint() = default;
	AudioPoint(const Point& point, int32_t z = 0)
		: x(point.x), y(point.y), z(z) {}
	AudioPoint(int32_t x, int32_t y, int32_t z)
		: x(x), y(y), z(z) {}

	explicit operator Point() const { return { x, y }; }

	int32_t x = 0;
	int32_t y = 0;
	int32_t z = 0;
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
	std::shared_ptr<PlaybackHandle> Play(const ResRef& resource, AudioPreset preset, SFXChannel channel, const Point& point)
	{
		return Play(std::string_view(resource.c_str()), preset, channel, point);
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
