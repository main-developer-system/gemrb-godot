// SPDX-License-Identifier: GPL-2.0-or-later
// The bug recorder: keeps the last half minute of the game in memory (small pictures, every
// frame's time, input, the game's own sound output, each sound's start and end, the log) and
// writes it to a folder when the player presses the bug key. Not part of GemRB.
#pragma once

#include "Interface.h"

#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/string.hpp>

#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class Recorder {
public:
	static Recorder& Get();

	void Start(); // starts recording; does nothing the second time
	void Stop();
	bool Running() const { return running; }

	void Note(const char* kind, std::string text); // any thread
	void Heard(const float* interleaved, size_t frames, float rate); // the audio thread
	// before each frame, during movies too. `state` is a line about the game, now and then
	void Frame(const godot::RID& picture, godot::Vector2i size);
	// writes everything to a new folder in `dir`, on the recorder's own thread; its name
	std::string Save(const std::string& dir, const std::string& state, const godot::Ref<godot::Image>& now);
	bool Saving() const { return saving; }

	static constexpr ie::tick_t KEEP_MS = 30000;
	static constexpr ie::tick_t PICTURE_MS = 66; // one for each of the game's 15 updates a second
	static constexpr size_t KEEP_FOLDERS = 20;

private:
	struct Line {
		ie::tick_t at;
		std::string kind, text;
		std::vector<void*> callers;
	};
	struct Picture {
		ie::tick_t at;
		std::vector<uint8_t> jpg;
	};
	struct FrameTime {
		ie::tick_t at;
		float ms, own; // since the last frame, and the recorder's own share
	};
	struct Job {
		ie::tick_t at = 0;
		godot::Ref<godot::Image> image; // to compress; or, without one, a folder to write:
		std::string folder, state;
		godot::Ref<godot::Image> now;
		std::deque<Line> lines;
		std::deque<FrameTime> frames;
		std::vector<int16_t> sound;
		int rate = 0;
	};

	void Add(Line line);
	void Work();
	void Write(Job& job);
	static void DeleteOld(const std::string& dir);

	std::atomic<bool> running { false }, saving { false }, quit { false };
	std::mutex mutex; // lines, pictures and jobs
	std::condition_variable wake;
	std::thread worker;
	std::deque<Line> lines;
	std::deque<Picture> pictures;
	std::deque<Job> jobs;
	std::deque<FrameTime> frames; // the main thread only

	std::vector<int16_t> ring; // stereo; written by the audio thread only
	std::atomic<uint64_t> written { 0 };
	std::atomic<int> soundRate { 0 };

	godot::RID viewport, canvas, item;
	ie::tick_t lastPicture = 0;
	int64_t lastFrame = 0;
	int reading = 0; // frames until the small picture is ready
	ie::tick_t readingAt = 0;
};
