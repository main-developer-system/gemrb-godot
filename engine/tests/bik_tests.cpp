// SPDX-License-Identifier: GPL-2.0-or-later
// BIK movies against another decoder. usage: bik_tests MOVIE PICTURES.yuv [SOUND.pcm]
// (yuv420p and 16 bit samples as ffmpeg writes them; tools/bik_check.sh makes them all)
#include "../src/core/GameData.h"
#include "../src/core/Interface.h"
#include "../src/core/Log.h"
#include "../src/core/NullSound.h"
#include "../src/core/ResourceManager.h"
#include "../src/core/bik/BIKPlayer.h"
#include "../src/core/bik/YUV.h"

#include <cstdarg>
#include <cstdio>
#include <fstream>
#include <iterator>

using namespace ie;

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
	void CopyPixels(const Region& dest, const void* y, const int* pitch, ...) override
	{
		va_list args;
		va_start(args, pitch);
		const char* v = va_arg(args, const char*);
		const int vp = *va_arg(args, const int*);
		const char* u = va_arg(args, const char*);
		const int up = *va_arg(args, const int*);
		va_end(args);
		for (int i = 0; i < dest.h; ++i) out.append(static_cast<const char*>(y) + i * *pitch, size_t(dest.w));
		for (int i = 0; i < (dest.h + 1) / 2; ++i) out.append(u + i * up, size_t(dest.w + 1) / 2);
		for (int i = 0; i < (dest.h + 1) / 2; ++i) out.append(v + i * vp, size_t(dest.w + 1) / 2);
	}
	bool RenderOnDisplay(void*) const override { return false; }
	std::string out;
};

class Player : public BIKPlayer {
public:
	Player() { paced = false; }
	bool Next(VideoBuffer& b) { return DecodeFrame(b); }
};

static std::string File(const char* name)
{
	std::ifstream in(name, std::ios::binary);
	return { std::istreambuf_iterator<char>(in), {} };
}

int main(int argc, char** argv)
{
	if (argc < 3) return 2;
	ResourceConfig cfg; // no game: only the settings, for the movies' volume
	ResourceManager rm;
	GameData gd(rm, cfg.gemrbDataPath, cfg.gameType);
	core->gamedata = &gd;
	SetLogLevel(LogLevel::Fatal);
	core->AudioDriver = std::make_shared<KeepSound>();
	const std::string want = File(argv[2]);
	Player player;
	if (!player.Open(DataStream::OpenFile(argv[1]))) return std::puts("cannot be opened: FAILED"), 1;
	KeepBuffer buf(Region(Point(), player.Dimensions()));
	int pictures = 0;
	while (player.Next(buf)) ++pictures;
	const bool same = !want.empty() && buf.out == want;
	std::printf("  %dx%d, %d pictures, %zu of %zu bytes: %s\n", player.Dimensions().w, player.Dimensions().h, pictures, buf.out.size(), want.size(), same ? "the same" : "FAILED");
	if (!same) {
		size_t i = 0;
		while (i < buf.out.size() && i < want.size() && buf.out[i] == want[i]) ++i;
		std::printf("  first difference at byte %zu\n", i);
	}
	bool heard = true;
	if (argc > 3) {
		const std::string pcm = File(argv[3]);
		const auto* a = reinterpret_cast<const int16_t*>(samples.data());
		const auto* b = reinterpret_cast<const int16_t*>(pcm.data());
		const size_t n = std::min(samples.size(), pcm.size()) / 2;
		int worst = 0, peak = 0;
		for (size_t i = 0; i < n; ++i) {
			worst = std::max(worst, std::abs(a[i] - b[i]));
			peak = std::max(peak, std::abs(int(b[i])));
		}
		heard = n > 0 && samples.size() == pcm.size() && worst <= 2;
		std::printf("  sound: %zu and %zu samples, loudest %d, largest difference %d: %s\n", samples.size() / 2, pcm.size() / 2, peak, worst, heard ? "ok" : "FAILED");
	}
	return same && heard ? 0 : 1;
}
