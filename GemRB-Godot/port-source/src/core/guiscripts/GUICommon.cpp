// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/GUICommon.py and CommonWindow.py: the parts the ported modules use so far.
#include "GUIScripts.h"

#include "SClassID.h"

namespace ie::gs {

namespace GUICommon {

ScriptingGroup_t GetWindowPack()
{
	const int height = GemRB::GetSystemVariable(SV_HEIGHT);
	const int width = GemRB::GetSystemVariable(SV_WIDTH);

	const char* def = GameCheck::IsPST() ? "GUIWORLD" : "GUIW";

	// select this based on height
	// we do this because:
	// 1. windows are never the entire width,
	//    but the can be the entire height
	// 2. the originals were for 4:3 screens,
	//    but modern screens are usually a wider aspect
	// 3. not all games have all the window packs
	// ... but the widescreen mod only modifies guiw08 or guiw10, not touching others
	// luckily internally its guiw08 is in the end produced as a copy of guiw10
	// guiw12, 16 and 20 are cut off, have bg1 graphics in places, so we skip them
	if (GameCheck::HasWideScreenMod()) {
		if (GameCheck::IsBG1() || GameCheck::IsPST()) {
			return ScriptingGroup_t(def);
		}
		return ScriptingGroup_t("GUIW10");
	}
	if (GameCheck::IsAnyEE()) {
		if (height >= 1500 && GemRB::HasResource("GUIW20", IE_CHU_CLASS_ID, true)) {
			return ScriptingGroup_t("GUIW20");
		} else if (height >= 768 && width >= 1920 && GemRB::HasResource("GUIW19", IE_CHU_CLASS_ID, true)) {
			return ScriptingGroup_t("GUIW19"); // kinda works
		} else if (height >= 768 && width > 1200 && GemRB::HasResource("GUIW13", IE_CHU_CLASS_ID, true)) {
			return ScriptingGroup_t("GUIW13");
		}
		return ScriptingGroup_t("GUIW10");
	}
	if (height >= 768 && GemRB::HasResource("GUIW10", IE_CHU_CLASS_ID, true)) {
		return ScriptingGroup_t("GUIW10");
	} else if (height >= 600 && GemRB::HasResource("GUIW08", IE_CHU_CLASS_ID, true)) {
		return ScriptingGroup_t("GUIW08");
	}

	// fallback to the smallest resolution
	return ScriptingGroup_t(def);
}

}

namespace CommonWindow {

void SetGameGUIHidden(bool hide)
{
	GemRB::GameSetScreenFlags(GS_HIDEGUI, hide ? BitOp::OR : BitOp::NAND);
}

bool IsGameGUIHidden()
{
	return GemRB::GetGUIFlags() & GS_HIDEGUI;
}

}

}
