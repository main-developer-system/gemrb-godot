// SPDX-License-Identifier: GPL-2.0-or-later
#include "Recorder.h"

#include "AudioBackend.h"

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/time.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>

#if defined(__APPLE__) || defined(__linux__)
	#include <cxxabi.h>
	#include <dlfcn.h>
	#include <execinfo.h>
	#define HAVE_CALLERS 1
#endif

using namespace godot;
namespace fs = std::filesystem;

namespace {

constexpr int SMALL_W = 640; // the pictures' width; the height follows the screen's shape
constexpr float SLOW_FRAME_MS = 40.0f;

int64_t NowUs()
{
	return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// who asked for a sound: the engine's functions above the sound code, nearest first
std::string Callers(const std::vector<void*>& stack)
{
	std::string out;
#ifdef HAVE_CALLERS
	int shown = 0;
	for (void* address : stack) {
		Dl_info info;
		if (!dladdr(address, &info) || !info.dli_sname) continue;
		int status = 0;
		char* full = abi::__cxa_demangle(info.dli_sname, nullptr, nullptr, &status);
		std::string name = status == 0 && full ? full : info.dli_sname;
		std::free(full);
		if (name.find("ie::") == std::string::npos) continue;
		bool plumbing = false;
		for (const char* skip : { "Recorder", "AudioMixer", "MixerSource", "MixerStream", "AudioPlayback", "std::__1::__function", "SoundEvent", "AudioSpatial" }) {
			plumbing = plumbing || name.find(skip) != std::string::npos;
		}
		if (plumbing) continue;
		if (const size_t p = name.find('('); p != std::string::npos && p > 0) name.erase(p);
		if (const size_t p = name.find("ie::"); p == 0) name.erase(0, 4);
		out += (out.empty() ? "" : " < ") + name;
		if (++shown == 5) break;
	}
#endif
	return out;
}

void WriteWav(const std::string& path, const std::vector<int16_t>& samples, int rate)
{
	std::ofstream f(path, std::ios::binary);
	auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<const char*>(&v), 4); };
	auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<const char*>(&v), 2); };
	const uint32_t bytes = uint32_t(samples.size() * 2);
	f.write("RIFF", 4); u32(36 + bytes); f.write("WAVEfmt ", 8);
	u32(16); u16(1); u16(2); u32(uint32_t(rate)); u32(uint32_t(rate) * 4); u16(4); u16(16);
	f.write("data", 4); u32(bytes);
	f.write(reinterpret_cast<const char*>(samples.data()), bytes);
}

} // namespace

Recorder& Recorder::Get()
{
	static Recorder one;
	return one;
}

void Recorder::Start()
{
	if (running) return;
	quit = false;
	worker = std::thread([this] { Work(); });
	running = true;
	ie::soundWatcher = [this](const ie::SoundEvent& e) {
		static const char* const kinds[] = { "start", "end", "cut" };
		Line line { ie::GetMilliseconds(), "sound", std::format("{} #{} {}", kinds[int(e.kind)], e.voice, e.name), {} };
		if (e.kind == ie::SoundEvent::Kind::Started) {
			line.text += std::format(", volume {:.0f}%{}", e.volume * 100.0f, e.loop ? ", looped" : "");
			if (e.spatial) line.text += std::format(", at {}.{}, heard from {}.{}", e.position.x, e.position.y, e.listener.x, e.listener.y);
			if (e.occluded) line.text += ", behind a wall";
#ifdef HAVE_CALLERS
			line.callers.resize(24);
			line.callers.resize(size_t(backtrace(line.callers.data(), int(line.callers.size()))));
#endif
		}
		Add(std::move(line));
	};
}

void Recorder::Stop()
{
	if (!running) return;
	running = false;
	ie::soundWatcher = nullptr;
	{
		std::lock_guard<std::mutex> l(mutex);
		quit = true;
	}
	wake.notify_all();
	if (worker.joinable()) worker.join(); // a report being written is finished first
	lines.clear();
	pictures.clear();
	jobs.clear();
	if (RenderingServer* rs = RenderingServer::get_singleton()) {
		for (RID* r : { &item, &canvas, &viewport }) {
			if (r->is_valid()) rs->free_rid(*r);
			*r = RID();
		}
	}
}

void Recorder::Add(Line line)
{
	std::lock_guard<std::mutex> l(mutex);
	while (!lines.empty() && line.at - std::min(line.at, lines.front().at) > KEEP_MS) lines.pop_front();
	lines.push_back(std::move(line));
}

void Recorder::Note(const char* kind, std::string text)
{
	if (running) Add({ ie::GetMilliseconds(), kind, std::move(text), {} });
}

