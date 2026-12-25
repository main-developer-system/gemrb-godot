// SPDX-FileCopyrightText: 2011 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/GUIRECCommon.py: the customize window, the voice, AI script and export
// windows and the biography editor. The stats helpers and the biography viewer are in
// GUIREC.cpp, the portrait and colour windows in CharGenLooks.cpp.
#include "GUIScripts.h"
#include "CharGen.h"
#include "GUIDefines.h"

#include "Button.h"
#include "Interface.h"
#include "TextArea.h"
#include "Window.h"
#include "ie_stats.h"

#include <array>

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
static void OpenSoundWindow();
static void OpenScriptWindow();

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
	OnPress(SoundButton, [](Control*) { OpenSoundWindow(); });
	OnPress(ScriptButton, [](Control*) { OpenScriptWindow(); });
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

// ---- the voice window ----

// the available sounds
static constexpr std::array<const char*, 31> SoundSequence = {
	"a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l",
	"m", "s", "t", "u", "v", "_", "x", "y", "z", "0", "1", "2",
	"3", "4", "5", "6", "7", "8", "9"
};
static constexpr std::array<const char*, 31> SoundSequenceIWD = {
	"01", "02", "03", "04", "05", "06", "07", "08", "09", "10", "11", "12",
	"13", "14", "15", "16", "17", "18", "19", "20", "21", "22", "23", "24",
	"25", "26", "27", "28", "29", "30", "31"
};
// two bg1 default soundsets and nothing else
static constexpr std::array<const char*, 13> SoundSequence2 = { "03", "08", "09", "10", "11", "17", "18", "19", "20", "21", "22", "38", "39" };
static size_t SoundIndex = 0;
static WindowRef SubWindow; // the voice or script window
static String OldVoiceSet;

static std::string ChosenVoice(const std::string& voice)
{
	const int pc = GemRB::GameGetSelectedPCSingle();
	return GUICommon::OverrideDefaultVoiceSet(GemRB::GetPlayerStat(pc, IE_SEX), voice);
}

static void PlaySoundPressed(Control*)
{
	const std::string voice = MBStringFromString(GetControl(SubWindow.Get(), 5)->QueryText());
	const bool iwd = GameCheck::IsIWD1() || GameCheck::IsIWD2();
	std::vector<std::string> sequence(SoundSequence.begin(), SoundSequence.end());
	if (iwd) {
		sequence.assign(SoundSequenceIWD.begin(), SoundSequenceIWD.end());
	} else if (voice == "default" && GameCheck::IsBG1()) {
		// GemRB uses these in BG2 too, where the default is an ordinary set without such lines
		sequence.assign(SoundSequence2.begin(), SoundSequence2.end());
	}

	std::string VoiceSet = ChosenVoice(voice);
	const int pc = GemRB::GameGetSelectedPCSingle();
	if (iwd) {
		GemRB::SetPlayerSound(pc, StringFromUtf8(VoiceSet));
		VoiceSet = MBStringFromString(GemRB::GetPlayerSound(pc, true));
	}

	// play the next line the set has. GemRB steps once more after finding it, so it can
	// land on a line that is missing and stay silent
	for (size_t i = 0; i < sequence.size(); i++) {
		const std::string line = VoiceSet + sequence[SoundIndex % sequence.size()];
		SoundIndex = (SoundIndex + 1) % sequence.size();
		if (!GemRB::HasResource(ResRef(line), IE_WAV_CLASS_ID, true)) continue;
		GemRB::PlaySound(line.c_str(), ("CHARACT" + std::to_string(pc - 1)).c_str());
		return;
	}
}

static void OpenSoundWindow()
{
	const int pc = GemRB::GameGetSelectedPCSingle();
	OldVoiceSet = GemRB::GetPlayerSound(pc);
	Window* win = GemRB::LoadWindow(20, "GUIREC");
	SubWindow = win;
	AddAlias(win, "SUB_WIN", 0);

	TextArea* VoiceList = GetControl<TextArea>(win, 5);
	const std::vector<String> Voices = ListResources(VoiceList, DIRECTORY_CHR_SOUNDS);

	// add "default" voice
	// bg1: mainm and mainf
	// bg2: last item in the list: female4/male005
	// iwds: n/a
	GUICommon::AddDefaultVoiceSet(VoiceList, Voices);
	const size_t DefaultAdded = GameCheck::IsBG1() || GameCheck::IsBG2OrEE() ? 1 : 0;

	// find the index of the current voice and preselect it
	size_t selected = 0; // "default"
	const ResRef current(MBStringFromString(OldVoiceSet));
	for (size_t i = 0; i < Voices.size(); i++) {
		if (ResRef(MBStringFromString(Voices[i])) == current) selected = i + DefaultAdded;
	}
	SetVarAssoc(VoiceList, "Selected", Control::value_t(selected));

	Button* PlayButton = GetControl<Button>(win, 7);
	SetText(PlayButton, ieStrRef(17318));
	SetText(GetControl(win, 8), ieStrRef(11315));
	Button* DoneButton = GetControl<Button>(win, 10);
	SetText(DoneButton, ieStrRef(11973));
	MakeDefault(DoneButton);
	Button* CancelButton = GetControl<Button>(win, 11);
	SetText(CancelButton, ieStrRef(13727));
	MakeEscape(CancelButton);

	OnPress(PlayButton, PlaySoundPressed);
	OnPress(DoneButton, [](Control*) {
		const std::string voice = MBStringFromString(GetControl(SubWindow.Get(), 5)->QueryText());
		GemRB::SetPlayerSound(GemRB::GameGetSelectedPCSingle(), StringFromUtf8(ChosenVoice(voice)));
		SubWindow.Close();
	});
	OnPress(CancelButton, [](Control*) {
		GemRB::SetPlayerSound(GemRB::GameGetSelectedPCSingle(), OldVoiceSet);
		SubWindow.Close();
	});

	win->DisplayModal(Window::ModalShadow::Gray);
}

