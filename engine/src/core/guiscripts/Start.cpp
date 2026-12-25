// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/bg2: Start.py (the SoA/ToB choice), Start2.py (the main menu), StartOpt.py
// (its options), LoadScreen.py and DemoEnd.py; with the GemRB bindings they call.
#include "GUIScripts.h"

#include "Button.h"
#include "GameData.h"
#include "Interface.h"
#include "Label.h"
#include "Log.h"
#include "MusicMgr.h"
#include "Progressbar.h"
#include "SClassID.h"
#include "Window.h"

#include <cstdlib>

namespace ie::gs {

using namespace GUIClasses;

namespace GemRB {
// GemRB_SetMasterScript
void SetMasterScript(const ResRef& script, const ResRef& worldmap1, const ResRef& worldmap2)
{
	core->GlobalScript = script;
	core->WorldMapName[0] = worldmap1;
	core->WorldMapName[1] = worldmap2;
	core->UpdateMasterScript();
}

// GemRB_LoadMusicPL
void LoadMusicPL(const char* playlist, bool hardEnd)
{
	if (auto music = core->GetMusicMgr()) music->SwitchPlayList(ieVariable(playlist), hardEnd);
}

// GemRB_Quit
void Quit()
{
	core->QuitFlag |= QF_EXITGAME;
}
}

static void VersionLabel(Window* window, const Region& frame)
{
	Label* label = CreateLabel(window, 0x0fff0000, frame, "REALMS", u"", IE_FONT_SINGLE_LINE | IE_FONT_ALIGN_CENTER);
	SetText(label, String(GemRB::Version));
}

// Start2.py and StartOpt.py put it at the bottom of the window
static Region VersionFrame()
{
	if (GameCheck::IsBG2EE()) {
		return Region(0, GemRB::GetSystemVariable(SV_HEIGHT) - 100, GemRB::GetSystemVariable(SV_WIDTH), 30);
	} else if (GameCheck::IsBGEE()) {
		return Region(0, GemRB::GetSystemVariable(SV_HEIGHT) - 55, GemRB::GetSystemVariable(SV_WIDTH), 30);
	}
	return Region(0, 450, 640, 30);
}

static void NextScript(const char* script)
{
	core->SetNextScript(script);
}

// ---- Start.py: ToB start window, precedes the SoA window ----
namespace Start {

static bool skipVideos = false;

static void RunStart2(bool isTOB)
{
	ieDword skipIntro = GemRB::GetVar("SeenIntroVideos");
	if (isTOB) {
		GemRB::SetMasterScript("BALDUR25", "WORLDM25");
		GemRB::SetVar("oldgame", 0);
		if (!skipVideos && (skipIntro & 2) == 0) {
			core->PlayMovie("INTRO");
			skipIntro |= 2;
		}
		GemRB::LoadMusicPL("ThemeT.mus", true);
	} else if (GameCheck::IsBGEE()) {
		GemRB::SetMasterScript("BALDUR", "WORLDMAP");
		GemRB::SetVar("oldgame", 1);
		if (!skipVideos && (skipIntro & 2) == 0) {
			core->PlayMovie("INTRO");
			skipIntro |= 2;
		}
		GemRB::LoadMusicPL("oldthm.mus");
	} else {
		GemRB::SetMasterScript("BALDUR", "WORLDMAP");
		GemRB::SetVar("oldgame", 1);
		if (!skipVideos && (skipIntro & 4) == 0) {
			core->PlayMovie("INTRO15F");
			skipIntro |= 4;
		}
		GemRB::LoadMusicPL("Theme.mus", true);
	}

	GemRB::SetVar("SeenIntroVideos", skipIntro);
	if (GameCheck::IsBG2Demo()) {
		core->SetFeature(GFFlags::ALL_STRINGS_TAGGED);
	}

	NextScript("Start2");
}

static void RunStartEE()
{
	Window* StartWindow = GemRB::LoadWindow(11, "START");
	VersionLabel(StartWindow, Region(0, 0, 1024, 30));

	AutoTable MusicTable = core->gamedata->LoadTable("songlist");
	if (MusicTable) GemRB::LoadMusicPL(MusicTable->QueryField("33", "RESOURCE").c_str(), true);

	core->GetTokenDictionary()["SaveDir"] = u"save";

	Button* soaButton = GetControl<Button>(StartWindow, 1);
	OnPress(soaButton, [](Control*) { RunStart2(false); });
	Button* tobButton = GetControl<Button>(StartWindow, 2);
	OnPress(tobButton, [](Control*) { RunStart2(true); });
	Button* bp2Button = GetControl<Button>(StartWindow, 3);

	for (Button* btn : { soaButton, tobButton, bp2Button }) {
		OnMouseEnter(btn, [](Control* b) { SetState(static_cast<Button*>(b), IE_GUI_BUTTON_FAKEPRESSED); });
		OnMouseLeave(btn, [](Control* b) { SetState(static_cast<Button*>(b), IE_GUI_BUTTON_ENABLED); });
	}

	// leftmost, Credits, button is missing from the chu
	Button* OptButton = GetControl<Button>(StartWindow, 4);
	SetText(OptButton, ieStrRef(13905));
	OnPress(OptButton, [](Control*) { NextScript("StartOpt"); });

	Button* ExitButton = GetControl<Button>(StartWindow, 5);
	SetText(ExitButton, ieStrRef(13731));
	OnPress(ExitButton, [](Control*) { GemRB::Quit(); });
	MakeEscape(ExitButton);
}

static void RunStartBG1EE()
{
	Window* StartWindow = GemRB::LoadWindow(7, "START");
	VersionLabel(StartWindow, Region(640, 35, 100, 25));

	// not implemented yet (tutorial, pit, credits, DLCs)
	for (ScriptingId btnId : { 3, 6, 9, 11 }) {
		SetState(GetControl<Button>(StartWindow, btnId), IE_GUI_BUTTON_LOCKED);
	}

	SetText(GetControl(StartWindow, 6), ieStrRef(24338)); // tutorial
	SetText(GetControl(StartWindow, 3), ieStrRef(24410)); // credits

	Button* ExitButton = GetControl<Button>(StartWindow, 4);
	SetText(ExitButton, ieStrRef(13731));
	OnPress(ExitButton, [](Control*) { GemRB::Quit(); });
	MakeEscape(ExitButton);

	Button* MainMenuButton = GetControl<Button>(StartWindow, 2);
	SetText(MainMenuButton, ieStrRef(16509));
	OnPress(MainMenuButton, [](Control*) { RunStart2(false); });

	SetText(GetControl(StartWindow, 5), ieStrRef(24630));
	SetText(GetControl(StartWindow, 1), ieStrRef(24347));
	SetText(GetControl(StartWindow, 0), ieStrRef(24346));

	SetPicture(GetControl<Button>(StartWindow, 9), GemRB::GetSprite("DLCDN"));

	GemRB::LoadMusicPL("oldthm.mus");
}

void OnLoad()
{
	skipVideos = GemRB::GetVar("SkipIntroVideos") != 0;
	if (!skipVideos && !GemRB::GetVar("SeenIntroVideos")) {
		// There may be differences between OS-native versions
		if (GameCheck::IsAnyEE()) {
			core->PlayMovie("logo");
		} else {
			core->PlayMovie("BISLOGO");
			core->PlayMovie("BWDRAGON");
			core->PlayMovie("WOTC");
		}
		// don't replay the intros on subsequent reentries
		GemRB::SetVar("SeenIntroVideos", 1);
	}

	// EE BG1 menu
	if (GameCheck::IsBGEE()) {
		RunStartBG1EE();
		return;
	}

	// if not detected ToB, we go right to the main SoA menu
	if (!GameCheck::HasTOB()) {
		RunStart2(false);
		return;
	}

	// if EE, show the SoA / ToB / BP2 menu
	if (GameCheck::IsBG2EE()) {
		RunStartEE();
		return;
	}

	// SoA / ToB choice
	Window* StartWindow = GemRB::LoadWindow(7, "START");
	VersionLabel(StartWindow, Region(0, 0, 640, 30));

	SetText(GetControl(StartWindow, 0), ieStrRef(73245));
	SetText(GetControl(StartWindow, 1), ieStrRef(73246));
	Button* SoAButton = GetControl<Button>(StartWindow, 2);
	SetText(SoAButton, ieStrRef(73247));
	Button* ToBButton = GetControl<Button>(StartWindow, 3);
	SetText(ToBButton, ieStrRef(73248));
	Button* ExitButton = GetControl<Button>(StartWindow, 4);
	SetText(ExitButton, ieStrRef(13731));
	MakeEscape(ExitButton);
	OnPress(SoAButton, [](Control*) { RunStart2(false); });
	OnPress(ToBButton, [](Control*) { RunStart2(true); });
	OnPress(ExitButton, [](Control*) { GemRB::Quit(); });
	Focus(StartWindow);
	GemRB::LoadMusicPL("ThemeT.mus");
}

}

// ---- Start2.py: the main menu ----
namespace Start2 {

static Window* StartWindow()
{
	return GemRB::GetView<Window>("START2");
}

static void Restart()
{
	if (Window* win = StartWindow()) win->Close();
	NextScript("Start2"); // can't just call OnLoad because that won't destroy the existing variables
}

static void SetPlayMode()
{
	GemRB::SetVar("PlayMode", GemRB::GetVar("oldgame") == 0 ? 2 : 0);
}

static void LoadSingle()
{
	SetPlayMode();
	NextScript("GUILOAD");
}

static void NewSingle()
{
	SetPlayMode();
	GemRB::SetVar("Slot", 1);
	GemRB::LoadGame(nullptr, 0);
	NextScript("CharGen");
}

static void ImportGame()
{
	//now this is tricky, we need to load old games, but set up the expansion
	GemRB::SetVar("PlayMode", 0);
	NextScript("GUILOAD");
}

static void PlayPress()
{
	GemRB::SetVar("PlayMode", 1); //tutorial
	GemRB::SetVar("Slot", 1);
	GemRB::LoadGame(nullptr, 0);
	NextScript("CharGen");
}

static void Tutorial()
{
	//tutorial subwindow
	Window* TutorialWindow = GemRB::LoadWindow(5, "START");
	SetText(GetControl(TutorialWindow, 1), ieStrRef(44200));
	Button* CancelButton = GetControl<Button>(TutorialWindow, 11);
	Button* PlayButton = GetControl<Button>(TutorialWindow, 10);
	SetText(CancelButton, ieStrRef(13727));
	SetText(PlayButton, ieStrRef(33093));
	OnPress(PlayButton, [](Control*) { PlayPress(); });
	OnPress(CancelButton, [TutorialWindow](Control*) { TutorialWindow->Close(); });
	MakeDefault(PlayButton);
	MakeEscape(CancelButton);
	TutorialWindow->DisplayModal(Window::ModalShadow::None);
}

static void SinglePlayerPress()
{
	Window* window = StartWindow();

	Button* SinglePlayerButton = GetControl<Button>(window, 0);
	SetText(SinglePlayerButton, ieStrRef(13728));
	OnPress(SinglePlayerButton, [](Control*) { NewSingle(); });

	Button* MultiPlayerButton = GetControl<Button>(window, 1);
	SetText(MultiPlayerButton, ieStrRef(13729));
	OnPress(MultiPlayerButton, [](Control*) { LoadSingle(); });
	SetState(MultiPlayerButton, IE_GUI_BUTTON_ENABLED);

	if (!GameCheck::IsBG2Demo()) {
		Button* button = GetControl<Button>(window, 2);
		if (GemRB::GetVar("oldgame") == 1) {
			OnPress(button, [](Control*) { Tutorial(); });
			SetText(button, ieStrRef(33093));
		} else {
			OnPress(button, [](Control*) { ImportGame(); });
			SetText(button, ieStrRef(71175));
		}
	}

	Button* ExitButton = GetControl<Button>(window, 3);
	SetText(ExitButton, ieStrRef(15416));
	OnPress(ExitButton, [](Control*) { Restart(); });

	Button* OptionsButton = GetControl<Button>(window, 4);
	SetText(OptionsButton, u"");
	SetState(OptionsButton, IE_GUI_BUTTON_DISABLED);

	Button* BackButton = GetControl<Button>(window, 5);
	SetText(BackButton, u"");
	SetState(BackButton, IE_GUI_BUTTON_DISABLED);
}

static void ExitPress()
{
	//quit subwindow
	Window* QuitWindow = GemRB::LoadWindow(3, "START");
	const Region frame = GetFrame(QuitWindow);
	SetPos(QuitWindow, frame.x - 3, frame.y + 12);
	SetText(GetControl(QuitWindow, 0), ieStrRef(19532));
	Button* CancelButton = GetControl<Button>(QuitWindow, 2);
	Button* ConfirmButton = GetControl<Button>(QuitWindow, 1);
	SetText(CancelButton, ieStrRef(13727));
	SetText(ConfirmButton, ieStrRef(15417));
	OnPress(ConfirmButton, [](Control*) { GemRB::Quit(); });
	OnPress(CancelButton, [QuitWindow](Control*) { QuitWindow->Close(); });
	MakeDefault(ConfirmButton);
	MakeEscape(CancelButton);
}

void OnLoad()
{
	Window* window = GemRB::LoadWindow(0, "START");
	AddAlias(window, "START2");

	if (GameCheck::HasTOB() && GemRB::GetVar("oldgame") == 1 && !GameCheck::IsBG2EE()) {
		SetBackground(window, "STARTOLD");
	}

	Button* SinglePlayerButton = GetControl<Button>(window, 0);
	Button* ExitButton = GetControl<Button>(window, 3);
	Button* OptionsButton = GetControl<Button>(window, 4);
	Button* MultiPlayerButton = GetControl<Button>(window, 1);
	Button* MoviesButton = GetControl<Button>(window, 2);
	Button* BackButton = GetControl<Button>(window, 5);

	Button* Title = GetControl<Button>(window, 6);
	Button* Logo = GetControl<Button>(window, 7);
	if (Logo) {
		// should be 2 for bp
		const int frame = GemRB::GetVar("oldgame") ? 0 : 1;
		SetSprites(Title, "title", 0, frame, frame, 0, 0);
		SetSprites(Logo, "biglogo", 0, frame, frame, 0, 0);
		if (frame == 1) { // both tob and bp logos are shorter and not centered bams
			const Region btnFrame = GetFrame(Logo);
			SetPos(Logo, btnFrame.x, btnFrame.y + 70);
		}
	}

	VersionLabel(window, VersionFrame());

	if (GameCheck::HasTOB()) {
		SetState(BackButton, IE_GUI_BUTTON_ENABLED);
		SetText(BackButton, ieStrRef(15416));
	} else {
		SetState(BackButton, IE_GUI_BUTTON_DISABLED);
		SetText(BackButton, u"");
	}
	SetState(SinglePlayerButton, IE_GUI_BUTTON_ENABLED);
	SetState(ExitButton, IE_GUI_BUTTON_ENABLED);
	SetState(OptionsButton, IE_GUI_BUTTON_ENABLED);

	SetState(MultiPlayerButton, IE_GUI_BUTTON_DISABLED);
	if (GameCheck::IsBG2Demo()) {
		SetState(MoviesButton, IE_GUI_BUTTON_DISABLED);
	} else {
		SetText(MultiPlayerButton, ieStrRef(15414)); // MultiPlayerPress does nothing

		SetState(MoviesButton, IE_GUI_BUTTON_ENABLED);
		SetText(MoviesButton, ieStrRef(15415));
		OnPress(MoviesButton, [](Control*) { NextScript("GUIMOVIE"); });
	}
	SetText(SinglePlayerButton, ieStrRef(15413));
	SetText(ExitButton, ieStrRef(15417));
	SetText(OptionsButton, ieStrRef(13905));
	OnPress(SinglePlayerButton, [](Control*) { SinglePlayerPress(); });
	OnPress(ExitButton, [](Control*) { ExitPress(); });
	OnPress(OptionsButton, [](Control*) { NextScript("StartOpt"); });
	OnPress(BackButton, [window](Control*) { window->Close(); });
	MakeEscape(ExitButton);
	Focus(window);

	core->GetTokenDictionary()["SaveDir"] = u"save";
}

}

// ---- StartOpt.py ----
namespace StartOpt {

void OnLoad()
{
	Window* OptionsWindow = GemRB::LoadWindow(13, "GUIOPT");
	if (GameCheck::HasTOB() && GemRB::GetVar("oldgame") == 1) {
		SetBackground(OptionsWindow, "STARTOLD");
	}

	VersionLabel(OptionsWindow, VersionFrame());

	Button* SoundButton = GetControl<Button>(OptionsWindow, 8);
	Button* GameButton = GetControl<Button>(OptionsWindow, 9);
	Button* GraphicButton = GetControl<Button>(OptionsWindow, 7);
	Button* BackButton = GetControl<Button>(OptionsWindow, 11);

	Region frame = GetFrame(SoundButton);
	if (GameCheck::IsAnyEE()) {
		Button* MoviesButton = GetControl<Button>(OptionsWindow, 12);
		SetText(MoviesButton, ieStrRef(15415));
		OnPress(MoviesButton, [](Control*) { NextScript("GUIMOVIE"); });

		if (GameCheck::IsBG2EE()) {
			if (Control* extra = GetControl(OptionsWindow, 15)) {
				extra->RemoveFromSuperview();
				delete extra;
			}
		}
		GUIOPTExtra::AddGemRBOptionsButton(OptionsWindow, frame, 0, 80, "STARTMBT", 1);
	} else if (GameCheck::IsBG2()) {
		frame.w -= 25;
		GUIOPTExtra::AddGemRBOptionsButton(OptionsWindow, frame, 0, 50, "GMPCONNC", 2);
	}

	for (Button* btn : { SoundButton, GameButton, GraphicButton, BackButton }) {
		SetState(btn, IE_GUI_BUTTON_ENABLED);
	}
	SetText(SoundButton, ieStrRef(17164));
	SetText(GameButton, ieStrRef(17165));
	SetText(GraphicButton, ieStrRef(17162));
	SetText(BackButton, ieStrRef(12896));

	OnPress(SoundButton, [](Control*) { GUIOPT::OpenAudioOptionsWindow(); });
	OnPress(GameButton, [](Control*) { GUIOPT::OpenGameplayOptionsWindow(); });
	OnPress(GraphicButton, [](Control*) { GUIOPT::OpenVideoOptionsWindow(); });
	OnPress(BackButton, [OptionsWindow](Control*) { OptionsWindow->Close(); });
	MakeEscape(BackButton);
	Focus(OptionsWindow);
}

}

// ---- LoadScreen.py ----
namespace LoadScreen {

static void EndLoadScreen(ieStrRef HintStr)
{
	if (TextArea* TMessageTA = GemRB::GetView<TextArea>("MsgSys", 0)) {
		TMessageTA->AppendText(u"[p][color=f1f28d]" + GemRB::GetString(HintStr) + u"[/color][/p]\n");
	}

	Window* LoadScreen = GemRB::GetView<Window>("LOADWIN");
	if (!LoadScreen) return;
	if (GameCheck::IsBG2Demo()) {
		SetBAM(GetControl<Button>(LoadScreen, 3), "COADCNTR", 1, 0);
	}

	SetWindowAction(LoadScreen, [](Window*) { GemRB::GamePause(0, 0); }, Window::Closed);
	core->SetTimer([]() {
		if (Window* win = GemRB::GetView<Window>("LOADWIN")) win->Close();
	}, 500, 0);
}

void StartLoadScreen()
{
	Window* LoadScreen = GemRB::LoadWindow(0, "guils");
	AddAlias(LoadScreen, "LOADWIN", 0, true);

	AutoTable Table = core->gamedata->LoadTable(GameCheck::HasTOB() ? "loadh25" : "loadhint");
	ieStrRef HintStr = ieStrRef::INVALID;
	if (Table) {
		const int row = GemRB::Roll(1, int(Table->GetRowCount()) - 1, 0);
		HintStr = ieStrRef(std::strtol(Table->QueryField(row, 0).c_str(), nullptr, 0));
	}

	Control* Bar = GetControl(LoadScreen, 0);
	AddAlias(Bar, "LOAD_PROG", 0, true);
	SetVarAssoc(Bar, "Progress", 0);
	SetAction(Bar, [HintStr](Control*) { EndLoadScreen(HintStr); }, Progressbar::Action::EndReached);

	// original has no load screen, just use own simple one instead
	if (GameCheck::IsBGEE()) {
		return;
	}

	Button* Middle = GetControl<Button>(LoadScreen, 3);
	const ieDword Progress = GemRB::GetVar("Progress");

	if (!GameCheck::IsBG2Demo() && !GameCheck::IsBG2EE()) {
		std::string LoadPic = GemRB::GetGameString(0 /* STR_LOADMOS */);
		if (LoadPic.empty()) {
			//the addition of 1 is not an error, bg2 loadpic resrefs are GTRSK002-GTRSK006
			LoadPic = "GTRSK00" + std::to_string(GemRB::Roll(1, 5, 1));
		}
		SetPicture(Middle, GemRB::GetSprite(ResRef(LoadPic)));
	} else if (!GameCheck::IsBG2EE()) {
		// the "quiet" frame first, the "flaming" frame at the end
		SetBAM(Middle, "COADCNTR", Progress ? 1 : 0, 0);
	}

	SetText(GetControl(LoadScreen, 2), HintStr);

	LoadScreen->DisplayModal(Window::ModalShadow::None);
}

}

// ---- QuitGame.py ----
namespace QuitGame {

void OnLoad()
{
	GemRB::QuitGame();
	if (int(GemRB::GetVar("QuitGame3")) == -1) {
		core->SetNextScript("DemoEnd");
	} else {
		core->SetNextScript("Start");
	}
}

}

// ---- DemoEnd.py ----
namespace DemoEnd {

static size_t Picture = 0;

static void ShowPicture(Window* window)
{
	AutoTable Table = core->gamedata->LoadTable("splashsc");
	if (!Table || Table->GetRowCount() <= Picture) {
		NextScript("Start");
		return;
	}
	SetPicture(GetControl<Button>(window, 0), GemRB::GetSprite(ResRef(Table->QueryField(Picture, 0))));
}

void OnLoad()
{
	Window* window = GemRB::LoadWindow(0, "demoend");
	Picture = 0;
	Button* button = GetControl<Button>(window, 0);
	SetFlags(button, IE_GUI_BUTTON_NO_IMAGE | IE_GUI_BUTTON_PICTURE, BitOp::SET);
	MakeDefault(button);
	SetState(button, IE_GUI_BUTTON_LOCKED);
	OnPress(button, [window](Control*) {
		Picture++;
		ShowPicture(window);
	});
	ShowPicture(window);
	Focus(window);
}

}
}
