// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Interface.h"
#include "GameData.h"
#include "CHUImporter.h"

#include "RGBAColor.h"

#include "GameData.h"
#include "ImageMgr.h"
#include "Interface.h"

#include "Button.h"
#include "GUIScriptInterface.h"
#include "ScrollBar.h"
#include "Log.h"

using namespace ie;

/** This function loads all available windows from the 'stream' parameter. */
bool CHUImporter::Import(DataStream* str)
{
	char Signature[8];
	str->Read(Signature, 8);
	if (strncmp(Signature, "CHUIV1  ", 8) != 0) {
		Log(LogLevel::Error, "CHUImporter", "Not a Valid CHU File");
		return false;
	}
	str->ReadDword(WindowCount);
	str->ReadDword(CTOffset);
	str->ReadDword(WEOffset);
	return true;
}

static void GetButton(DataStream* str, Control*& ctrl, const Region& ctrlFrame, bool noImage)
{
	Button* btn = new Button(ctrlFrame);
	ctrl = btn;

	ResRef bamFile;
	ieByte cycle;
	ieByte flagsByte;
	ieByte unpressedIndex;
	ieByte pressedIndex;
	ieByte selectedIndex;
	ieByte disabledIndex;
	ieByte x1;
	ieByte x2;
	ieByte y1;
	ieByte y2;

	str->ReadResRef(bamFile);
	str->Read(&cycle, 1);
	str->Read(&flagsByte, 1);
	ieDword Flags = static_cast<ieDword>(flagsByte) << 8;
	str->Read(&unpressedIndex, 1);
	str->Read(&x1, 1);
	str->Read(&pressedIndex, 1);
	str->Read(&x2, 1);
	str->Read(&selectedIndex, 1);
	str->Read(&y1, 1);
	str->Read(&disabledIndex, 1);
	str->Read(&y2, 1);

	// Justification comes from the .chu, other bits are set by script
	if (noImage) {
		btn->SetFlags(IE_GUI_BUTTON_NO_IMAGE, BitOp::OR);
	}
	if (core->HasFeature(GFFlags::UPPER_BUTTON_TEXT)) {
		btn->SetFlags(IE_GUI_BUTTON_CAPS, BitOp::OR);
	}

	btn->SetFlags(Flags, BitOp::OR);
	if (Flags & IE_GUI_BUTTON_ANCHOR) {
		btn->SetAnchor(x1 | (x2 << 8), y1 | (y2 << 8));
	}

	if (bamFile == "guictrl" && unpressedIndex == 0) {
		return;
	}

	auto bam = core->gamedata->GetFactoryResourceAs<const AnimationFactory>(bamFile, IE_BAM_CLASS_ID);
	if (!bam) {
		Log(LogLevel::Error, "CHUImporter", "Cannot Load Button Images, skipping control");
		// iwd2 has fake BAM ResRefs for some Buttons, this will handle bad ResRefs
		return;
	}
	// Cycle is only a byte for buttons
	Holder<Sprite2D> tspr = bam->GetFrame(unpressedIndex, cycle);

	btn->SetImage(ButtonImage::Unpressed, tspr);
	tspr = bam->GetFrame(pressedIndex, cycle);
	btn->SetImage(ButtonImage::Pressed, tspr);
	// work around several controls not setting all the indices
	AnimationFactory::index_t cycleSize = bam->GetCycleSize(cycle);
	bool resetIndex = false;
	if (core->HasFeature(GFFlags::IGNORE_BUTTON_FRAMES) && (cycleSize == 3 || cycleSize == 4)) {
		resetIndex = true;
	}
	if (resetIndex) {
		selectedIndex = 2;
		if (cycleSize == 4) disabledIndex = 3;
	}
	tspr = bam->GetFrame(selectedIndex, cycle);
	btn->SetImage(ButtonImage::Selected, std::move(tspr));
	tspr = bam->GetFrame(disabledIndex, cycle);
	btn->SetImage(ButtonImage::Disabled, std::move(tspr));

	return;
}








/** Returns the number of available windows */
unsigned int CHUImporter::GetWindowsCount() const
{
	return WindowCount;
}