// ---- the AI script window ----

struct ScriptOption {
	std::string script;
	String text;
};
static std::vector<ScriptOption> ScriptOptions; // by index in the list

static void ReadScriptOptions(TextArea* ta)
{
	const std::vector<String> scripts = ListResources(ta, DIRECTORY_CHR_SCRIPTS);
	AutoTable ScriptsTable = Cell::Load("SCRPDESC");

	// prepend the entry for none.bs manually, so we preserve the display order
	ScriptOptions.assign(1, { "none", u"None\n" });
	for (const String& file : scripts) {
		const std::string script = MBStringFromString(file);
		// the table's row, whatever the case of either name
		const auto row = ScriptsTable->GetRowIndex(script);
		if (row == Table2DA::npos) {
			// custom
			GemRB::SetToken("script", file);
			ScriptOptions.push_back({ script, GemRB::GetString(ieStrRef(17167)) + u"\n" });
			continue;
		}
		GemRB::SetToken("script", StringFromUtf8(ScriptsTable->GetRowName(row)));
		String text = Cell::Ref(ScriptsTable, row, 0);
		if (text.empty()) continue; // none
		String desc = Cell::Ref(ScriptsTable, row, 1);
		TrimString(desc);
		if (!desc.empty()) text += u" " + desc;
		ScriptOptions.push_back({ script, text + u"\n\n" });
	}

	std::vector<String> lines;
	for (const ScriptOption& option : ScriptOptions) lines.push_back(option.text);
	SetOptions(ta, lines);
}

static void OpenScriptWindow()
{
	Window* win = GemRB::LoadWindow(11, "GUIREC");
	SubWindow = win;
	AddAlias(win, "SUB_WIN", 0);

	TextArea* ScriptTextArea = GetControl<TextArea>(win, 2);
	ReadScriptOptions(ScriptTextArea);

	const int pc = GemRB::GameGetSelectedPCSingle();
	const auto script = GemRB::GetPlayerScript(pc);
	size_t selected = 0;
	for (size_t i = 0; script && i < ScriptOptions.size(); i++) {
		if (ResRef(ScriptOptions[i].script) == *script) {
			selected = i;
			break;
		}
	}

	OnSelect(ScriptTextArea, [](Control* ta) {
		const size_t idx = size_t(GetValue(ta));
		if (idx < ScriptOptions.size()) SetText(GetControl(SubWindow.Get(), 4), ScriptOptions[idx].text);
	});
	SetVarAssoc(ScriptTextArea, "Selected", Control::value_t(selected));

	Button* DoneButton = GetControl<Button>(win, 5);
	SetText(DoneButton, ieStrRef(11973));
	MakeDefault(DoneButton);
	Button* CancelButton = GetControl<Button>(win, 6);
	SetText(CancelButton, ieStrRef(13727));
	MakeEscape(CancelButton);

	OnPress(DoneButton, [](Control*) {
		const size_t idx = size_t(GemRB::GetVar("Selected"));
		if (idx < ScriptOptions.size()) {
			GemRB::SetPlayerScript(GemRB::GameGetSelectedPCSingle(), ResRef(ScriptOptions[idx].script));
		}
		SubWindow.Close();
	});
	OnPress(CancelButton, [](Control*) { SubWindow.Close(); });

	win->DisplayModal(Window::ModalShadow::Gray);
}

// ---- the export window ----

static WindowRef ExportWindow;

static String ExportName()
{
	return GetControl(ExportWindow.Get(), 6)->QueryText();
}

void OpenExportWindow()
{
	Window* win = GemRB::LoadWindow(13, "GUIREC");
	ExportWindow = win;

	SetText(GetControl(win, 2), ieStrRef(10962));
	ListResources(GetControl<TextArea>(win, 0), DIRECTORY_CHR_EXPORTS);

	Button* DoneButton = GetControl<Button>(win, 4);
	SetText(DoneButton, ieStrRef(11973));
	SetState(DoneButton, IE_GUI_BUTTON_DISABLED);
	Button* CancelButton = GetControl<Button>(win, 5);
	SetText(CancelButton, ieStrRef(13727));
	MakeEscape(CancelButton);
	Control* NameField = GetControl(win, 6);

	OnPress(DoneButton, [](Control*) {
		// save file under name from EditControl
		GemRB::SaveCharacter(GemRB::GameGetSelectedPCSingle(), MBStringFromString(ExportName()));
		ExportWindow.Close();
	});
	OnPress(CancelButton, [](Control*) { ExportWindow.Close(); });
	OnChange(NameField, [](Control*) {
		SetState(GetControl<Button>(ExportWindow.Get(), 4), ExportName().empty() ? IE_GUI_BUTTON_DISABLED : IE_GUI_BUTTON_ENABLED);
	});
	win->DisplayModal(Window::ModalShadow::Gray);
	Focus(NameField);
}

}
}
