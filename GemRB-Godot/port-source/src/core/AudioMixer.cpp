// SPDX-License-Identifier: GPL-2.0-or-later
#include "AudioMixer.h"

#include "Log.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <deque>

namespace ie {

struct SoundData {
	std::vector<int16_t> samples; // interleaved
	unsigned channels = 1;
	unsigned rate = 22050;
	size_t frames = 0;
};
using SoundPtr = std::shared_ptr<const SoundData>;

// an OpenAL source: a queue of buffers and its state
struct MixerVoice {
	enum class State { Initial, Playing, Paused, Stopped };
	State state = State::Initial;
	std::deque<SoundPtr> queue;
	size_t current = 0; // the buffer of the queue that is playing
	double pos = 0.0; // the frame in it
	bool stream = false;

	bool loop = false;
	bool spatial = false;
	bool efx = false;
	bool directional = false;
	bool occluded = false;
	float gain = 1.0f;
	float pitch = 1.0f;
	float maxDistance = 1.0f;
	float coneInner = 360.0f;
	std::array<float, 3> direction { 0.0f, 0.0f, 0.0f };
	AudioPoint position;
	std::string label = "?";
	unsigned number = 0; // of this start, for soundWatcher

	// what the last block ended with, so changes of volume and place do not click
	bool fresh = true;
	float left = 0.0f, right = 0.0f, send = 0.0f;
	std::array<std::array<float, 2>, 2> shelf {}; // the high shelf's memory, for each channel
	std::array<float, 2> before { 0.0f, 0.0f }; // the last frame of the buffer that just ended
	std::array<float, 2> last { 0.0f, 0.0f }; // the last output frame

	void Clear()
	{
		queue.clear();
		current = 0;
		pos = 0.0;
	}

	void Start()
	{
		if (state != State::Playing) {
			fresh = true;
			last = { 0.0f, 0.0f };
		}
		state = State::Playing;
	}

	// a sample of the queue as one line: before the first frame and after the last it is
	// the neighbouring buffer's, or silence
	float At(unsigned channel, ptrdiff_t frame) const
	{
		const SoundData* s = queue[current].get();
		if (frame < 0) return before[std::min(channel, 1u)];
		if (frame < ptrdiff_t(s->frames)) return Get(s, channel, frame);
		frame -= ptrdiff_t(s->frames);
		size_t next = current + 1;
		if (next >= queue.size()) {
			if (!loop) return 0.0f;
			next = 0;
		}
		s = queue[next].get();
		return frame < ptrdiff_t(s->frames) ? Get(s, channel, frame) : 0.0f;
	}

	static float Get(const SoundData* s, unsigned channel, ptrdiff_t frame)
	{
		if (!s->frames) return 0.0f;
		return float(s->samples[size_t(frame) * s->channels + std::min(channel, s->channels - 1)]) / 32768.0f;
	}
};

namespace {

constexpr float FILTER_REFERENCE = 5000.0f; // AL's HFReference
constexpr float REFERENCE_DISTANCE = 10.0f;
constexpr float LISTENER_HEIGHT = 200.0f;
constexpr float LISTENER_GAIN = 1.25f;
constexpr float SPEED_OF_SOUND = 343.3f;
// the music loop fills a stream from the main loop: three seconds of its 125 ms chunks stay
// queued (GemRB: one, filled by a thread), so loading an area does not starve it
constexpr size_t STREAM_TARGET = 24;

// OpenAL Soft's gain for high frequencies: a high shelf of slope 1 around 5 kHz
struct HighShelf {
	float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;

	HighShelf(float gain, float rate)
	{
		if (gain > 0.999f) return;
		gain = std::max(gain, 0.001f);
		const float A = std::sqrt(gain);
		const float w = 2.0f * float(M_PI) * std::min(FILTER_REFERENCE / rate, 0.49f);
		const float cw = std::cos(w), alpha = std::sin(w) * float(M_SQRT1_2) * 2.0f * std::sqrt(A);
		const float a0 = (A + 1.0f) - (A - 1.0f) * cw + alpha;
		b0 = A * ((A + 1.0f) + (A - 1.0f) * cw + alpha) / a0;
		b1 = -2.0f * A * ((A - 1.0f) + (A + 1.0f) * cw) / a0;
		b2 = A * ((A + 1.0f) + (A - 1.0f) * cw - alpha) / a0;
		a1 = 2.0f * ((A - 1.0f) - (A + 1.0f) * cw) / a0;
		a2 = ((A + 1.0f) - (A - 1.0f) * cw - alpha) / a0;
	}

