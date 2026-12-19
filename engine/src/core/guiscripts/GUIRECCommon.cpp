// SPDX-FileCopyrightText: 2011 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/GUIRECCommon.py: the customize window and the biography editor. The
// stats helpers and the biography viewer are in GUIREC.cpp. The portrait, voice, AI script
// and export windows list folders (GemRB's DirectoryIterator), and export writes a CRE
// (Interface::WriteCharacter), so they report themselves until those are ported; so does
// PaperDoll's colour window.
#include "GUIScripts.h"
#include "CharGen.h"
#include "GUIDefines.h"

#include "Button.h"
#include "Interface.h"
#include "TextArea.h"
#include "Window.h"
#include "ie_stats.h"

namespace ie::gs {

using namespace GUIClasses;

static constexpr Color ColorWhitish { 215, 215, 215, 255 };

namespace GUIRECCommon {

static Button* RevertButton = nullptr;
static ieStrRef BioStrRef = ieStrRef(0);

static unsigned int BioStrRefSlot()
{
	if (GameCheck::IsBG2OrEE() || GameCheck::IsBG1()) {
		return 74;
	}
	return 63;
}

static void OpenBiographyEditWindow();

void OpenCustomizeWindow()
{
	const int pc = GemRB::GameGetSelectedPCSingle();
	const bool Exportable = GemRB::GetPlayerStat(pc, IE_MC_FLAGS) & MC_EXPORTABLE;

	// ScriptsTable (SCRPDESC) and Gender are read by the script and sound windows
	Window* CustomizeWindow = GemRB::LoadWindow(17, "GUIREC");

	Button* PortraitSelectButton = GetControl<Button>(CustomizeWindow, 0);
	SetText(PortraitSelectButton, ieStrRef(11961));
	if (!Exportable) {
		SetState(PortraitSelectButton, IE_GUI_BUTTON_DISABLED);
	}

	Button* SoundButton = GetControl<Button>(CustomizeWindow, 1);
	SetText(SoundButton, ieStrRef(10647));
	if (!Exportable) {
		SetState(SoundButton, IE_GUI_BUTTON_DISABLED);
	}

	if (!GameCheck::IsIWD2()) {
		Button* ColorButton = GetControl<Button>(CustomizeWindow, 2);
		SetText(ColorButton, ieStrRef(10646));
		OnPress(ColorButton, [](Control*) {
			const int pc = GemRB::GameGetSelectedPCSingle();
			PaperDoll::OpenPaperDollWindow(pc, "GUIREC", std::make_shared<PaperDoll::ColorStats>(PaperDoll::ColorStatsFromPC(pc)));
		});
		if (!Exportable) {
			SetState(ColorButton, IE_GUI_BUTTON_DISABLED);
		}
	}

	Button* ScriptButton = GetControl<Button>(CustomizeWindow, 3);
	SetText(ScriptButton, ieStrRef(17111));

	//This button does not exist in bg1 and pst, but theoretically we could create it here
	if (!(GameCheck::IsBG1() || GameCheck::IsPST())) {
		Button* BiographyButton = GetControl<Button>(CustomizeWindow, 9);
		SetText(BiographyButton, ieStrRef(18003));
		OnPress(BiographyButton, [](Control*) { OpenBiographyEditWindow(); });
		if (!Exportable) {
			SetState(BiographyButton, IE_GUI_BUTTON_DISABLED);
		}
	}

	SetText(GetControl(CustomizeWindow, 5), ieStrRef(11327));

	Button* CustomizeDoneButton = GetControl<Button>(CustomizeWindow, 7);
	SetText(CustomizeDoneButton, ieStrRef(11973));
	SetState(CustomizeDoneButton, IE_GUI_BUTTON_ENABLED);

	Button* CancelButton = GetControl<Button>(CustomizeWindow, 8);
	SetText(CancelButton, ieStrRef(13727));
	MakeEscape(CancelButton);

	OnPress(PortraitSelectButton, [](Control*) { GUIPortraitCommon::OnLoad(true); });
	OnPress(SoundButton, [](Control*) { RunPending("GUIRECCommon", "OpenSoundWindow"); });
	OnPress(ScriptButton, [](Control*) { RunPending("GUIRECCommon", "OpenScriptWindow"); });
	OnPress(CustomizeDoneButton, [CustomizeWindow](Control*) { CustomizeWindow->Close(); });
	OnPress(CancelButton, [CustomizeWindow](Control*) { CustomizeWindow->Close(); }); // FIXME: this should revert changes I assume

	CustomizeWindow->DisplayModal(Window::ModalShadow::Gray);
}

static void RevertBiography(TextArea* ta)
{
	if (GameCheck::IsIWD2()) {
		AutoTable BioTable = core->gamedata->LoadTable("bios");
		const int pc = GemRB::GameGetSelectedPCSingle();
		const std::string ClassName = GUICommon::GetClassRowName(pc);
		BioStrRef = ieStrRef(std::strtol(BioTable->QueryField(ClassName, "BIO").c_str(), nullptr, 0));
	} else {
		BioStrRef = ieStrRef(33347);
	}
	SetText(ta, BioStrRef);
	SetState(RevertButton, IE_GUI_BUTTON_DISABLED);
}

static void ClearBiography(TextArea* ta)
{
	const int pc = GemRB::GameGetSelectedPCSingle();
	//pc is 1 based
	BioStrRef = ieStrRef(62015 + pc);
	SetText(ta, u"");
	Focus(ta);
	SetState(RevertButton, IE_GUI_BUTTON_ENABLED);
}

static void DoneBiographyWindow(TextArea* ta)
{
	const int pc = GemRB::GameGetSelectedPCSingle();
	if (BioStrRef != ieStrRef(33347)) {
		// GemRB.CreateString
		core->UpdateString(BioStrRef, ta->QueryText());
	}
	// GemRB.SetPlayerString
	GemRB::GetActor(pc)->StrRefs[Verbal(BioStrRefSlot())] = BioStrRef;
	static_cast<Window*>(GemRB::GetView("SUB_WIN", 0))->Close();
}

static void OpenBiographyEditWindow()
{
	bool Changed = false;
	const int pc = GemRB::GameGetSelectedPCSingle();
	BioStrRef = GemRB::GetPlayerString(pc, BioStrRefSlot());
	if (BioStrRef != ieStrRef(33347)) {
		Changed = true;
	}

	auto deleteControl = [](Window* win, ScriptingId id) {
		Control* ctrl = GetControl(win, id);
		if (!ctrl) return;
		ctrl->RemoveFromSuperview();
		delete ctrl;
	};

	// 23 and 24 were deleted and replaced in iwd
	Window* SubCustomizeWindow;
	if (GameCheck::IsIWD1() || GameCheck::IsIWD2()) {
		SubCustomizeWindow = GemRB::LoadWindow(51, "GUIREC");
		deleteControl(SubCustomizeWindow, 3);
	} else {
		SubCustomizeWindow = GemRB::LoadWindow(23, "GUIREC");
		if (GameCheck::IsBG2OrEE()) {
			deleteControl(SubCustomizeWindow, 6);
		}
	}

	AddAlias(SubCustomizeWindow, "SUB_WIN", 0);

	Button* ClearButton = GetControl<Button>(SubCustomizeWindow, 5);
	if (GameCheck::IsBG2OrEE()) {
		SetText(ClearButton, ieStrRef(34881));
	} else {
		SetText(ClearButton, ieStrRef(18622));
	}

	Button* DoneButton = GetControl<Button>(SubCustomizeWindow, 1);
	SetText(DoneButton, ieStrRef(11973));

	if (GameCheck::IsIWD1() || GameCheck::IsIWD2()) {
		RevertButton = GetControl<Button>(SubCustomizeWindow, 6);
	} else {
		RevertButton = GetControl<Button>(SubCustomizeWindow, 3);
	}
	SetText(RevertButton, ieStrRef(2240));
	if (!Changed) {
		SetState(RevertButton, IE_GUI_BUTTON_DISABLED);
	}

	Button* CancelButton = GetControl<Button>(SubCustomizeWindow, 2);
	SetText(CancelButton, ieStrRef(13727));
	MakeEscape(CancelButton);

	// SubCustomizeWindow.ReplaceSubview(4, IE_GUI_TEXTAREA, "NORMAL")
	Control* old = GetControl(SubCustomizeWindow, 4);
	const Region frame = GetFrame(old);
	old->RemoveFromSuperview();
	delete old;
	TextArea* ta = CreateTextArea(SubCustomizeWindow, 4, frame, "NORMAL");
	SetFlags(ta, IE_GUI_TEXTAREA_EDITABLE, BitOp::OR);
	SetColor(ta, ColorWhitish, TA_COLOR_NORMAL);
	SetText(ta, BioStrRef);
	Focus(ta);

	OnPress(ClearButton, [ta](Control*) { ClearBiography(ta); });
	OnPress(DoneButton, [ta](Control*) { DoneBiographyWindow(ta); });
	OnPress(RevertButton, [ta](Control*) { RevertBiography(ta); });
	OnPress(CancelButton, [SubCustomizeWindow](Control*) { SubCustomizeWindow->Close(); });

	SubCustomizeWindow->DisplayModal(Window::ModalShadow::Gray);
}

void OpenExportWindow()
{
	// the window lists the exported characters (TextArea.ListResources) and Done writes one
	// (GemRB.SaveCharacter); both wait for the folder listing and the CRE writer
	RunPending("GUIRECCommon", "OpenExportWindow");
}

}
}
