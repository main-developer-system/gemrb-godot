// SPDX-FileCopyrightText: 2025 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "MVEPlayer.h"

#include "Interface.h"
#include "mve.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <thread>

namespace ie {

static constexpr uint8_t MVE_SIGNATURE_LEN = 26;
// This should be at least enough fit 1s at 16b/22k, as some movies have that much prebuffering
// and be a power of 2, to avoid crackling for unknown reasons
static constexpr size_t MIN_QUEUE_SIZE = 65536;

// tainted alloc size limits (~10x what was seen in data)
constexpr size_t MAX_BACKBUFSIZE = 12'300'000;
constexpr DataStream::strret_t MAX_PALETTENUMBYTES = 8000;
constexpr uint32_t MAX_AUDIOBUFFERSIZE = 900'000;
constexpr uint16_t MAX_SEGMENTSIZE = 65'000;

MVEPlayer::MVEPlayer()
{
	audioPlayer = core->GetAudioDrv()->CreateStreamable(core->GetAudioSettings().ConfigPresetMovie(), MIN_QUEUE_SIZE);
	if (audioPlayer) audioPlayer->SetLabel("(movie)");

	palette.SetColor(1, ColorBlack);
	// subtitle color
	palette.SetColor(255, Color { 50, 50, 50, 255 });
}

bool MVEPlayer::Import(DataStream* stream)
{
	std::array<char, MVE_SIGNATURE_LEN> signatureBuffer;
	if (!stream->Read(signatureBuffer.data(), MVE_SIGNATURE_LEN)) {
		return false;
	}

	// GemRB has the last two bytes the other way round, unnoticed: its comparison ends at the first zero
	if (std::memcmp(signatureBuffer.data(), "Interplay MVE File\x1A\x0\x1A\x0\x0\x1\x33\x11", MVE_SIGNATURE_LEN) != 0) {
		return false;
	}

	endAfterNextFrame = false;

	// Assumed to cover A/V setup. A movie without sound has its first picture in the second
	// chunk, which GemRB loses: it decodes the next one before it shows anything.
	if (ProcessChunk() != FrameResult::OK) return false;
	const auto second = ProcessChunk();
	firstDecoded = second == FrameResult::END_OF_FRAME;
	return second != FrameResult::ERROR;
}

bool MVEPlayer::DecodeFrame(VideoBuffer& videoBuffer)
{
	auto result = FrameResult::OK;
	if (framePos == 0 && !firstDecoded) {
		result = ProcessChunksForFrame();
	}

	if (result == FrameResult::ERROR) {
		return false;
	}

	if (framePos == 0) nextFrame = get_current_time();
	CopyFrame(videoBuffer);
	if (endAfterNextFrame) {
		return false;
	}

	framePos++;

	result = ProcessChunksForFrame();
	if (result == FrameResult::ERROR) {
		return false;
	} else if (result == FrameResult::END_OF_MOVIE) {
		endAfterNextFrame = true;
	}

	Wait();

	return true;
}

void MVEPlayer::Wait()
{
	if (!paced) return;
	const auto now = get_current_time();
	nextFrame += duration;
	if (nextFrame < now - duration * 4) nextFrame = now; // far behind (a stall): go on from here
	if (nextFrame > now) std::this_thread::sleep_for(nextFrame - now);
}

MVEPlayer::FrameResult MVEPlayer::InitializeAudio(uint8_t version)
{
	if (Skip(2) != 0) {
		return FrameResult::ERROR;
	}

	std::array<uint8_t, 8> buffer;
	if (Read(buffer.data(), 8) < 8) {
		return FrameResult::ERROR;
	}

	uint16_t flags = GST_READ_UINT16_LE(buffer.data());
	/* bit 0: 0 = mono, 1 = stereo */
	audioFormat.channels = (flags & MVE_AUDIO_STEREO) + 1;
	/* bit 1: 0 = 8 bit, 1 = 16 bit */
	audioFormat.bits = (((flags & MVE_AUDIO_16BIT) >> 1) + 1) * 8;
	audioFormat.sampleRate = GST_READ_UINT16_LE(buffer.data() + 2);
	/* bit 2: 0 = uncompressed, 1 = compressed */
	audioCompressed = ((version > 0) && (flags & MVE_AUDIO_COMPRESSED));
	/* the docs say min_buffer_len is 16-bit for version 0, all other code just assumes 32-bit.. */
	auto audioBufferSize = GST_READ_UINT32_LE(buffer.data() + 4);
	if (audioBufferSize > MAX_AUDIOBUFFERSIZE) {
		return FrameResult::ERROR;
	}

	if (audioBufferSize > audioLoadBuffer.size()) {
		audioLoadBuffer.resize(audioBufferSize);
		audioDecompressedBuffer.resize(audioCompressed ? audioBufferSize : 0);
	}

	return FrameResult::OK;
}

MVEPlayer::FrameResult MVEPlayer::InitializeVideo(uint8_t version)
{
	std::array<uint8_t, 8> buffer;
	if (Read(buffer.data(), 8) < 8) {
		return FrameResult::ERROR;
	}

	uint16_t format = 0;
	if (version > 1) {
		format = GST_READ_UINT16_LE(buffer.data() + 6);
	}
	movieFormat = format > 0 ? Video::BufferFormat::RGB555 : Video::BufferFormat::RGBPAL8;

	gstData.width = GST_READ_UINT16_LE(buffer.data()) << 3;
	gstData.height = GST_READ_UINT16_LE(buffer.data() + 2) << 3;

	size_t backBufSize = 2 * gstData.width * gstData.height * (format > 0 ? 2 : 1);
	if (backBufSize > MAX_BACKBUFSIZE) {
		return FrameResult::ERROR;
	}
	if (videoBackBuffer.size() < backBufSize) {
		videoBackBuffer.resize(backBufSize);
	}
	std::fill(videoBackBuffer.begin(), videoBackBuffer.end(), 0);

	gstData.back_buf1 = reinterpret_cast<guint16*>(videoBackBuffer.data());
	gstData.back_buf2 = reinterpret_cast<guint16*>(videoBackBuffer.data() + backBufSize / 2);
	gstData.max_block_offset = (gstData.height - 7) * gstData.width - 8;

	return FrameResult::OK;
}

void MVEPlayer::CopyFrame(VideoBuffer& videoBuffer)
{
	auto s = videoBuffer.Size();
	int dX = (s.w - gstData.width) / 2;
	int dY = (s.h - gstData.height) / 2;

	videoBuffer.CopyPixels(
		Region { dX, dY, gstData.width, gstData.height },
		gstData.back_buf1,
		nullptr,
		&palette);
}

MVEPlayer::FrameResult MVEPlayer::ProcessChunksForFrame()
{
	auto result = FrameResult::OK;

	do {
		result = ProcessChunk();
	} while (result == FrameResult::OK);

	return result;
}

MVEPlayer::FrameResult MVEPlayer::ProcessChunk()
{
	std::array<uint8_t, 4> buffer;
	if (Read(buffer.data(), 4) < 4) {
		return FrameResult::ERROR;
	}

	auto lastResult = FrameResult::OK;
	uint16_t chunkSize = GST_READ_UINT16_LE(buffer.data());
	uint16_t offset = 0;

	while (offset < chunkSize) {
		if (Read(buffer.data(), 4) < 4) {
			return FrameResult::ERROR;
		}

		uint16_t segmentSize = GST_READ_UINT16_LE(buffer.data());
		uint8_t segmentType = buffer[2];
		uint8_t segmentVersion = buffer[3];
		if (segmentSize > MAX_SEGMENTSIZE) {
			return FrameResult::ERROR;
		}

		lastResult = ProcessSegment(segmentSize, segmentType, segmentVersion);
		if (lastResult != FrameResult::OK) {
			break;
		}

		offset += 4 + segmentSize;
	}

	return lastResult;
}

MVEPlayer::FrameResult MVEPlayer::ProcessSegment(uint16_t size, uint8_t type, uint8_t version)
{
	switch (type) {
		case MVE_OC_CREATE_TIMER:
			return UpdateFrameDuration();
		case MVE_OC_AUDIO_BUFFERS:
			return InitializeAudio(version);
		case MVE_OC_VIDEO_BUFFERS:
			return InitializeVideo(version);
		case MVE_OC_AUDIO_DATA:
		case MVE_OC_AUDIO_SILENCE:
			return QueueAudio(type == MVE_OC_AUDIO_SILENCE, size);
		case MVE_OC_VIDEO_MODE:
			return UpdateVideoMode();
		case MVE_OC_PALETTE:
			return UpdatePalette();
		case MVE_OC_CODE_MAP:
			return UpdateCodeMap(size);
		case MVE_OC_VIDEO_DATA:
			return RenderFrame(size);
		case MVE_OC_END_OF_STREAM:
			Skip(size);
			return FrameResult::END_OF_MOVIE;
		case MVE_OC_PLAY_VIDEO:
			Skip(size);
			return FrameResult::END_OF_FRAME;
		case 0x13:
		case 0x14:
		case 0x15:
		case MVE_OC_END_OF_CHUNK:
		case MVE_OC_PALETTE_COMPRESSED:
		case MVE_OC_PLAY_AUDIO:
			/* ignore */
			Skip(size);
			break;
		default:
			Skip(size);
			Log(LogLevel::Warning, "MVEPlayer", "Skipping unknown segment type {:#x}", type);
	}

	return FrameResult::OK;
}

MVEPlayer::FrameResult MVEPlayer::UpdateFrameDuration()
{
	std::array<uint8_t, 6> buffer;
	if (Read(buffer.data(), 6) < 6) {
		return FrameResult::ERROR;
	}

	/* new frame every (timerRate * timerSubdiv) microseconds */
	uint32_t timerRate = GST_READ_UINT32_LE(buffer.data());
	uint16_t timerSubdiv = GST_READ_UINT16_LE(buffer.data() + 4);

	duration = microseconds { timerRate * timerSubdiv };

	return FrameResult::OK;
}

MVEPlayer::FrameResult MVEPlayer::UpdateVideoMode()
{
	std::array<uint8_t, 6> buffer;
	if (Read(buffer.data(), 6) < 6) {
		return FrameResult::ERROR;
	}

	movieSize.w = GST_READ_UINT16_LE(buffer.data());
	movieSize.h = GST_READ_UINT16_LE(buffer.data() + 2);

	return FrameResult::OK;
}

MVEPlayer::FrameResult MVEPlayer::UpdatePalette()
{
	std::array<uint8_t, 4> buffer;
	if (Read(buffer.data(), 4) < 4) {
		return FrameResult::ERROR;
	}

	uint16_t startIdx = GST_READ_UINT16_LE(buffer.data());
	uint16_t numEntries = GST_READ_UINT16_LE(buffer.data() + 2);
	strret_t paletteNumBytes = numEntries * 3;
	if (paletteNumBytes > MAX_PALETTENUMBYTES) {
		return FrameResult::ERROR;
	}
	if (startIdx + numEntries > 255) {
		return FrameResult::ERROR;
	}

	std::vector<unsigned char> paletteData;
	paletteData.resize(paletteNumBytes);

	if (Read(paletteData.data(), paletteNumBytes) < paletteNumBytes) {
		return FrameResult::ERROR;
	}

	Palette::Colors palBuffer;
	for (unsigned int i = startIdx, j = 0; i < startIdx + numEntries; i++, j += 3) {
		palBuffer[i].r = paletteData[j] << 2;
		palBuffer[i].g = paletteData[j + 1] << 2;
		palBuffer[i].b = paletteData[j + 2] << 2;
		palBuffer[i].a = 0xff;
	}

	palette.CopyColors(startIdx, palBuffer.cbegin() + startIdx, palBuffer.cbegin() + startIdx + numEntries);

	return FrameResult::OK;
}

MVEPlayer::FrameResult MVEPlayer::QueueAudio(bool silence, uint16_t size)
{
	std::array<uint8_t, 6> buffer;
	if (Read(buffer.data(), 6) < 6) {
		return FrameResult::ERROR;
	}

	uint16_t streamMask = GST_READ_UINT16_LE(buffer.data() + 2);
	uint16_t audioSize = GST_READ_UINT16_LE(buffer.data() + 4);

	auto dataSize = size - 6;
	if (!audioPlayer) {
		Skip(dataSize);
		return FrameResult::OK;
	}

	if (!(streamMask & MVE_DEFAULT_AUDIO_STREAM)) {
		Skip(dataSize);
		return FrameResult::OK;
	}

	// GemRB trusts these sizes
	if (audioSize > audioLoadBuffer.size() || dataSize < 0 || (!silence && size_t(dataSize) > audioLoadBuffer.size())) {
		return FrameResult::ERROR;
	}

	const char* readBuffer = reinterpret_cast<const char*>(audioLoadBuffer.data());
	if (silence) {
		std::fill(audioLoadBuffer.begin(), audioLoadBuffer.begin() + audioSize, 0);
	} else {
		if (audioCompressed) {
			if (Read(audioLoadBuffer.data(), dataSize) < dataSize) {
				return FrameResult::ERROR;
			}

			readBuffer = reinterpret_cast<const char*>(audioDecompressedBuffer.data());
			ipaudio_uncompress(
				reinterpret_cast<short int*>(audioDecompressedBuffer.data()),
				audioSize,
				reinterpret_cast<unsigned char*>(audioLoadBuffer.data()),
				audioFormat.channels);
		} else {
			if (Read(audioLoadBuffer.data(), audioSize) < audioSize) {
				return FrameResult::ERROR;
			}
		}
	}

	// Queue now, reduce underrun risk
	audioPlayer->Feed(audioFormat, readBuffer, audioSize);

	return FrameResult::OK;
}

MVEPlayer::FrameResult MVEPlayer::UpdateCodeMap(uint16_t size)
{
	codeMap.resize(size);
	if (Read(codeMap.data(), size) < size) {
		return FrameResult::ERROR;
	}

	gstData.code_map = reinterpret_cast<guint8*>(codeMap.data());

	return FrameResult::OK;
}

MVEPlayer::FrameResult MVEPlayer::RenderFrame(uint16_t size)
{
	if (Skip(12) != 0) {
		return FrameResult::ERROR;
	}

	std::array<uint8_t, 2> flagBytes;
	if (Read(flagBytes.data(), flagBytes.size()) != static_cast<strret_t>(flagBytes.size())) {
		return FrameResult::ERROR;
	}

	// MVE flags are stored little endian, independent of host byte order.
	uint16_t flags = GST_READ_UINT16_LE(flagBytes.data());

	size -= 14;
	if (flags & MVE_VIDEO_DELTA_FRAME) {
		guint16* temp = gstData.back_buf1;
		gstData.back_buf1 = gstData.back_buf2;
		gstData.back_buf2 = temp;
	}

	if (videoLoadBuffer.size() < size) {
		videoLoadBuffer.resize(size);
	}

	if (Read(videoLoadBuffer.data(), size) != size) {
		return FrameResult::ERROR;
	}

	if (movieFormat == Video::BufferFormat::RGB555) {
		ipvideo_decode_frame16(&gstData, videoLoadBuffer.data(), size);
	} else {
		ipvideo_decode_frame8(&gstData, videoLoadBuffer.data(), size);
	}

	return FrameResult::OK;
}

}