	float Run(std::array<float, 2>& z, float x) const
	{
		const float y = b0 * x + z[0];
		z[0] = b1 * x - a1 * y + z[1];
		z[1] = b2 * x - a2 * y;
		return y;
	}
};

float LowCoeff(float rate)
{
	return 1.0f - std::exp(-2.0f * float(M_PI) * FILTER_REFERENCE / rate);
}

class MixerBuffer final : public SoundBufferHandle {
public:
	explicit MixerBuffer(SoundPtr data) : data(std::move(data)) {}
	bool Disposable() override { return data.use_count() == 1; }
	SoundPtr data;
};

void Configure(MixerVoice& v, const AudioPlaybackConfig& config)
{
	v.loop = config.loop;
	v.spatial = config.spatial;
	v.efx = config.efx;
	v.gain = 0.0001f * float(config.channelVolume * config.masterVolume);
	v.maxDistance = config.muteDistance;
	v.position = config.position;
	v.directional = config.directional;
	v.direction = config.direction;
	v.coneInner = float(config.cone);
}

class MixerSource final : public SoundSourceHandle {
public:
	MixerSource(std::shared_ptr<AudioMixer> mixer, std::shared_ptr<MixerVoice> voice, const AudioPlaybackConfig& config)
		: mixer(std::move(mixer)), voice(std::move(voice))
	{
		MixerSource::Reconfigure(config);
	}
	~MixerSource() override
	{
		std::lock_guard<std::mutex> l(mixer->mutex);
		mixer->Halt(*voice);
		voice.reset();
	}

