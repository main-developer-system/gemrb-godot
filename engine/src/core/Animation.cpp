// SPDX-License-Identifier: GPL-2.0-or-later
// Port of GemRB core/Animation.cpp and core/AnimationFactory.cpp.
#include "Animation.h"

#include "Interface.h"
#include "Log.h"

namespace ie {

static bool freezed = false;
void Animation::SetFreezed(bool f) { freezed = f; }
// the viewer's own pause, or the engine's: scripts also stop during most dialogs
bool Animation::IsFreezed() { return freezed || (core && core->IsFreezed()); }

const std::shared_ptr<const Palette>& Sprite::GetPalette() const { return factory->GetPalette(); }

const void* Sprite::LockSprite() const
{
	if (!pixels && factory) {
		const Image& img = factory->FrameImage(frame);
		auto* self = const_cast<Sprite*>(this);
		self->pixels = const_cast<uint8_t*>(img.pixels.data());
		self->freePixels = false; // the factory's
		if (img.paletted && format.Bpp == 1) {
			// the format was set with the frame
		} else if (img.paletted) {
			Holder<Palette> pal = format.palette ? format.palette : std::const_pointer_cast<Palette>(factory->GetPalette());
			self->format = PixelFormat::Paletted8Bit(pal, img.hasColorKey, img.colorKey);
			self->pitch = uint16_t(img.width);
		} else {
			self->format = PixelFormat(0, 0, 0, 0, 0, 8, 16, 24, 0x000000FF, 0x0000FF00, 0x00FF0000, 0xFF000000, 4, 32, 0, false, false, nullptr);
			self->pitch = uint16_t(img.width * 4);
		}
	}
	return pixels;
}

Animation::Animation(std::vector<frame_t> fr, float customFPS) noexcept
	: frames(std::move(fr))
{
	size_t count = frames.size();
	assert(count > 0);
	frameIdx = RAND<index_t>(0, index_t(count - 1));
	flags = Active;
	fps = customFPS;
	for (const frame_t& frame : frames) {
		if (!frame) continue;
		Region r = frame->Frame;
		r.x = -r.x;
		r.y = -r.y;
		animArea.ExpandToRegion(r);
	}
}

void Animation::SetFrame(index_t index)
{
	if (index < GetFrameCount()) frameIdx = index;
	starttime = 0;
	endReached = false;
}

Animation::index_t Animation::GetCurrentFrameIndex() const
{
	if (playReversed) return GetFrameCount() - frameIdx - 1;
	return frameIdx;
}

Animation::frame_t Animation::CurrentFrame() const { return GetFrame(GetCurrentFrameIndex()); }

Animation::frame_t Animation::LastFrame()
{
	if (!(flags & Active)) {
		Log(LogLevel::Message, "Sprite2D", "Frame fetched while animation is inactive1!");
		return nullptr;
	}
	if (gameAnimation && IsFreezed()) {
		starttime = lastTime;
	} else if (gameAnimation) {
		starttime = GetMilliseconds() - lastTime;
	} else {
		starttime = GetMilliseconds();
	}
	return frames[GetCurrentFrameIndex()];
}

Animation::frame_t Animation::NextFrame()
{
	if (!(flags & Active)) {
		Log(LogLevel::Message, "Sprite2D", "Frame fetched while animation is inactive2!");
		return nullptr;
	}
	frame_t ret = frames[GetCurrentFrameIndex()];
	if (endReached && (flags & Once)) return ret;

	tick_t time;
	tick_t delta = tick_t(1000 / fps); // duration per frame in ms
	if (gameAnimation && IsFreezed()) {
		time = lastTime;
		paused = true;
	} else if (gameAnimation) {
		time = GetMilliseconds();
		if (paused) {
			paused = false;
			// adjust timer for the pause duration gap, so there is no frame skipping
			starttime += time - lastTime;
		}
		lastTime = time;
	} else {
		time = GetMilliseconds();
		lastTime = time;
	}
	if (starttime == 0) starttime = time;
	// it could be that we skip more than one frame in case of slow rendering
	if (time - starttime >= delta) {
		tick_t inc = (time - starttime) / delta;
		frameIdx = index_t(frameIdx + inc);
		starttime = time;
	}
	if (frameIdx >= GetFrameCount()) {
		if (!frames.empty()) {
			if (flags & Once) {
				frameIdx = GetFrameCount() - 1;
				endReached = true;
			} else {
				frameIdx %= GetFrameCount();
				endReached = false;
			}
		} else {
			frameIdx = 0;
			endReached = true;
		}
	}
	return ret;
}

Animation::frame_t Animation::GetSyncedNextFrame(const Animation& master)
{
	if (!(flags & Active)) {
		Log(LogLevel::Message, "Sprite2D", "Frame fetched while animation is inactive!");
		return nullptr;
	}
	frame_t ret = frames[GetCurrentFrameIndex()];
	starttime = master.starttime;
	endReached = master.endReached;
	lastTime = master.lastTime;
	paused = master.paused;
	// return a valid frame even if the master is longer (e.g. ankhegs)
	frameIdx = master.frameIdx % GetFrameCount();
	return ret;
}

Animation::frame_t Animation::GetFrame(index_t i) const
{
	if (i >= GetFrameCount()) return nullptr;
	return frames[i];
}

void Animation::MirrorAnimation(BlitFlags bf)
{
	if (bf == BlitFlags::NONE) return;
	uint32_t b = uint32_t(bf);
	for (frame_t& sprite : frames) {
		if (!sprite) continue;
		sprite = std::static_pointer_cast<Sprite>(sprite->copy());
		if (b & uint32_t(BlitFlags::MIRRORX)) {
			sprite->renderFlags ^= uint32_t(BlitFlags::MIRRORX);
			sprite->Frame.x = sprite->Frame.w - sprite->Frame.x;
		}
		if (b & uint32_t(BlitFlags::MIRRORY)) {
			sprite->renderFlags ^= uint32_t(BlitFlags::MIRRORY);
			sprite->Frame.y = sprite->Frame.h - sprite->Frame.y;
		}
	}
	if (b & uint32_t(BlitFlags::MIRRORX)) animArea.x = -animArea.w - animArea.x;
	if (b & uint32_t(BlitFlags::MIRRORY)) animArea.y = -animArea.h - animArea.y;
}

void Animation::AddAnimArea(const Animation* slave) { animArea.ExpandToRegion(slave->animArea); }

// ---- AnimationFactory --------------------------------------------------------

AnimationFactory::AnimationFactory(std::string ref, std::unique_ptr<DataStream> d, float fps_)
	: resRef(std::move(ref)), data(std::move(d)), fps(fps_)
{
	ok = data && bam.Open(*data);
	if (ok) decoded.resize(bam.FrameCount());
}

AnimationFactory::AnimationFactory(const ResRef& ref, std::vector<Holder<Sprite2D>> frames_, std::vector<CycleEntry> cycles_, std::vector<index_t> FLTable_)
	: resRef(ref.Str()), frames(std::move(frames_)), cycles(std::move(cycles_)), FLTable(std::move(FLTable_)), ok(true), fps(ANI_DEFAULT_FRAMERATE)
{
}

AnimationFactory::AnimationFactory(AnimationFactory&& o) noexcept
	: std::enable_shared_from_this<AnimationFactory>(), resRef(std::move(o.resRef)), frames(std::move(o.frames)), cycles(std::move(o.cycles)),
	  FLTable(std::move(o.FLTable)), data(std::move(o.data)), bam(std::move(o.bam)), ok(o.ok), fps(o.fps)
{
	std::lock_guard<std::mutex> g(o.cacheLock);
	decoded = std::move(o.decoded);
	sprites = std::move(o.sprites);
	for (auto& s : sprites) {
		if (s) s->factory = this;
	}
}

std::shared_ptr<Animation> AnimationFactory::GetCycle(index_t cycle) const
{
	if (cycle >= bam.CycleCount() || bam.CycleSize(cycle) == 0) return nullptr;
	std::vector<Animation::frame_t> frames;
	index_t n = bam.CycleSize(cycle);
	frames.reserve(n);
	for (index_t i = 0; i < n; ++i) {
		frames.push_back(GetFrameWithoutCycle(index_t(bam.CycleFrame(cycle, i))));
	}
	auto anim = std::make_shared<Animation>(std::move(frames), fps);
	anim->owner = shared_from_this();
	return anim;
}

std::shared_ptr<Sprite> AnimationFactory::GetFrame(index_t index, index_t cycle) const
{
	if (cycle >= bam.CycleCount()) return nullptr;
	if (index >= bam.CycleSize(cycle)) return nullptr;
	return GetFrameWithoutCycle(index_t(bam.CycleFrame(cycle, index)));
}

std::shared_ptr<Sprite> AnimationFactory::GetFrameWithoutCycle(index_t index) const
{
	if (index >= bam.FrameCount()) return nullptr;
	std::lock_guard<std::mutex> g(cacheLock);
	if (sprites.size() < bam.FrameCount()) sprites.resize(bam.FrameCount());
	auto& s = sprites[index];
	if (s) return s;
	const auto& f = bam.FrameInfo(index);
	s = std::make_shared<Sprite>();
	s->factory = this;
	s->frame = index;
	s->Frame = Region(f.x, f.y, f.w, f.h);
	// BAMImporter: an 8-bit paletted sprite keyed on the BAM's compressed color
	s->SetBAMFormat(std::const_pointer_cast<Palette>(bam.GetPalette()), bam.ColorKey(), uint16_t(f.w));
	return s;
}

const Image& AnimationFactory::FrameImage(index_t index) const
{
	std::lock_guard<std::mutex> g(cacheLock);
	auto& slot = decoded[index];
	if (!slot) slot = std::make_unique<Image>(bam.GetFrame(index));
	return *slot;
}

} // namespace ie
