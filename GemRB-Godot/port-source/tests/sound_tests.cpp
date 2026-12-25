// SPDX-License-Identifier: GPL-2.0-or-later
// Sound without a device: every sound file of the game is decoded, the mixer is asked for
// samples and its levels, sides, queues and echo are measured, and a playlist is played.
// usage: sound_tests <game> <gemrb data> [dump folder: writes WAVs to compare or hear]
#include "../src/core/Ambient.h"
#include "../src/core/AudioMixer.h"
#include "../src/core/GameData.h"
#include "../src/core/Interface.h"
#include "../src/core/Log.h"
#include "../src/core/ResourceManager.h"
#include "../src/core/SClassID.h"
#include "../src/core/Tables.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>

using namespace ie;

static int failures = 0;
static void Check(bool ok, const std::string& what)
{
	std::printf("  %-74s %s\n", what.c_str(), ok ? "ok" : "FAILED");
	if (!ok) ++failures;
}

static void WriteWav(const std::string& path, const std::vector<int16_t>& s, uint16_t channels, uint32_t rate)
{
	std::ofstream f(path, std::ios::binary);
	const uint32_t bytes = uint32_t(s.size() * 2);
	const auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<const char*>(&v), 4); };
	const auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<const char*>(&v), 2); };
	f.write("RIFF", 4); u32(36 + bytes); f.write("WAVEfmt ", 8); u32(16);
	u16(1); u16(channels); u32(rate); u32(rate * channels * 2); u16(uint16_t(channels * 2)); u16(16);
	f.write("data", 4); u32(bytes);
	f.write(reinterpret_cast<const char*>(s.data()), bytes);
}

static std::vector<int16_t> To16(const std::vector<float>& s)
{
	std::vector<int16_t> out;
	for (float x : s) out.push_back(int16_t(std::lround(x * 32767.0f)));
	return out;
}

// a tone as a sound resource
class Tone : public SoundMgr {
public:
	Tone(float hz, float seconds, float level, uint8_t ch = 1)
	{
		channels = ch;
		sampleRate = 22050;
		for (size_t i = 0; i < size_t(seconds * 22050); ++i) {
			for (int c = 0; c < ch; ++c) data.push_back(short(32767.0f * level * std::sin(2.0f * float(M_PI) * hz * float(i) / 22050.0f)));
		}
		samples = data.size();
	}
	size_t read_samples(short* memory, size_t cnt) override
	{
		cnt = std::min(cnt, data.size() - at);
		std::copy_n(data.begin() + ptrdiff_t(at), cnt, memory);
		at += cnt;
		return cnt;
	}
	size_t ReadSamplesIntoChannels(char*, char*, size_t) override { return 0; }

protected:
	bool Import(DataStream*) override { return true; }

private:
	std::vector<short> data;
	size_t at = 0;
};

constexpr float RATE = 44100.0f;

static std::vector<float> Render(AudioMixer& m, float seconds)
{
	std::vector<float> out;
	for (size_t left = size_t(seconds * RATE); left;) {
		const size_t n = std::min<size_t>(left, 512);
		std::vector<float> block(n * 2);
		m.Mix(block.data(), n, RATE);
		out.insert(out.end(), block.begin(), block.end());
		left -= n;
	}
	return out;
}

static float Rms(const std::vector<float>& s, int side, size_t from = 0)
{
	double sum = 0;
	size_t n = 0;
	for (size_t i = from * 2 + size_t(side); i < s.size(); i += 2, ++n) sum += double(s[i]) * s[i];
	return n ? float(std::sqrt(sum / double(n))) : 0.0f;
}

static bool Near(float a, float b, float tolerance = 0.03f) { return std::abs(a - b) <= tolerance * std::max(std::abs(b), 0.001f); }

