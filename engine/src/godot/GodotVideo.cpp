// SPDX-License-Identifier: GPL-2.0-or-later
#include "GodotVideo.h"

#include "Log.h"
#include "errors.h"

#include <set>
#include <string>

namespace {

// the WindowManager's buffers: GemRB draws windows into these and composites them in
// SwapBuffers; Godot composites here, so they hold nothing yet
class GodotVideoBuffer final : public ie::VideoBuffer {
public:
	explicit GodotVideoBuffer(const ie::Region& r) : VideoBuffer(r) {}
	void Clear(const ie::Region&) override {}
	void CopyPixels(const ie::Region&, const void*, const int*, ...) override {}
	bool RenderOnDisplay(void*) const override { return true; }
};

void ReportDraw(const char* what)
{
	static std::set<std::string> seen;
	if (seen.insert(what).second) {
		ie::Log(ie::LogLevel::Debug, "GodotVideo", "{} draws nothing until the GUI stage", what);
	}
}

}

void GodotVideo::SetScreenSize(const ie::Size& s)
{
	screenSize = s;
	SetScreenClip(nullptr);
}

int GodotVideo::Init()
{
	return GEM_OK;
}

int GodotVideo::CreateDriverDisplay(const char*, bool)
{
	return GEM_OK;
}

bool GodotVideo::SetFullscreenMode(bool set)
{
	fullscreen = set;
	return true;
}

int GodotVideo::GetDisplayRefreshRate() const
{
	return 60;
}

int GodotVideo::GetVirtualRefreshCap() const
{
	return 0; // no cap: Godot's own frame pacing
}

ie::VideoBuffer* GodotVideo::NewVideoBuffer(const ie::Region& r, BufferFormat)
{
	return new GodotVideoBuffer(r);
}

ie::Holder<ie::Sprite2D> GodotVideo::CreateSprite(const ie::Region& r, void*, const ie::PixelFormat&)
{
	ReportDraw("CreateSprite");
	return std::make_shared<ie::Sprite2D>(r);
}

void GodotVideo::BlitSprite(const ie::Holder<ie::Sprite2D>&, const ie::Region&, ie::Region, ie::BlitFlags, ie::Color) { ReportDraw("BlitSprite"); }
void GodotVideo::BlitGameSprite(const ie::Holder<ie::Sprite2D>&, const ie::Point&, ie::BlitFlags, ie::Color) { ReportDraw("BlitGameSprite"); }
void GodotVideo::BlitVideoBuffer(const ie::VideoBufferPtr&, const ie::Point&, ie::BlitFlags, ie::Color) { ReportDraw("BlitVideoBuffer"); }
void GodotVideo::BlitVideoBufferFully(const ie::VideoBufferPtr&, ie::BlitFlags, ie::Color) { ReportDraw("BlitVideoBufferFully"); }

ie::Holder<ie::Sprite2D> GodotVideo::GetScreenshot(ie::Region r, const ie::VideoBufferPtr&)
{
	ReportDraw("GetScreenshot");
	return std::make_shared<ie::Sprite2D>(r);
}

void GodotVideo::DrawRectImp(const ie::Region&, const ie::Color&, bool, ie::BlitFlags) { ReportDraw("DrawRect"); }
void GodotVideo::DrawPointImp(const ie::BasePoint&, const ie::Color&, ie::BlitFlags) { ReportDraw("DrawPoint"); }
void GodotVideo::DrawPointsImp(const std::vector<ie::BasePoint>&, const ie::Color&, ie::BlitFlags) { ReportDraw("DrawPoints"); }
void GodotVideo::DrawCircleImp(const ie::Point&, uint16_t, const ie::Color&, ie::BlitFlags) { ReportDraw("DrawCircle"); }
void GodotVideo::DrawEllipseImp(const ie::Region&, const ie::Color&, ie::BlitFlags) { ReportDraw("DrawEllipse"); }
void GodotVideo::DrawPolygonImp(const ie::Gem_Polygon*, const ie::Point&, const ie::Color&, bool, ie::BlitFlags) { ReportDraw("DrawPolygon"); }
void GodotVideo::DrawLineImp(const ie::BasePoint&, const ie::BasePoint&, const ie::Color&, ie::BlitFlags) { ReportDraw("DrawLine"); }
void GodotVideo::DrawLinesImp(const std::vector<ie::Point>&, const ie::Color&, ie::BlitFlags) { ReportDraw("DrawLines"); }