void Recorder::Heard(const float* in, size_t n, float rate)
{
	if (!running) return;
	const size_t need = size_t(rate) * 2 * KEEP_MS / 1000;
	if (ring.size() != need) { // the first block
		ring.assign(need, 0);
		written = 0;
		soundRate = int(rate);
	}
	uint64_t at = written;
	for (size_t i = 0; i < n * 2; ++i) ring[size_t(at++ % need)] = int16_t(std::clamp(in[i], -1.0f, 1.0f) * 32767.0f);
	written = at;
}

void Recorder::Frame(const RID& picture, Vector2i size)
{
	if (!running) return;
	const int64_t begun = NowUs();
	const ie::tick_t now = ie::GetMilliseconds();
	RenderingServer* rs = RenderingServer::get_singleton();
	if (picture.is_valid() && size.x > 0 && size.y > 0) {
		if (!viewport.is_valid()) {
			viewport = rs->viewport_create();
			rs->viewport_set_disable_3d(viewport, true);
			rs->viewport_set_size(viewport, SMALL_W, SMALL_W * size.y / size.x);
			rs->viewport_set_update_mode(viewport, RenderingServer::VIEWPORT_UPDATE_DISABLED);
			rs->viewport_set_active(viewport, true);
			canvas = rs->canvas_create();
			rs->viewport_attach_canvas(viewport, canvas);
			item = rs->canvas_item_create();
			rs->canvas_item_set_parent(item, canvas);
			rs->canvas_item_set_default_texture_filter(item, RenderingServer::CANVAS_ITEM_TEXTURE_FILTER_LINEAR);
			rs->canvas_item_add_texture_rect(item, Rect2(0, 0, SMALL_W, SMALL_W * size.y / size.x), picture);
		}
		// read it two frames after it was drawn: by then the graphics card is done with it, and
		// fetching it does not hold the game up
		if (reading > 0 && --reading == 0) {
			Ref<Image> image = rs->texture_2d_get(rs->viewport_get_texture(viewport));
			if (image.is_valid() && !image->is_empty()) {
				std::lock_guard<std::mutex> l(mutex);
				if (jobs.size() < 30) { // a worker that cannot keep up loses pictures, not memory
					Job job;
					job.at = readingAt;
					job.image = image;
					jobs.push_back(std::move(job));
				}
				wake.notify_one();
			}
		}
		if (reading == 0 && now - lastPicture >= PICTURE_MS) {
			lastPicture = now - lastPicture < 2 * PICTURE_MS ? lastPicture + PICTURE_MS : now;
			rs->viewport_set_update_mode(viewport, RenderingServer::VIEWPORT_UPDATE_ONCE);
			reading = 2;
			readingAt = now;
		}
	}
	const int64_t ended = NowUs();
	frames.push_back({ now, lastFrame ? float(begun - lastFrame) / 1000.0f : 0.0f, float(ended - begun) / 1000.0f });
	lastFrame = begun;
	while (now - frames.front().at > KEEP_MS) frames.pop_front();
}

std::string Recorder::Save(const std::string& dir, const std::string& state, const Ref<Image>& now)
{
	if (!running || saving) return {};
	saving = true;
	Job job;
	job.at = ie::GetMilliseconds();
	const Dictionary t = Time::get_singleton()->get_datetime_dict_from_system();
	const std::string name = std::format("bug_{:04}-{:02}-{:02}_{:02}-{:02}-{:02}", int(t["year"]), int(t["month"]), int(t["day"]), int(t["hour"]), int(t["minute"]), int(t["second"]));
	job.folder = dir + "/" + name;
	job.state = state;
	job.now = now;
	job.frames = frames;
	job.rate = soundRate;
	if (const size_t size = ring.size()) {
		const uint64_t end = written;
		const uint64_t from = end > size ? end - size : 0;
		job.sound.reserve(size);
		for (uint64_t i = from; i < end; ++i) job.sound.push_back(ring[size_t(i % size)]);
	}
	{
		std::lock_guard<std::mutex> l(mutex);
		job.lines = lines;
		jobs.push_back(std::move(job));
	}
	wake.notify_one();
	return name;
}

