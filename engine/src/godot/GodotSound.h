// SPDX-License-Identifier: GPL-2.0-or-later
// The sound output: Godot's audio thread asks this stream for samples, the core's mixer
// (AudioMixer, GemRB's AudioBackend) makes them.
#pragma once

#include "AudioMixer.h"

#include <godot_cpp/classes/audio_frame.hpp>
#include <godot_cpp/classes/audio_stream.hpp>
#include <godot_cpp/classes/audio_stream_playback.hpp>

#include <memory>
#include <vector>

class IESoundPlayback : public godot::AudioStreamPlayback {
	GDCLASS(IESoundPlayback, godot::AudioStreamPlayback)

public:
	void _start(double from_pos) override;
	void _stop() override;
	bool _is_playing() const override;
	int32_t _mix(godot::AudioFrame* buffer, float rate_scale, int32_t frames) override;

	std::shared_ptr<ie::AudioMixer> mixer;

protected:
	static void _bind_methods() {}

private:
	float rate = 44100.0f;
	bool playing = false;
	std::vector<float> samples;
};

class IESoundStream : public godot::AudioStream {
	GDCLASS(IESoundStream, godot::AudioStream)

public:
	godot::Ref<godot::AudioStreamPlayback> _instantiate_playback() const override;

	std::shared_ptr<ie::AudioMixer> mixer;

protected:
	static void _bind_methods() {}
};

// adds a player for the core's mixer to the node
void StartSound(godot::Node* node);