static void MixerTests()
{
	std::printf("mixer\n");
	auto m = std::make_shared<AudioMixer>();
	m->SetListenerPosition({ 1000, 1000, 0 });
	const float toneRms = 0.5f / float(M_SQRT2);
	const auto play = [&](const AudioPlaybackConfig& c, float seconds = 1.0f, float hz = 440.0f, uint8_t ch = 1) {
		auto src = m->CreatePlaybackSource(c);
		src->Enqueue(m->LoadSound(std::make_shared<Tone>(hz, seconds, 0.5f, ch), c));
		return src;
	};
	AudioPlaybackConfig flat;
	{
		auto s = play(flat, 0.5f);
		auto a = Render(*m, 0.25f);
		// a centred mono sound: full gain, the listener's 1.25, shared by two sides
		Check(Near(Rms(a, 0), toneRms * 1.25f * float(M_SQRT1_2)) && Near(Rms(a, 1), Rms(a, 0)), "a sound without a place comes from the middle at its own level");
		Check(!s->HasFinishedPlaying(), "it is playing at half its length");
		Render(*m, 0.3f);
		Check(s->HasFinishedPlaying(), "it has finished after its length");
		Check(Rms(Render(*m, 0.1f), 0) == 0.0f, "silence follows");
		flat.channelVolume = 50;
		flat.masterVolume = 50;
		auto q = play(flat);
		auto b = Render(*m, 0.25f);
		Check(Near(Rms(b, 0), Rms(a, 0) * 0.25f), "half channel volume and half master volume make a quarter");
		q->SetVolume(100);
		Render(*m, 0.05f);
		Check(Near(Rms(Render(*m, 0.1f), 0), Rms(a, 0) * 0.5f), "SetVolume replaces the master volume");
		flat = {};
	}
	{
		auto s = play(flat, 0.5f, 440.0f, 2);
		Check(Near(Rms(Render(*m, 0.25f), 0), toneRms * 1.25f), "stereo music keeps its level on both sides");
	}
	AudioPlaybackConfig at;
	at.spatial = true;
	at.muteDistance = 1000;
	const auto level = [&](int x, int y, bool occluded = false, float hz = 440.0f) {
		at.position = { x, y, 0 };
		auto s = play(at, 1.0f, hz);
		s->SetOccluded(occluded);
		auto r = Render(*m, 0.25f);
		s->Stop();
		Render(*m, 0.1f);
		return std::pair { Rms(r, 0), Rms(r, 1) };
	};
	const auto near = level(1000, 1000), mid = level(1000, 1500), far = level(1000, 1900), gone = level(1000, 2100);
	const auto total = [](std::pair<float, float> p) { return std::hypot(p.first, p.second); };
	const auto expected = [&](float d) { return toneRms * 1.25f * (1.0f - (std::hypot(d, 200.0f) - 10.0f) / 990.0f); };
	Check(Near(total(near), expected(0)) && Near(total(mid), expected(500)) && Near(total(far), expected(900)), "level falls in a line with distance, as OpenAL's linear model");
	Check(total(gone) < 1e-4f, "silent beyond the mute distance");
	const auto left = level(700, 1000), right = level(1300, 1000);
	Check(left.first > 2 * left.second && right.second > 2 * right.first, "a sound on the left is louder on the left, and the other way round");
	Check(Near(left.first, right.second), "both sides mirror each other");
	const auto dullLow = level(1000, 1000, true, 200.0f), clearLow = level(1000, 1000, false, 200.0f);
	const auto dullHigh = level(1000, 1000, true, 9000.0f), clearHigh = level(1000, 1000, false, 9000.0f);
	Check(Near(total(dullLow) / total(clearLow), 0.9f, 0.05f), "hidden in the fog, low notes keep 90%");
	Check(total(dullHigh) / total(clearHigh) < 0.6f, "hidden in the fog, high notes are muffled");
	{
		at.position = { 1000, 1000, 0 };
		at.directional = true;
		at.cone = 120;
		at.position = { 1000, 1300, 0 };
		at.direction = { 0.0f, -1.0f, 0.0f };
		auto s = play(at);
		const float facing = Rms(Render(*m, 0.2f), 0);
		s->Stop();
		at.direction = { 0.0f, 1.0f, 0.0f };
		s = play(at);
		const float away = Rms(Render(*m, 0.2f), 0);
		Check(away < facing * 0.6f, "a voice turned away is quieter");
		at.directional = false;
	}
	{
		Render(*m, 0.2f);
		auto s = play(flat, 0.5f);
		s->SetPitch(200);
		Render(*m, 0.3f);
		Check(s->HasFinishedPlaying(), "double pitch takes half the time");
		AudioPlaybackConfig loop;
		loop.loop = true;
		s = play(loop, 0.1f);
		Render(*m, 1.0f);
		Check(!s->HasFinishedPlaying(), "a looping sound goes on");
		s->StopLooping();
		Render(*m, 0.15f);
		Check(s->HasFinishedPlaying(), "and ends once looping is turned off");
	}
	{
		auto src = m->CreatePlaybackSource(flat);
		src->Enqueue(m->LoadSound(std::make_shared<Tone>(440.0f, 0.2f, 0.5f), flat));
		src->Enqueue(m->LoadSound(std::make_shared<Tone>(440.0f, 0.2f, 0.5f), flat));
		auto r = Render(*m, 0.39f);
		float jump = 0.0f;
		for (size_t i = 2; i < r.size(); i += 2) jump = std::max(jump, std::abs(r[i] - r[i - 2]));
		Check(!src->HasFinishedPlaying() && jump < 0.05f, "two queued sounds join without a gap or a click");
		src->Stop();
		r = Render(*m, 0.05f);
		jump = 0.0f;
		for (size_t i = 2; i < r.size(); i += 2) jump = std::max(jump, std::abs(r[i] - r[i - 2]));
		Check(src->HasFinishedPlaying() && jump < 0.05f && std::abs(r[r.size() - 2]) < 1e-3f, "a stopped sound fades out instead of clicking");
	}
	{
		std::vector<Holder<SoundSourceHandle>> many;
		for (int i = 0; i < 40; ++i) many.push_back(play(flat, 2.0f));
		auto r = Render(*m, 0.5f);
		float top = 0.0f;
		size_t flatTops = 0;
		for (float x : r) {
			top = std::max(top, std::abs(x));
			flatTops += std::abs(x) >= 1.0f;
		}
		Check(top <= 1.0f && flatTops < r.size() / 100, "forty loud sounds at once are turned down, not clipped");
		for (auto& s : many) s->Stop();
		Render(*m, 1.0f);
		for (int i = 0; i < 64; ++i) many.push_back(play(flat, 2.0f));
		for (auto& s : many) s->SetVolume(1);
		const auto t0 = std::chrono::steady_clock::now();
		Render(*m, 1.0f);
		const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
		std::printf("  64 sounds cost %.1f ms per second of sound (%.1f%% of one core)\n", ms, ms / 10.0);
		Check(ms < 200.0, "64 sounds at once stay under a fifth of a core");
	}
	{
		Render(*m, 0.5f);
		AudioPlaybackConfig wet;
		wet.efx = true;
		const auto after = [&] {
			auto s = play(wet, 0.2f);
			Render(*m, 0.25f);
			const float echo = Rms(Render(*m, 0.25f), 0);
			const float end = Rms(Render(*m, 12.0f), 0, size_t(11.0f * RATE));
			return std::pair { echo, end };
		};
		const auto dry = after();
		MapReverbProperties hall { EFX_REVERB_GENERIC, false };
		m->SetReverbProperties(hall);
		const auto ring = after();
		Check(dry.first == 0.0f && ring.first > 1e-3f, "an echo rings on where the area has one");
		Check(ring.second < 1e-4f, "and dies away");
		hall.reverbDisabled = true;
		m->SetReverbProperties(hall);
	}
}

