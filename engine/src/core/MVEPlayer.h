// SPDX-FileCopyrightText: 2025 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef MVEPLAY_H
#define MVEPLAY_H

#include "MoviePlayer.h"
#include "gstmvedemux.h"

#include "AudioBackend.h"
#include "Palette.h"

namespace ie {

class MVEPlayer : public MoviePlayer {
public:
	using strret_t = DataStream::strret_t;
	MVEPlayer();

	// skipped: what is already queued of its sound goes too (GemRB plays it out over the game)
	void Stop() override
	{
		if (!endAfterNextFrame && audioPlayer) audioPlayer->Stop();
		MoviePlayer::Stop();
	}

protected:
	bool Import(DataStream* stream) override;
	bool DecodeFrame(VideoBuffer&) override;

	bool paced = true; // the tests decode without waiting
	microseconds duration = microseconds { 0 };
	AudioBufferFormat audioFormat;

private:
	enum class FrameResult { OK,
				 END_OF_FRAME,
				 END_OF_MOVIE,
				 ERROR };

	bool endAfterNextFrame = false;
	bool firstDecoded = false;

	strret_t Read(void* dest, size_t count) { return str->Read(dest, count) ? strret_t(count) : -1; }
	int Skip(size_t count) { return str->Skip(count) ? 0 : -1; }

	Holder<SoundStreamSourceHandle> audioPlayer;
	bool audioCompressed = false;
	std::vector<char> audioLoadBuffer;
	std::vector<char> audioDecompressedBuffer;

	Palette palette;

	std::vector<unsigned char> videoLoadBuffer;
	GstMveDemuxStream gstData {};
	std::vector<char> codeMap;
	std::vector<char> videoBackBuffer;

	void CopyFrame(VideoBuffer&);
	FrameResult InitializeAudio(uint8_t);
	FrameResult InitializeVideo(uint8_t);
	FrameResult ProcessChunk();
	FrameResult ProcessChunksForFrame();
	FrameResult ProcessSegment(uint16_t, uint8_t, uint8_t);
	FrameResult QueueAudio(bool, uint16_t);
	FrameResult RenderFrame(uint16_t);
	FrameResult UpdateCodeMap(uint16_t);
	FrameResult UpdateFrameDuration();
	FrameResult UpdatePalette();
	FrameResult UpdateVideoMode();

	// when the next picture is due; GemRB waits for the rest of each picture's time instead,
	// which leaves out the time showing it takes (up to a screen refresh in Godot)
	microseconds nextFrame = microseconds { 0 };
	void Wait();
};

}

#endif
