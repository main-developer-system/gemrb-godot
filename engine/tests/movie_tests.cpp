// SPDX-License-Identifier: GPL-2.0-or-later
// Movies without a screen: every movie of the game is decoded to its end, and its pictures
// and sound are counted. usage: movie_tests <game> <gemrb data> [dump folder: writes the raw
// RGB pictures (NAME.rgb) and 16 bit samples (NAME.pcm) to compare with another decoder]
#include "../src/core/GameData.h"
#include "../src/core/Interface.h"
#include "../src/core/Log.h"
#include "../src/core/MVEPlayer.h"
#include "../src/core/NullSound.h"
#include "../src/core/ResourceManager.h"
#include "../src/core/SClassID.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <fstream>

using namespace ie;

static int failures = 0;
static void Check(bool ok, const std::string& what)
{
	std::printf("  %-74s %s\n", what.c_str(), ok ? "ok" : "FAILED");
	if (!ok) ++failures;
}

static std::string samples;
class KeepStream : public NullSoundStreamSourceHandle {
	bool Feed(const AudioBufferFormat&, const char* data, size_t size) override
	{
		samples.append(data, size);
		return true;
	}
};
class KeepSound : public NullSound {
	Holder<SoundStreamSourceHandle> CreateStreamable(const AudioPlaybackConfig&, size_t) override { return std::make_shared<KeepStream>(); }
};

class KeepBuffer : public VideoBuffer {
public:
	explicit KeepBuffer(const Region& r)
		: VideoBuffer(r) {}
	void Clear(const Region&) override {}
	// 8 bit pictures come with their Palette, the others are RGB555; kept as RGB
	void CopyPixels(const Region& dest, const void* px, const int* pitch, ...) override
	{
		const Palette* palette = nullptr;
		if (paletted) {
			va_list args;
			va_start(args, pitch);
			palette = va_arg(args, const Palette*);
			va_end(args);
		}
		dims = dest.size;
		pixels.clear();
		for (size_t i = 0; i < size_t(dest.w) * size_t(dest.h); ++i) {
			if (palette) {
				const Color c = (*palette)[static_cast<const uint8_t*>(px)[i]];
				for (uint8_t v : { c.r, c.g, c.b }) pixels.push_back(char(v));
			} else {
				const uint16_t p = static_cast<const uint16_t*>(px)[i];
				for (int s : { 10, 5, 0 }) pixels.push_back(char((p >> s & 31) << 3));
			}
		}
	}
	bool paletted = false;
	bool RenderOnDisplay(void*) const override { return false; }
	std::string pixels;
	::ie::Size dims;
};

class Player : public MVEPlayer {
public:
	Player() { paced = false; }
	bool Next(VideoBuffer& b) { return DecodeFrame(b); }
	double Seconds() const { return double(framePos) * double(duration.count()) / 1e6; }
	Video::BufferFormat Format() const { return movieFormat; }
	const AudioBufferFormat& Sound() const { return audioFormat; }
};

int main(int argc, char** argv)
{
	if (argc < 3) return 2;
	const std::string dump = argc > 3 ? argv[3] : "";
	ResourceConfig cfg;
	cfg.gamePath = argv[1];
	cfg.gemrbDataPath = argv[2];
	ResourceManager rm;
	if (!rm.Init(cfg)) return 1;
	GameData gd(rm, cfg.gemrbDataPath, cfg.gameType);
	core->AudioDriver = std::make_shared<KeepSound>();
	core->config.GamePath = cfg.gamePath;
	core->Init(gd);
	struct Stop {
		~Stop() { core->Shutdown(); }
	} stop;
	SetLogLevel(LogLevel::Error);
	int found = 0;
	for (const char* name : { "BG2INTRO", "BLKISLE", "BWDRAGON", "RESTDUNG", "RESTINN", "RESTCAMP", "DEATHAND" }) {
		auto stream = rm.Get(ResRef(name), IE_MVE_CLASS_ID);
		if (!stream) continue;
		++found;
		samples.clear();
		Player player;
		const bool open = player.Open(std::move(stream));
		Check(open, std::string(name) + " opens");
		if (!open) continue;
		KeepBuffer buf(Region(Point(), player.Dimensions()));
		buf.paletted = player.Format() == Video::BufferFormat::RGBPAL8;
		std::ofstream out;
		if (!dump.empty()) out.open(dump + "/" + name + ".rgb", std::ios::binary);
		int pictures = 0;
		bool more = true;
		while (more) {
			more = player.Next(buf);
			++pictures;
			if (out.is_open()) out.write(buf.pixels.data(), std::streamsize(buf.pixels.size()));
		}
		const auto& snd = player.Sound();
		const double heard = snd.sampleRate ? double(samples.size()) / (snd.sampleRate * snd.channels * snd.bits / 8.0) : 0;
		std::printf("  %s %dx%d, %s, %d pictures in %.2f s, sound %.2f s (%d Hz, %d ch, %d bit)\n", name, buf.dims.w, buf.dims.h, buf.paletted ? "256 colors" : "16 bit", pictures, player.Seconds(), heard, snd.sampleRate, snd.channels, snd.bits);
		Check(pictures > 10, "it has pictures");
		if (heard > 0) Check(std::abs(heard - player.Seconds()) < 1.5, "its sound is as long as its pictures"); // the logos and two of the rests are silent
		if (!dump.empty()) std::ofstream(dump + "/" + name + ".pcm", std::ios::binary).write(samples.data(), std::streamsize(samples.size()));
	}
	Check(found > 0, "the game has movies");
	std::printf(failures ? "%d FAILED\n" : "all movie tests passed\n", failures);
	return failures ? 1 : 0;
}
