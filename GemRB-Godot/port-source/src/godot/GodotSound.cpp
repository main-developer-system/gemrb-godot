// SPDX-License-Identifier: GPL-2.0-or-later
#include "GodotSound.h"

#include "Interface.h"
#include "Recorder.h"

#include <godot_cpp/classes/audio_server.hpp>
#include <godot_cpp/classes/audio_stream_player.hpp>

using namespace godot;

void IESoundPlayback::_start(double)
{
	rate = AudioServer::get_singleton()->get_mix_rate();
	playing = true;
}

void IESoundPlayback::_stop()
{
	playing = false;
}

bool IESoundPlayback::_is_playing() const
{
	return playing;
}

// on the audio thread; the mixer has its own lock
int32_t IESoundPlayback::_mix(AudioFrame* buffer, float, int32_t frames)
{
	samples.resize(size_t(frames) * 2);
	mixer->Mix(samples.data(), size_t(frames), rate);
	Recorder::Get().Heard(samples.data(), size_t(frames), rate);
	for (int32_t i = 0; i < frames; ++i) {
		buffer[i].left = samples[size_t(i) * 2];
		buffer[i].right = samples[size_t(i) * 2 + 1];
	}
	return frames;
}

Ref<AudioStreamPlayback> IESoundStream::_instantiate_playback() const
{
	Ref<IESoundPlayback> playback;
	playback.instantiate();
	playback->mixer = mixer;
	return playback;
}

void StartSound(Node* node)
{
	auto mixer = std::dynamic_pointer_cast<ie::AudioMixer>(ie::core->GetAudioDrv());
	if (!mixer) return;
	Ref<IESoundStream> stream;
	stream.instantiate();
	stream->mixer = mixer;
	auto* player = memnew(AudioStreamPlayer);
	player->set_name("GemRBSound");
	player->set_stream(stream);
	// menus and the paused game keep their sound
	player->set_process_mode(Node::PROCESS_MODE_ALWAYS);
	node->add_child(player);
	player->play();
}
