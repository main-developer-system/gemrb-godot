// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Animation + core/AnimationFactory, for BAM-based animations.
//
// A Sprite is GemRB's Sprite2D reduced to what a BAM frame needs: which frame of
// which factory, its Frame region (x/y are the anchor, as in GemRB) and the mirror
// flag. Pixels stay in the factory, decoded on demand, so animations are cheap to
// copy and mirror exactly like GemRB's Holder<Sprite2D> vectors.
#pragma once

#include "Common.h"
#include "Images.h"
#include "Holder.h"
#include "ResRef.h"
#include "Sprite2D.h"

#include <memory>
#include <mutex>
#include <vector>

namespace ie {

class AnimationFactory;

// BlitFlags: GemRB Sprite2D.h

// a Sprite2D, so GemRB's Holder<Sprite2D> holds BAM frames and tiles too (Frame: x/y = the
// anchor, w/h = the size)
struct Sprite : Sprite2D {
	const AnimationFactory* factory = nullptr; // kept alive by Animation::owner
	uint16_t frame = 0;                         // index into the BAM frame table
	uint32_t renderFlags = 0;                   // BlitFlags bits
	ResRef source; // a tile: the TIS it is from (BAM frames name theirs through factory)
	Holder<Sprite2D> copy() const override { return std::make_shared<Sprite>(*this); }
	const std::shared_ptr<const Palette>& GetPalette() const;
	// GemRB BAMImporter's frames are paletted sprites over the BAM's decoded pixels; here the
	// frame is decoded on the first lock (a font's glyphs, a pixel test), from the factory's cache
	const void* LockSprite() const override;
	void SetBAMFormat(Holder<Palette> pal, uint8_t key, uint16_t width)
	{
		format = PixelFormat::Paletted8Bit(std::move(pal), true, key);
		pitch = width;
	}
	void* LockSprite() override { return const_cast<void*>(static_cast<const Sprite*>(this)->LockSprite()); }
};

constexpr float ANI_DEFAULT_FRAMERATE = 15.0f;

class Animation {
public:
	using index_t = uint16_t;
	using frame_t = std::shared_ptr<Sprite>;
	enum Flags : uint8_t {
		None = 0, Active = 1, BlendBlack = 2, Unused = 4, Once = 8, Sync = 16, RandStart = 32, AnimMask = 0xc4,
	};

	bool endReached = false;
	index_t frameIdx = 0;
	Point pos;
	float fps = ANI_DEFAULT_FRAMERATE;
	bool playReversed = false;
	bool gameAnimation = false; // affected by pausing
	bool paused = false;
	Region animArea;
	uint8_t flags = None;
	std::shared_ptr<const AnimationFactory> owner;

	Animation(std::vector<frame_t> frames, float customFPS) noexcept;

	explicit operator bool() const
	{
		return GetFrameCount();
	}
	Animation() noexcept = default; // GemRB Animation.h
	frame_t CurrentFrame() const;
	frame_t LastFrame();
	frame_t NextFrame();
	frame_t GetSyncedNextFrame(const Animation& master);
	frame_t GetFrame(index_t i) const;
	void MirrorAnimation(BlitFlags bf);
	void SetFrame(index_t index);
	index_t GetFrameCount() const { return index_t(frames.size()); }
	index_t GetCurrentFrameIndex() const;
	void AddAnimArea(const Animation* slave);
	bool IsActive() const { return !paused; }

	// GemRB Interface::IsFreezed: game animations stop while the game is paused.
	static void SetFreezed(bool f);
	static bool IsFreezed();

private:
	std::vector<frame_t> frames;
	tick_t starttime = 0;
	tick_t lastTime = 0;
};

// GemRB AnimationFactory: a loaded BAM, handing out cycles as Animations.
class AnimationFactory : public std::enable_shared_from_this<AnimationFactory> {
public:
	using index_t = uint16_t;
	static constexpr index_t InvalidIndex = index_t(-1);
	struct CycleEntry {
		index_t FramesCount;
		index_t FirstFrame;
	};
	AnimationFactory(std::string resRef, std::unique_ptr<DataStream> data, float fps);
	// GemRB's constructor from ready frames (the automap note flags are made this way
	// when FLAG1.BAM is missing). Frames are Sprite2Ds, which only GemRB's video layer
	// fills; here the factory records its name and shape, and Godot draws the images.
	AnimationFactory(const ResRef& resRef, std::vector<Holder<Sprite2D>> frames, std::vector<CycleEntry> cycles, std::vector<index_t> FLTable);
	// GemRB's factories move into the cache (AddFactoryResource); the frame cache's lock
	// stays with each object
	AnimationFactory(AnimationFactory&& o) noexcept;
	bool Valid() const { return ok; }
	const std::string& ResRefName() const { return resRef; }

	std::shared_ptr<Animation> GetCycle(index_t cycle) const;
	std::shared_ptr<Sprite> GetFrame(index_t index, index_t cycle = 0) const;
	std::shared_ptr<Sprite> GetFrameWithoutCycle(index_t index) const;
	index_t GetCycleCount() const { return index_t(bam.CycleCount()); }
	index_t GetCycleSize(index_t idx) const { return bam.CycleSize(idx); }
	index_t GetFrameCount() const { return index_t(bam.FrameCount()); }
	const std::shared_ptr<const Palette>& GetPalette() const { return bam.GetPalette(); }
	uint8_t ColorKey() const { return bam.ColorKey(); }
	// Decoded 8-bit pixels of a frame, cached after the first call.
	const Image& FrameImage(index_t index) const;

	// GemRB FactoryObject::resRef is public (ScriptedAnimation reads it)
	std::string resRef;

private:
	std::vector<Holder<Sprite2D>> frames;
	std::vector<CycleEntry> cycles;
	std::vector<index_t> FLTable;
	std::unique_ptr<DataStream> data;
	BamFile bam;
	bool ok = false;
	float fps;
	mutable std::mutex cacheLock;
	mutable std::vector<std::unique_ptr<Image>> decoded;
	// GemRB AnimationFactory keeps one sprite per frame: GetFrame returns the same sprite for
	// the same frame (BAMFontManager aliases shared glyphs by it)
	mutable std::vector<std::shared_ptr<Sprite>> sprites;
};

} // namespace ie