static void Decode(const std::string& name, const std::shared_ptr<SoundMgr>& s, size_t& count, double& seconds, std::vector<std::string>& bad, const std::string& dump)
{
	std::vector<int16_t> data(s->GetNumSamples());
	const size_t got = s->read_samples(data.data(), data.size());
	++count;
	seconds += double(s->GetLengthMs()) / 1000.0;
	int top = 0;
	for (int16_t x : data) top = std::max(top, std::abs(int(x)));
	if (got && got == data.size() && !top) std::printf("  %s is all silence\n", name.c_str()); // spc1: a pause in a playlist
	// the demo's cader09 says in its own header that it holds no samples, and GemRB believes it
	if (data.empty() && strcasecmp(name.c_str(), "cader09") == 0) return;
	if (got != data.size() || !got) bad.push_back(std::format("{} ({} of {} samples, peak {})", name, got, data.size(), top));
	if (!dump.empty()) WriteWav(dump + "/" + name + ".wav", data, s->GetChannels(), s->GetSampleRate());
}

int main(int argc, char** argv)
{
	if (argc < 3) return 2;
	const std::string dump = argc > 3 ? argv[3] : "";
	SetLogLevel(LogLevel::Error);
	ResourceConfig cfg;
	cfg.gamePath = argv[1];
	cfg.gemrbDataPath = argv[2];
	ResourceManager rm;
	if (!rm.Init(cfg)) return 1;
	GameData gd(rm, cfg.gemrbDataPath, cfg.gameType);
	auto mixer = std::make_shared<AudioMixer>();
	core->AudioDriver = mixer;
	core->config.GamePath = cfg.gamePath;
	core->Init(gd);
	struct Stop {
		~Stop() { core->Shutdown(); }
	} stop;

	MixerTests();

	std::printf("files\n");
	size_t count = 0;
	double seconds = 0;
	std::vector<std::string> bad;
	for (const auto& e : std::filesystem::recursive_directory_iterator(cfg.gamePath + "/music")) {
		std::string path = e.path().string();
		if (!e.is_regular_file() || strcasecmp(e.path().extension().c_str(), ".acm") != 0) continue;
		auto s = OpenSoundFile(path.substr(0, path.size() - 4));
		if (s) Decode(e.path().stem().string(), s, count, seconds, bad, dump);
		else bad.push_back(path + " (not opened)");
	}
	std::printf("  %zu music files, %.0f s\n", count, seconds);
	Check(count > 0 && bad.empty(), "every music file decodes whole");
	for (const auto& b : bad) std::printf("    %s\n", b.c_str());
	bad.clear();
	count = 0;
	seconds = 0;
	std::vector<ResRef> names;
	for (const auto& [k, locator] : rm.Key()->Resources()) {
		if (k.type == IE_WAV_CLASS_ID) names.push_back(k.ref);
	}
	for (const auto& e : std::filesystem::recursive_directory_iterator(cfg.gamePath + "/sounds")) {
		if (strcasecmp(e.path().extension().c_str(), ".wav") == 0) names.emplace_back(e.path().stem().string());
	}
	for (const ResRef& r : names) {
		auto s = gd.GetResourceHolder<SoundMgr>(r, true);
		if (s) Decode(r.Str(), s, count, seconds, bad, dump);
		else bad.push_back(r.Str() + " (not opened)");
	}
	std::printf("  %zu sounds, %.0f s\n", count, seconds);
	Check(count > 0 && bad.empty(), "every sound of the game decodes whole");
	for (size_t i = 0; i < std::min<size_t>(bad.size(), 20); ++i) std::printf("    %s\n", bad[i].c_str());
	if (bad.size() > 20) std::printf("    and %zu more\n", bad.size() - 20);

	std::printf("game\n");
	{
		auto& play = core->GetAudioPlayback();
		auto h = play.PlayDefaultSound(0, SFXChannel::GUI);
		Check(h && h->IsPlaying() && h->GetLengthMs() > 0, "an interface sound plays and knows its length");
		Check(!play.Play("nosuchso", AudioPreset::ScreenAction, SFXChannel::GUI), "a missing sound is nothing, not an error");
		Render(*mixer, 8.0f);
	}
	{
		const auto& music = core->GetMusicMgr();
		Check(music->SwitchPlayList(ieVariable("Theme.mus"), true) == 0 && music->IsPlaying(), "the theme's playlist opens");
		// the game at 60 frames a second, with a second lost to loading now and then
		std::vector<float> song;
		size_t silent = 0;
		for (int frame = 0; frame < 60 * 90; ++frame) {
			core->UpdateAudio();
			auto r = Render(*mixer, frame % 900 == 600 ? 1.0f : 1.0f / 60.0f);
			if (frame > 60 && mixer->TakeStatus().playing == 0) ++silent;
			song.insert(song.end(), r.begin(), r.end());
		}
		Check(silent == 0, "it plays for a minute and a half without a hole, through stalls of a second");
		Check(Rms(song, 0) > 0.01f, "and is heard");
		if (!dump.empty()) WriteWav(dump + "/_theme_mixed.wav", To16(song), 2, 44100);
		music->SwitchPlayList(ieVariable("BD1.mus"), false);
		int wait = 0;
		for (; wait < 60 * 120 && !music->IsCurrentPlayList(ieVariable("BD1.mus")); ++wait) {
			core->UpdateAudio();
			Render(*mixer, 1.0f / 60.0f);
		}
		std::printf("  the battle song took over after %.1f s\n", wait / 60.0);
		Check(music->IsPlaying() && music->IsCurrentPlayList(ieVariable("BD1.mus")), "a soft switch ends one song and starts the next");
		music->HardEnd();
		Render(*mixer, 0.1f);
		Check(mixer->TakeStatus().playing == 0 && !music->IsPlaying(), "a hard end is silent at once");
	}
	std::printf(failures ? "%d FAILED\n" : "all sound tests passed\n", failures);
	return failures ? 1 : 0;
}