	bool operator==(const SoundSourceHandle& other) override
	{
		auto* o = dynamic_cast<const MixerSource*>(&other);
		return o && o->voice == voice;
	}
	bool Enqueue(Holder<SoundBufferHandle> buffer) override
	{
		auto b = std::dynamic_pointer_cast<MixerBuffer>(buffer);
		if (!b || !b->data->frames) return false;
		std::lock_guard<std::mutex> l(mixer->mutex);
		// a source that has ended starts over with the new buffer alone. GemRB's OpenAL
		// backend leaves the played ones queued, so they would be heard again; its SDL
		// backend plays the new one
		if (voice->state == MixerVoice::State::Stopped) voice->Clear();
		voice->queue.push_back(b->data);
		voice->Start();
		voice->number = unsigned(++mixer->started);
		mixer->Tell(*voice, SoundEvent::Kind::Started);
		return true;
	}
	const AudioPoint& GetPosition() const override { return position; }
	bool HasFinishedPlaying() const override
	{
		std::lock_guard<std::mutex> l(mixer->mutex);
		return voice->state == MixerVoice::State::Stopped;
	}
	bool IsSpatial() const override { return spatial; }
	void Reconfigure(const AudioPlaybackConfig& config) override
	{
		channelVolume = config.channelVolume;
		position = config.position;
		spatial = config.spatial;
		std::lock_guard<std::mutex> l(mixer->mutex);
		Configure(*voice, config);
	}
	void Stop() override
	{
		std::lock_guard<std::mutex> l(mixer->mutex);
		mixer->Halt(*voice);
		voice->Clear();
		if (voice->state != MixerVoice::State::Initial) voice->state = MixerVoice::State::Stopped;
	}
	void StopLooping() override
	{
		std::lock_guard<std::mutex> l(mixer->mutex);
		voice->loop = false;
	}
	void SetOccluded(bool state) override
	{
		std::lock_guard<std::mutex> l(mixer->mutex);
		voice->occluded = state;
	}
	void SetPitch(int pitch) override
	{
		std::lock_guard<std::mutex> l(mixer->mutex);
		voice->pitch = std::max(0.01f, 0.01f * float(pitch));
	}
	void SetPosition(const AudioPoint& p) override
	{
		position = p;
		std::lock_guard<std::mutex> l(mixer->mutex);
		voice->position = p;
	}
	void SetLabel(const std::string& name) override
	{
		std::lock_guard<std::mutex> l(mixer->mutex);
		voice->label = name;
	}
	void SetVolume(int volume) override
	{
		std::lock_guard<std::mutex> l(mixer->mutex);
		voice->gain = 0.0001f * float(volume * channelVolume);
	}

private:
	std::shared_ptr<AudioMixer> mixer;
	std::shared_ptr<MixerVoice> voice;
	int channelVolume = 100;
	AudioPoint position;
	bool spatial = false;
};

class MixerStream final : public SoundStreamSourceHandle {
public:
	MixerStream(std::shared_ptr<AudioMixer> mixer, std::shared_ptr<MixerVoice> voice, const AudioPlaybackConfig& config)
		: mixer(std::move(mixer)), voice(std::move(voice)), channelVolume(config.channelVolume)
	{
		std::lock_guard<std::mutex> l(this->mixer->mutex);
		Configure(*this->voice, config);
		this->voice->stream = true;
	}
	~MixerStream() override
	{
		std::lock_guard<std::mutex> l(mixer->mutex);
		mixer->Halt(*voice);
		voice.reset();
	}
	bool Feed(const AudioBufferFormat& format, const char* memory, size_t size) override
	{
		if (!format.channels || !format.sampleRate || (format.bits != 16 && format.bits != 8)) return false;
		auto data = std::make_shared<SoundData>();
		data->channels = format.channels;
		data->rate = format.sampleRate;
		const size_t count = size / (format.bits / 8);
		data->samples.resize(count);
		if (format.bits == 16) {
			std::memcpy(data->samples.data(), memory, count * 2);
		} else { // AL's 8 bit format is unsigned
			for (size_t i = 0; i < count; ++i) data->samples[i] = int16_t((int(uint8_t(memory[i])) - 128) * 256);
		}
		data->frames = count / format.channels;
		if (!data->frames) return false;
		std::lock_guard<std::mutex> l(mixer->mutex);
		if (voice->state == MixerVoice::State::Stopped) voice->Clear();
		voice->queue.push_back(std::move(data));
		const bool starts = voice->state != MixerVoice::State::Playing;
		voice->Start();
		if (starts) mixer->Tell(*voice, SoundEvent::Kind::Started);
		return true;
	}
	bool HasProcessed() override
	{
		std::lock_guard<std::mutex> l(mixer->mutex);
		return voice->queue.size() < STREAM_TARGET;
	}
	void Pause() override
	{
		std::lock_guard<std::mutex> l(mixer->mutex);
		mixer->Halt(*voice);
		if (voice->state == MixerVoice::State::Playing) voice->state = MixerVoice::State::Paused;
	}
	void Resume() override
	{
		std::lock_guard<std::mutex> l(mixer->mutex);
		if (!voice->queue.empty()) voice->Start();
	}
	void Stop() override
	{
		std::lock_guard<std::mutex> l(mixer->mutex);
		mixer->Halt(*voice);
		voice->Clear();
		voice->state = MixerVoice::State::Stopped;
	}
	void SetLabel(const std::string& name) override
	{
		std::lock_guard<std::mutex> l(mixer->mutex);
		voice->label = name;
	}
	void SetVolume(int volume) override
	{
		std::lock_guard<std::mutex> l(mixer->mutex);
		voice->gain = 0.0001f * float(volume * channelVolume);
	}

private:
	std::shared_ptr<AudioMixer> mixer;
	std::shared_ptr<MixerVoice> voice;
	int channelVolume = 100;
};

} // namespace

Holder<SoundSourceHandle> AudioMixer::CreatePlaybackSource(const AudioPlaybackConfig& config, bool)
{
	auto voice = std::make_shared<MixerVoice>();
	{
		std::lock_guard<std::mutex> l(mutex);
		voices.push_back(voice);
	}
	return std::make_shared<MixerSource>(shared_from_this(), std::move(voice), config);
}

Holder<SoundStreamSourceHandle> AudioMixer::CreateStreamable(const AudioPlaybackConfig& config, size_t)
{
	auto voice = std::make_shared<MixerVoice>();
	{
		std::lock_guard<std::mutex> l(mutex);
		voices.push_back(voice);
	}
	return std::make_shared<MixerStream>(shared_from_this(), std::move(voice), config);
}

Holder<SoundBufferHandle> AudioMixer::LoadSound(ResourceHolder<SoundMgr> resource, const AudioPlaybackConfig&)
{
	const unsigned channels = resource->GetChannels();
	if (channels < 1 || channels > 2 || !resource->GetSampleRate()) return {};
	auto data = std::make_shared<SoundData>();
	data->channels = channels;
	data->rate = resource->GetSampleRate();
	data->samples.resize(resource->GetNumSamples());
	data->samples.resize(resource->read_samples(data->samples.data(), data->samples.size()));
	data->frames = data->samples.size() / channels;
	return std::make_shared<MixerBuffer>(std::move(data));
}

void AudioMixer::SetListenerPosition(const AudioPoint& p)
{
	std::lock_guard<std::mutex> l(mutex);
	listener = p;
}

void AudioMixer::SetReverbProperties(const MapReverbProperties& props)
{
	std::lock_guard<std::mutex> l(mutex);
	reverbProps = props;
	if (std::getenv("GEMRB_SOUND_DEBUG")) Log(LogLevel::Message, "Reverb", "{}", props.reverbDisabled ? std::string("none") : std::format("decay {} s, gain {}", props.reverbData.flDecayTime, props.reverbData.flGain));
	reverbRate = 0.0f; // Mix sets it up for its rate
}

AudioMixer::Status AudioMixer::TakeStatus()
{
	std::lock_guard<std::mutex> l(mutex);
	Status s { lastPlaying, started, peak };
	peak = 0.0f;
	return s;
}

void AudioMixer::Tell(const MixerVoice& v, SoundEvent::Kind kind)
{
	if (!soundWatcher) return;
	soundWatcher({ kind, v.number, v.label, v.gain, v.spatial, v.loop, v.occluded, v.position, listener });
}

void AudioMixer::Halt(MixerVoice& v)
{
	if (v.state != MixerVoice::State::Playing) return;
	Tell(v, SoundEvent::Kind::Cut);
	tail[0] += v.last[0];
	tail[1] += v.last[1];
	v.last = { 0.0f, 0.0f };
}

void AudioMixer::MixVoice(MixerVoice& v, float* out, size_t n, float rate)
{
	// OpenAL's gains for this source: the source's own, its cone, its distance
	float gain = v.gain;
	float hf = 1.0f;
	float send = 0.0f;
	float pan = 0.0f;
	if (v.spatial) {
		const float dx = float(v.position.x - listener.x);
		const float dy = float(v.position.y - listener.y);
		const float dz = float(v.position.z) - LISTENER_HEIGHT;
		const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
		pan = dist > 0.0f ? dx / dist : 0.0f;
		if (v.directional) {
			const float len = std::sqrt(v.direction[0] * v.direction[0] + v.direction[1] * v.direction[1] + v.direction[2] * v.direction[2]);
			if (len > 0.0f && dist > 0.0f) {
				const float c = -(dx * v.direction[0] + dy * v.direction[1] + dz * v.direction[2]) / (len * dist);
				const float angle = 2.0f * std::acos(std::clamp(c, -1.0f, 1.0f)) * 180.0f / float(M_PI);
				// the outer cone: 360 degrees, a quarter of the volume, half of the highs
				if (angle > v.coneInner && v.coneInner < 360.0f) {
					const float t = std::min(1.0f, (angle - v.coneInner) / (360.0f - v.coneInner));
					gain *= 1.0f + t * (0.25f - 1.0f);
					hf *= 1.0f + t * (0.5f - 1.0f);
				}
			}
		}
		const float d = std::clamp(dist, REFERENCE_DISTANCE, std::max(REFERENCE_DISTANCE, v.maxDistance)) - REFERENCE_DISTANCE;
		if (v.efx && reverb.Active()) send = std::min(gain, 1.0f) * std::pow(0.001f, d / reverb.DecayDistance());
		if (v.efx) hf *= std::pow(0.994f, 0.1f * d); // AL_AIR_ABSORPTION_FACTOR
		if (v.maxDistance > REFERENCE_DISTANCE) gain *= std::max(0.0f, 1.0f - d / (v.maxDistance - REFERENCE_DISTANCE));
	} else if (v.efx && reverb.Active()) {
		send = std::min(gain, 1.0f);
	}
	gain = std::min(gain, 1.0f) * LISTENER_GAIN; // AL_MAX_GAIN
	send *= LISTENER_GAIN;
	if (v.occluded) {
		gain *= 0.9f;
		hf *= 0.4f;
	}
	const float angle = (pan + 1.0f) * float(M_PI) * 0.25f;
	const float left = gain * std::cos(angle);
	const float right = gain * std::sin(angle);
	if (v.fresh) {
		v.left = left;
		v.right = right;
		v.send = send;
		v.shelf = {};
		v.before = { 0.0f, 0.0f };
		v.fresh = false;
	}
	const float step = 1.0f / float(n);
	const float dLeft = (left - v.left) * step, dRight = (right - v.right) * step;
	const float dSend = (send - v.send) * step;
	const HighShelf shelf(hf, rate);

	for (size_t i = 0; i < n; ++i) {
		const SoundData& s = *v.queue[v.current];
		const ptrdiff_t frame = ptrdiff_t(v.pos);
		const float t = float(v.pos - double(frame));
		float x[2];
		for (unsigned c = 0; c < s.channels; ++c) {
			const float y0 = v.At(c, frame - 1), y1 = v.At(c, frame), y2 = v.At(c, frame + 1), y3 = v.At(c, frame + 2);
			const float a = 0.5f * (3.0f * (y1 - y2) + y3 - y0);
			const float b = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
			x[c] = shelf.Run(v.shelf[c], ((a * t + b) * t + 0.5f * (y2 - y0)) * t + y1);
		}
		v.left += dLeft;
		v.right += dRight;
		v.send += dSend;
		float mono;
		if (s.channels == 1) {
			mono = x[0];
		} else {
			mono = x[0] + x[1]; // GemRB plays a spatial stereo sound as two sources at one place
		}
		if (s.channels == 2 && !v.spatial) {
			// a stereo sound keeps its sides; the pan of a centred mono one is sqrt(1/2)
			v.last = { x[0] * v.left * float(M_SQRT2), x[1] * v.right * float(M_SQRT2) };
		} else {
			v.last = { mono * v.left, mono * v.right };
		}
		out[2 * i] += v.last[0];
		out[2 * i + 1] += v.last[1];
		if (v.send > 0.0f) wet[i] += mono * v.send;

		v.pos += double(s.rate) * double(v.pitch) / double(rate);
		while (v.pos >= double(v.queue[v.current]->frames)) {
			const SoundData* ended = v.queue[v.current].get();
			v.pos -= double(ended->frames);
			v.before = { MixerVoice::Get(ended, 0, ptrdiff_t(ended->frames) - 1), MixerVoice::Get(ended, 1, ptrdiff_t(ended->frames) - 1) };
			if (v.stream) {
				v.queue.pop_front();
				if (!v.queue.empty()) continue;
			} else if (++v.current < v.queue.size()) {
				continue;
			} else if (v.loop) {
				v.current = 0;
				continue;
			}
			v.Clear();
			v.state = MixerVoice::State::Stopped;
			Tell(v, SoundEvent::Kind::Ended);
			return;
		}
	}
	v.left = left;
	v.right = right;
	v.send = send;
}

void AudioMixer::Mix(float* out, size_t n, float rate)
{
	std::fill(out, out + 2 * n, 0.0f);
	if (!n || rate <= 0.0f) return;
	std::lock_guard<std::mutex> l(mutex);
	if (reverbRate != rate) {
		reverb.Configure(reverbProps, rate);
		reverbRate = rate;
	}
	wet.assign(n, 0.0f);
	lastPlaying = 0;
	for (size_t i = 0; i < voices.size();) {
		auto v = voices[i].lock();
		if (!v) {
			voices[i] = voices.back();
			voices.pop_back();
			continue;
		}
		++i;
		if (v->state != MixerVoice::State::Playing || v->queue.empty()) continue;
		++lastPlaying;
		MixVoice(*v, out, n, rate);
	}
	if (reverb.Active()) reverb.Process(wet.data(), out, n);
	const float fade = std::exp(-1.0f / (0.004f * rate));
	for (size_t i = 0; i < n && std::abs(tail[0]) + std::abs(tail[1]) > 1e-5f; ++i) {
		for (size_t c = 0; c < 2; ++c) {
			tail[c] *= fade;
			out[2 * i + c] += tail[c];
		}
	}

	// OpenAL Soft's output limiter: loud moments are turned down, not clipped
	float top = 0.0f;
	for (size_t i = 0; i < 2 * n; ++i) top = std::max(top, std::abs(out[i]));
	const float from = limiter;
	float to = std::min(1.0f, limiter + float(n) / rate * 2.0f); // recovers in half a second
	if (top * to > 1.0f) to = 1.0f / top;
	limiter = to;
	for (size_t i = 0; i < n; ++i) {
		const float g = from + (to - from) * std::min(1.0f, float(i + 1) / std::max(1.0f, float(n) * 0.25f));
		for (size_t c = 0; c < 2; ++c) {
			out[2 * i + c] = std::clamp(out[2 * i + c] * g, -1.0f, 1.0f);
			peak = std::max(peak, std::abs(out[2 * i + c]));
		}
	}
}

void MixerReverb::Configure(const MapReverbProperties& props, float rate)
{
	const auto& p = props.reverbData;
	active = !props.reverbDisabled;
	if (!active) return;
	const auto frames = [rate](float seconds) { return size_t(std::max(1.0f, seconds * rate)); };
	inputGain = p.flGain;
	inputHF = p.flGainHF;
	lowCoeff = LowCoeff(rate);
	decayDistance = std::max(1.0f, p.flDecayTime * SPEED_OF_SOUND);
	diffusion = 0.6f * p.flDiffusion;
	delay.assign(frames(p.flReflectionsDelay + p.flLateReverbDelay + 0.03f) + 2, 0.0f);
	delayPos = 0;
	static constexpr std::array<float, 4> earlyTimes { 0.0f, 0.0043f, 0.0091f, 0.0147f };
	for (size_t i = 0; i < 4; ++i) earlyTaps[i] = frames(p.flReflectionsDelay + earlyTimes[i]);
	lateTap = frames(p.flReflectionsDelay + p.flLateReverbDelay);
	static constexpr std::array<float, 4> lineTimes { 0.0297f, 0.0371f, 0.0411f, 0.0437f };
	const float size = 0.4f + 0.6f * p.flDensity;
	float energy = 0.0f;
	for (size_t i = 0; i < 4; ++i) {
		Line& line = lines[i];
		const float seconds = lineTimes[i] * size;
		line.data.assign(frames(seconds), 0.0f);
		line.pos = 0;
		line.low = 0.0f;
		line.gain = std::pow(10.0f, -3.0f * seconds / p.flDecayTime);
		line.gainHF = std::min(line.gain, std::pow(10.0f, -3.0f * seconds / std::max(0.05f, p.flDecayTime * p.flDecayHFRatio)));
		energy += line.gain * line.gain * 0.25f;
	}
	static constexpr std::array<float, 2> diffuserTimes { 0.0051f, 0.0017f };
	for (size_t i = 0; i < 2; ++i) {
		diffusers[i].data.assign(frames(diffuserTimes[i]), 0.0f);
		diffusers[i].pos = 0;
	}
	earlyGain = p.flReflectionsGain * 0.5f;
	// the network's own level does not depend on how long it rings
	lateGain = p.flLateReverbGain * std::sqrt(std::max(0.0f, 1.0f - energy)) * float(M_SQRT1_2);
	inputLow = 0.0f;
}

void MixerReverb::Process(const float* in, float* out, size_t n)
{
	const size_t len = delay.size();
	for (size_t i = 0; i < n; ++i) {
		inputLow += lowCoeff * (in[i] - inputLow);
		delay[delayPos] = inputGain * (inputLow + inputHF * (in[i] - inputLow));
		const auto tap = [&](size_t d) { return delay[(delayPos + len - d) % len]; };
		float left = (tap(earlyTaps[0]) + tap(earlyTaps[2])) * earlyGain;
		float right = (tap(earlyTaps[1]) + tap(earlyTaps[3])) * earlyGain;

		float x = tap(lateTap);
		for (AllPass& a : diffusers) {
			const float d = a.data[a.pos];
			const float v = x - diffusion * d;
			a.data[a.pos] = v;
			a.pos = (a.pos + 1) % a.data.size();
			x = d + diffusion * v;
		}
		std::array<float, 4> y;
		float sum = 0.0f;
		for (size_t j = 0; j < 4; ++j) {
			Line& line = lines[j];
			const float d = line.data[line.pos];
			line.low += lowCoeff * (d - line.low);
			y[j] = line.gain * line.low + line.gainHF * (d - line.low);
			sum += y[j];
		}
		for (size_t j = 0; j < 4; ++j) {
			Line& line = lines[j];
			line.data[line.pos] = x * 0.5f + y[j] - 0.5f * sum; // Householder: mixes, keeps the energy
			line.pos = (line.pos + 1) % line.data.size();
		}
		left += (y[0] + y[2]) * lateGain;
		right += (y[1] + y[3]) * lateGain;
		out[2 * i] += left;
		out[2 * i + 1] += right;
		delayPos = (delayPos + 1) % len;
	}
}

} // namespace ie
