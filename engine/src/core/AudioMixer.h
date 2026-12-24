// SPDX-License-Identifier: GPL-2.0-or-later
// The port's AudioBackend: a software mixer that follows what GemRB's OpenALAudio asks of
// OpenAL (linear clamped distance, cones, low pass filters, an effect slot with the standard
// reverb). It has no device of its own: whoever has one calls Mix (the Godot side's audio
// stream, or a test). Everything here may be called from any thread.
#pragma once

#include "AudioBackend.h"

#include <array>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace ie {

struct MixerVoice;

// OpenAL's standard reverb (AL_EFFECT_REVERB), approximated: early reflections and a four
// line feedback delay network, with the same parameters
class MixerReverb {
public:
	void Configure(const MapReverbProperties& props, float rate);
	bool Active() const { return active; }
	float DecayDistance() const { return decayDistance; }
	// adds the wet signal of n mono samples to interleaved stereo
	void Process(const float* in, float* out, size_t n);

private:
	struct Line {
		std::vector<float> data;
		size_t pos = 0;
		float gain = 0.0f, gainHF = 0.0f, low = 0.0f;
	};
	struct AllPass {
		std::vector<float> data;
		size_t pos = 0;
	};
	bool active = false;
	float inputGain = 0.0f, inputHF = 1.0f, inputLow = 0.0f, lowCoeff = 1.0f;
	float earlyGain = 0.0f, lateGain = 0.0f, diffusion = 0.0f, decayDistance = 1.0f;
	std::vector<float> delay;
	size_t delayPos = 0;
	std::array<size_t, 4> earlyTaps {};
	size_t lateTap = 0;
	std::array<Line, 4> lines;
	std::array<AllPass, 2> diffusers;
};

class AudioMixer : public AudioBackend, public std::enable_shared_from_this<AudioMixer> {
public:
	bool Init() override { return true; }
	bool HasOcclusionFeature() override { return true; }
	Holder<SoundSourceHandle> CreatePlaybackSource(const AudioPlaybackConfig& config, bool priority = false) override;
	Holder<SoundStreamSourceHandle> CreateStreamable(const AudioPlaybackConfig& config, size_t minQueueSize = STREAM_QUEUE_MIN_SIZE) override;
	Holder<SoundBufferHandle> LoadSound(ResourceHolder<SoundMgr> resource, const AudioPlaybackConfig& config) override;
	const AudioPoint& GetListenerPosition() const override { return listener; }
	void SetListenerPosition(const AudioPoint& p) override;
	void SetReverbProperties(const MapReverbProperties& props) override;
	StreamMode GetStreamMode() const override { return StreamMode::POLLING; }

	// fills n interleaved stereo frames
	void Mix(float* out, size_t n, float rate);

	// for tests and the viewer's report
	struct Status {
		size_t playing = 0; // voices sounding
		size_t started = 0; // sounds started since the beginning
		float peak = 0.0f; // the loudest sample since the last call
	};
	Status TakeStatus();

	std::mutex mutex; // guards the voices; their handles take it too
	size_t started = 0;
	void Tell(const MixerVoice& v, SoundEvent::Kind kind); // the mutex is held
	void Halt(MixerVoice& v); // before a playing voice is cut short; the mutex is held

private:
	void MixVoice(MixerVoice& v, float* out, size_t n, float rate);

	AudioPoint listener;
	std::vector<std::weak_ptr<MixerVoice>> voices;
	MixerReverb reverb;
	MapReverbProperties reverbProps { EFX_REVERB_GENERIC, true };
	float reverbRate = 0.0f;
	std::vector<float> wet;
	float limiter = 1.0f;
	std::array<float, 2> tail { 0.0f, 0.0f }; // fades what a stopped sound ended on, so it does not click
	float peak = 0.0f;
	size_t lastPlaying = 0;
};

} // namespace ie
