// SPDX-License-Identifier: GPL-2.0-or-later
#include "Audio.h"

#include "script/ScriptUnported.h"

namespace ie {

std::shared_ptr<PlaybackHandle> AudioPlayback::Play(std::string_view resource, AudioPreset, SFXChannel, const Point& point)
{
	lastRequested = ResRef(resource);
	lastPoint = point;
	++requests;
	ReportUnported("AudioPlayback::Play (sound, stage 12)");
	return nullptr;
}

std::shared_ptr<PlaybackHandle> AudioPlayback::Play(std::string_view resource, AudioPreset preset, SFXChannel channel)
{
	return Play(resource, preset, channel, Point());
}

std::shared_ptr<PlaybackHandle> AudioPlayback::Play(std::string_view resource, const AudioPlaybackConfig& config)
{
	return Play(resource, AudioPreset::Spatial, SFXChannel::Actions, Point(config.position));
}

std::shared_ptr<PlaybackHandle> AudioPlayback::PlayDirectional(std::string_view resource, SFXChannel channel, const Point& point, orient_t)
{
	return Play(resource, AudioPreset::Spatial, channel, point);
}

} // namespace ie

