// SPDX-License-Identifier: GPL-2.0-or-later
// GodotVideo: GemRB's video driver interface (core/Video/Video.h) with Godot behind it, in the
// place SDL20Video has in GemRB. Godot owns the window and the frame; this driver gives
// GemRB's WindowManager its screen, hands it Godot's input as GemRB events (through the
// EventMgr the WindowManager installs with SetEventMgr) and takes its draw calls.
//
// Drawing: the area, its creatures, animations and fog are drawn by IEArea from GemRB's own
// Map. The WindowManager's own drawing (windows, controls, cursors, tooltips) comes with the
// GUI stage, where these calls turn into Godot canvas items; until then each draw call is
// reported once and draws nothing.
#pragma once

#include "Video.h"

namespace ie {
class EventMgr;
}

class GodotVideo final : public ie::Video {
public:
	GodotVideo() = default;

	// the Godot side: the game window's size, and its input as GemRB events
	void SetScreenSize(const ie::Size& s);
	ie::EventMgr* GetEventMgr() const { return EvntManager; }

	int Init() override;
	void SetWindowTitle(const char*) override {}
	bool SetFullscreenMode(bool set) override;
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
	void SetGamma(int, int) override {}

private:
	bool textInput = false;

	void Wait(uint32_t) override {} // Godot paces the frames
	ie::VideoBuffer* NewVideoBuffer(const ie::Region&, BufferFormat) override;
	void SwapBuffers(VideoBuffers&) override {} // Godot presents the frame
	int PollEvents() override { return 0; } // Godot pushes input in IEArea::_unhandled_input
	int CreateDriverDisplay(const char*, bool) override;

	void DrawRectImp(const ie::Region&, const ie::Color&, bool, ie::BlitFlags) override;
	void DrawPointImp(const ie::BasePoint&, const ie::Color&, ie::BlitFlags) override;
	void DrawPointsImp(const std::vector<ie::BasePoint>&, const ie::Color&, ie::BlitFlags) override;
	void DrawCircleImp(const ie::Point&, uint16_t, const ie::Color&, ie::BlitFlags) override;
	void DrawEllipseImp(const ie::Region&, const ie::Color&, ie::BlitFlags) override;
	void DrawPolygonImp(const ie::Gem_Polygon*, const ie::Point&, const ie::Color&, bool, ie::BlitFlags) override;
	void DrawLineImp(const ie::BasePoint&, const ie::BasePoint&, const ie::Color&, ie::BlitFlags) override;
	void DrawLinesImp(const std::vector<ie::Point>&, const ie::Color&, ie::BlitFlags) override;
};
