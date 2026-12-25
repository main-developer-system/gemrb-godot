// SPDX-License-Identifier: GPL-2.0-or-later
// GodotVideo: GemRB's video driver interface (core/Video/Video.h) with Godot behind it, in the
// place SDL20Video has in GemRB. Godot owns the window and the frame; this driver gives
// GemRB's WindowManager its screen, hands it Godot's input as GemRB events (through the
// EventMgr the WindowManager installs with SetEventMgr) and takes its draw calls.
//
// Drawing follows SDL20Video: every VideoBuffer is a render target (SDL: a target texture;
// here a RenderingServer viewport that keeps its pixels between frames), draw calls go to
// the buffer on top of the drawing stack, and SwapBuffers composites the frame's drawing
// buffers in order onto the screen, blended (SDLTextureVideoBuffer::RenderOnDisplay). The
// screen is a canvas item above the map that IEArea draws from GemRB's own Map: the map
// stands in for what GameControl::DrawSelf would draw into the game window's buffer.
// Sprites keep GemRB's pixels (Sprite2D) and become Godot textures when first drawn, again
// whenever their pixels, palette or color key change (SDLTextureSprite2D).
#pragma once

#include "Video.h"

#include <godot_cpp/variant/rid.hpp>

namespace ie {
class EventMgr;
}

class GodotVideo final : public ie::Video {
public:
	GodotVideo();
	~GodotVideo() noexcept override;

	// the Godot side: the game window's size, and its input as GemRB events
	void SetScreenSize(const ie::Size& s);
	ie::EventMgr* GetEventMgr() const { return EvntManager; }
	// where the screen is composited: a canvas item drawn above the map, in screen space;
	// the buffers render before mainViewport, which shows them
	void AttachScreen(godot::RID parentItem, godot::RID mainViewport);
	// where the map's layers go: canvas items in area pixels under areaItem, the first below
	// the fog (z index 1), the second above it
	void AttachMap(godot::RID areaItem);
	void ClearMap(); // the area goes: nothing of it stays on screen or is kept

	int Init() override;
	void SetWindowTitle(const char*) override {}
	bool SetFullscreenMode(bool set) override;
	float Veil() const; // for tests: how much a buffer's full-size rectangles cover, 0 to 1
	bool ToggleGrabInput() override { return false; }
	void CaptureMouse(bool) override {}
	int GetDisplayRefreshRate() const override;
	int GetVirtualRefreshCap() const override;
	void StartTextInput() override { textInput = true; }
	void StopTextInput() override { textInput = false; }
	bool InTextInput() override { return textInput; }
	bool TouchInputEnabled() override { return false; }
	bool CanDrawRawGeometry() const override { return true; } // the geometry fog, as GemRB's SDL2 driver
	void ConfigurePointer(int, int, int, int) override {}

	ie::Holder<ie::Sprite2D> CreateSprite(const ie::Region&, void*, const ie::PixelFormat&) override;
	void BlitSprite(const ie::Holder<ie::Sprite2D>&, const ie::Region&, ie::Region, ie::BlitFlags, ie::Color) override;
	void BlitGameSprite(const ie::Holder<ie::Sprite2D>&, const ie::Point&, ie::BlitFlags, ie::Color) override;
	void BlitVideoBuffer(const ie::VideoBufferPtr&, const ie::Point&, ie::BlitFlags, ie::Color) override;
	void BlitVideoBufferFully(const ie::VideoBufferPtr&, ie::BlitFlags, ie::Color) override;
	ie::Holder<ie::Sprite2D> GetScreenshot(ie::Region, const ie::VideoBufferPtr&) override;
	void SetGamma(int brightness, int contrast) override;
	void DrawRawGeometry(const std::vector<float>&, const std::vector<ie::Color>&, ie::BlitFlags) override;

	void SetMapLayer(MapLayer layer, const ie::Region& viewport) override;
	ie::VideoBufferPtr CreateStencilBuffer(const ie::Region& r) override;

	using ie::Video::BlitSprite;

	godot::RID mainViewport;
	float brightness = 1.0f; // GemRB SDL20VideoDriver::SetGamma: u_brightness, u_contrast
	float contrast = 1.0f;

private:
	bool textInput = false;
	godot::RID screenItem;
	std::shared_ptr<ie::VideoBuffer> mapLayers[2]; // below and above the fog
	MapLayer mapLayer = MapLayer::None;
	ie::Region clipBeforeMap;

	void Wait(uint32_t) override {} // Godot paces the frames
	ie::VideoBuffer* NewVideoBuffer(const ie::Region&, BufferFormat) override;
	void SwapBuffers(VideoBuffers&) override;
	int PollEvents() override { return 0; } // Godot pushes input in IEArea::_unhandled_input
	int CreateDriverDisplay(const char*, bool) override;

	void DrawRectImp(const ie::Region&, const ie::Color&, bool, ie::BlitFlags) override;
	void DrawPointImp(const ie::BasePoint&, const ie::Color&, ie::BlitFlags) override;
	void FillRects(const std::vector<ie::Region>& rects, const ie::Point& at, const ie::Color& color, ie::BlitFlags flags);
	void DrawPointsImp(const std::vector<ie::BasePoint>&, const ie::Color&, ie::BlitFlags) override;
	void DrawCircleImp(const ie::Point&, uint16_t, const ie::Color&, ie::BlitFlags) override;
	void DrawEllipseImp(const ie::Region&, const ie::Color&, ie::BlitFlags) override;
	void DrawPolygonImp(const ie::Gem_Polygon*, const ie::Point&, const ie::Color&, bool, ie::BlitFlags) override;
	void DrawLineImp(const ie::BasePoint&, const ie::BasePoint&, const ie::Color&, ie::BlitFlags) override;
	void DrawLinesImp(const std::vector<ie::Point>&, const ie::Color&, ie::BlitFlags) override;

	// SDL20VideoDriver::BlitSpriteNativeClipped / RenderCopyShaded on the current buffer
	void BlitTexture(godot::RID tex, const ie::Region& src, const ie::Region& dst, ie::BlitFlags flags, const ie::Color* tint);
	ie::Region CurrentRenderClip() const;
};