void Recorder::Work()
{
	for (;;) {
		Job job;
		{
			std::unique_lock<std::mutex> l(mutex);
			wake.wait(l, [this] { return quit || !jobs.empty(); });
			if (jobs.empty()) return;
			job = std::move(jobs.front());
			jobs.pop_front();
		}
		if (!job.folder.empty()) {
			Write(job);
			saving = false;
			continue;
		}
		if (quit) continue;
		job.image->convert(Image::FORMAT_RGB8);
		const PackedByteArray jpg = job.image->save_jpg_to_buffer(0.8f);
		std::lock_guard<std::mutex> l(mutex);
		pictures.push_back({ job.at, std::vector<uint8_t>(jpg.ptr(), jpg.ptr() + jpg.size()) });
		while (job.at - pictures.front().at > KEEP_MS) pictures.pop_front();
	}
}

void Recorder::Write(Job& job)
{
	std::error_code ec;
	fs::create_directories(job.folder + "/frames", ec);
	if (ec) {
		ie::Log(ie::LogLevel::Error, "Recorder", "Cannot write {}: {}", job.folder, ec.message());
		return;
	}
	// times are seconds before the key was pressed, in every file and in the pictures' names
	auto before = [&](ie::tick_t at) { return (double(at) - double(job.at)) / 1000.0; };
	std::vector<Picture> shots; // only this thread changes the pictures
	{
		std::lock_guard<std::mutex> l(mutex);
		shots.assign(pictures.begin(), pictures.end());
	}
	for (size_t i = 0; i < shots.size(); ++i) {
		std::ofstream f(std::format("{}/frames/{:03}_{:+.2f}s.jpg", job.folder, i, before(shots[i].at)), std::ios::binary);
		f.write(reinterpret_cast<const char*>(shots[i].jpg.data()), std::streamsize(shots[i].jpg.size()));
	}
	if (job.now.is_valid() && !job.now->is_empty()) job.now->save_png(String::utf8((job.folder + "/screen.png").c_str()));
	if (!job.sound.empty()) WriteWav(job.folder + "/sound.wav", job.sound, job.rate);

	std::ofstream(job.folder + "/state.txt") << job.state;

	std::ofstream csv(job.folder + "/frame_times.csv");
	csv << "seconds,frame_ms,recorder_ms\n";
	double sum = 0, own = 0;
	float worst = 0, ownWorst = 0;
	size_t slow = 0;
	std::vector<Line> all(job.lines.begin(), job.lines.end());
	while (!job.frames.empty() && job.at - job.frames.front().at > KEEP_MS) job.frames.pop_front();
	for (const FrameTime& f : job.frames) {
		csv << std::format("{:.3f},{:.2f},{:.3f}\n", before(f.at), f.ms, f.own);
		sum += f.ms;
		own += f.own;
		worst = std::max(worst, f.ms);
		ownWorst = std::max(ownWorst, f.own);
		if (f.ms < SLOW_FRAME_MS) continue;
		++slow;
		all.push_back({ f.at, "SLOW", std::format("this frame came {:.0f} ms after the last", f.ms), {} });
	}
	std::stable_sort(all.begin(), all.end(), [](const Line& a, const Line& b) { return a.at < b.at; });
	const double n = double(std::max<size_t>(1, job.frames.size()));
	std::ofstream log(job.folder + "/log.txt");
	log << std::format("{} pictures, {} frames, {:.1f} ms a frame on average, {:.0f} ms at worst, {} over {:.0f} ms\n", shots.size(), job.frames.size(), sum / n, worst, slow, SLOW_FRAME_MS);
	log << std::format("the recorder itself: {:.3f} ms a frame on average, {:.2f} ms at worst; sound {:.1f} s at {} Hz\n", own / n, ownWorst, job.rate ? double(job.sound.size()) / 2 / job.rate : 0.0, job.rate);
	log << "times are seconds before the bug key; sound.wav ends at 0\n\n";
	for (const Line& l : all) {
		if (job.at - std::min(job.at, l.at) > KEEP_MS) continue;
		std::string text = l.text;
		std::replace(text.begin(), text.end(), '\n', ' ');
		if (const std::string who = Callers(l.callers); !who.empty()) text += "  <- " + who;
		log << std::format("{:+8.2f} {:6} {}\n", before(l.at), l.kind, text);
	}
	DeleteOld(fs::path(job.folder).parent_path().string());
}

// keeps the newest reports; touches only folders this recorder named
void Recorder::DeleteOld(const std::string& dir)
{
	std::vector<fs::path> found;
	std::error_code ec;
	for (const auto& e : fs::directory_iterator(dir, ec)) {
		const std::string name = e.path().filename().string();
		if (e.is_directory() && !e.is_symlink() && name.size() == 23 && name.starts_with("bug_20")) found.push_back(e.path());
	}
	std::sort(found.begin(), found.end());
	for (size_t i = 0; i + KEEP_FOLDERS < found.size(); ++i) fs::remove_all(found[i], ec);
}
