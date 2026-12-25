// SPDX-FileCopyrightText: 2025 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef H_AUDIO_BACKEND
#define H_AUDIO_BACKEND

#include <functional>
#include <string>
#include "Holder.h"
#include "MapReverb.h"
#include "PlaybackConfig.h"
#include "Plugin.h"
#include "SoundMgr.h"

namespace ie {

// for SDL, and per channel; don't increase too much since it will make the volume slider delay
static constexpr size_t STREAM_QUEUE_MIN_SIZE = 16384;

struct AudioBufferFormat {
	uint8_t bits = 0;
	uint8_t channels = 0;
	uint16_t sampleRate = 0;

	size_t GetNumBytesForMs(uint32_t ms) const
	{
		return (sampleRate * channels * (bits / 8) * ms) / 1000;
	}

	bool operator==(const AudioBufferFormat& other) const
	{
		return bits == other.bits && channels == other.channels && sampleRate == other.sampleRate;
	}
};

class SoundBufferHandle {
public:
	virtual ~SoundBufferHandle() = default;

	virtual bool Disposable() = 0;
};

// Not in GemRB: what the mixer tells the bug recorder about each sound. Called with the mixer
// locked, from the game's or the audio thread, so whoever listens must be quick.
struct SoundEvent {
	enum class Kind { Started, Ended, Cut };
	Kind kind = Kind::Started;
	unsigned voice = 0;
	std::string name;
	float volume = 0.0f; // 0 to 1, before distance
	bool spatial = false, loop = false, occluded = false;
	AudioPoint position, listener;
};
inline std::function<void(const SoundEvent&)> soundWatcher;

class SoundSourceHandle {
public:
	virtual ~SoundSourceHandle() = default;

	virtual bool operator==(const SoundSourceHandle&) = 0;

	virtual bool Enqueue(Holder<SoundBufferHandle> buffer) = 0;
	virtual const AudioPoint& GetPosition() const = 0;
	virtual bool HasFinishedPlaying() const = 0;
	virtual bool IsSpatial() const = 0;
	virtual void Reconfigure(const AudioPlaybackConfig& config) = 0;
	virtual void Stop() = 0;
	virtual void StopLooping() = 0;
	virtual void SetOccluded(bool) = 0;
	virtual void SetPitch(int pitch) = 0;
	virtual void SetPosition(const AudioPoint&) = 0;
	virtual void SetVolume(int volume) = 0;
	virtual void SetLabel(const std::string&) {} // the sound's name, for soundWatcher
};

class SoundStreamSourceHandle {
public:
	virtual ~SoundStreamSourceHandle() = default;

	virtual bool Feed(const AudioBufferFormat& format, const char* memory, size_t size) = 0;
	virtual bool HasProcessed() = 0;
	virtual void Pause() = 0;
	virtual void Reclaim() { /* for SDLAudio */ }
	virtual void Resume() = 0;
	virtual void Stop() = 0;

	virtual void SetVolume(int volume) = 0;
	virtual void SetLabel(const std::string&) {} // the sound's name, for soundWatcher
};

class AudioBackend : public Plugin {
public:
	enum class StreamMode { POLLING,
				WAITING };

	virtual bool Init() = 0;

	virtual bool HasOcclusionFeature() { return false; }
	virtual Holder<SoundSourceHandle> CreatePlaybackSource(const AudioPlaybackConfig& config, bool priority = false) = 0;
	virtual Holder<SoundStreamSourceHandle> CreateStreamable(
		const AudioPlaybackConfig& config,
		size_t minQueueSize = STREAM_QUEUE_MIN_SIZE) = 0;
	virtual Holder<SoundBufferHandle> LoadSound(ResourceHolder<SoundMgr> resource, const AudioPlaybackConfig& config) = 0;

	virtual const AudioPoint& GetListenerPosition() const = 0;
	virtual void SetListenerPosition(const AudioPoint&) = 0;
	virtual void SetReverbProperties(const MapReverbProperties&) { /* Goodie feature per backend */ };

	virtual StreamMode GetStreamMode() const = 0;
};

}

#endif
