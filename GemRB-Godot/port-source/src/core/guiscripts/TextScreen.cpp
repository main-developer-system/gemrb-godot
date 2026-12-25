// SPDX-FileCopyrightText: 2010 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts: TextScreen.py, the story text between chapters, in dreams and epilogues;
// with the GemRB bindings only it calls (GemRB_TextArea_SetChapterText).
#include "CharGen.h"
#include "GUIScripts.h"

#include "Button.h"
#include "Game.h"
#include "GameData.h"
#include "Interface.h"
#include "Playback.h"
#include "SClassID.h"
#include "TextArea.h"
#include "Window.h"

#include <algorithm>
#include <cstdlib>

namespace ie::gs {

using namespace GUIClasses;

namespace GemRB {
void UpdateVolume(int type); // GUIOPT.cpp
}

namespace GUIClasses {

// GemRB_TextArea_SetChapterText
static void SetChapterText(TextArea* ta, const String& text)
{
	if (!ta) return;
	ta->ClearText();

	// insert enough newlines to push the text offscreen
	const auto margins = ta->GetMargins();
	const int rowHeight = ta->LineHeight();
	const int h = ta->Frame().h - (margins.top + margins.bottom);
	const int w = ta->Frame().w - (margins.left + margins.right);
	const int newlines = CeilDiv(h, rowHeight);
	ta->AppendText(String(size_t(std::max(0, newlines - 1)), u'\n'));
	ta->AppendText(text);
	// append again (+1 since there may not be a trailing newline) after the chtext so it will scroll out of view
	ta->AppendText(String(size_t(newlines + 1), u'\n'));

	ta->SetFlags(View::IgnoreEvents, BitOp::OR);
	const int lines = ta->ContentHeight() / rowHeight;
	const float heightScale = 12.0f / float(rowHeight); // scale based on text size so smaller text scrolls more slowly
	const float widthScale = 640.0f / float(w); // scale based on width to become more slow as we get wider
	const float textSpeed = float(core->gamedata->GemRBIni().GetInt("resources", "TextScreenSpeed", 100));
	const int ticksPerLine = int(11.0f * heightScale * widthScale * textSpeed);
	ta->ScrollToY(-ta->ContentHeight(), ieDword(lines * ticksPerLine));
}

}

namespace TextScreen {

static constexpr int STR_TEXTSCREEN = 2;
static constexpr Color ColorWhitish { 215, 215, 215, 255 };

static WindowRef Screen;
static AutoTable::element_type::index_t Row = 1;
static std::string TableName;
static ieDword AmbientVolume = 0;

static void FindTextRow(const AutoTable& table)
{
	//this is still not the full implementation, but the original engine never used this stuff
	Row = table->GetRowIndex("DEFAULT");
	if (table->QueryFieldSigned<int>(Row, 1) == -1) {
		Row = table->GetRowIndex(core->GetGame()->Reputation >= 100 ? "GOOD_REPUTATION" : "BAD_REPUTATION");
	}
}

static void ToggleAmbients(bool state)
{
	if (state) {
		GemRB::SetVar("Volume Ambients", AmbientVolume);
	} else {
		AmbientVolume = GemRB::GetVar("Volume Ambients");
		GemRB::SetVar("Volume Ambients", 0);
	}
	GemRB::UpdateVolume(2); // GEM_SND_VOL_AMBIENTS
}

static void ReactivateGame()
{
	SetDisabled(GemRB::GetView("GAMEWIN"), false);
	ToggleAmbients(true);
	GemRB::GamePause(0, 3);

	if (TableName == "25ecred") {
		core->SetNextScript("QuitGame");
	}
}

static void EndTextScreen()
{
	if (Screen) {
		Screen.Close();
		GemRB::HardEndPL();
		core->GetAudioPlayback().StopSpeech();
	}
	ReactivateGame();
}

static void ReplayTextScreen()
{
	core->GetAudioPlayback().StopSpeech();

	AutoTable table = core->gamedata->LoadTable(ResRef(TableName));
	if (!table) return;
	auto count = table->GetColumnCount(Row);

	//hack for messy chapters.2da in IWD
	//note: iwd doesn't use TextScreen, only IncrementChapter
	if (GameCheck::IsIWD1() || GameCheck::IsIWD2()) {
		count = 2;
	}

	String text;
	for (decltype(count) i = 1; i < count; ++i) {
		// flag value of 14 = IE_STR_SOUND|IE_STR_SPEECH/GEM_SND_SPEECH|GEM_SND_QUEUE
		if (!GameCheck::IsGemRBDemo()) text += u"\n\n";
		text += GemRB::GetString(table->QueryFieldAsStrRef(Row, i), 14);
	}
	SetChapterText(GetControl<TextArea>(Screen.Get(), 2), text);
}

void StartTextScreen()
{
	// for easier development
	if (GameCheck::IsGemRBDemo() && GemRB::GetVar("SkipIntroVideos") && !GemRB::GetGameVar("completed")) {
		GemRB::GamePause(0, 3);
		return;
	}

	GemRB::GamePause(1, 3);
	ToggleAmbients(false);

	int ID = -1;
	std::string MusicName = "*";
	std::string Message = "17556"; // default: Paused for chapter text
	TableName = GemRB::GetGameString(STR_TEXTSCREEN);

	//iwd2/bg2 has no separate music
	if (GameCheck::IsIWD1()) {
		MusicName = TableName.empty() ? "chap0" : "chap1";
		TableName = "chapters";
	} else if (GameCheck::IsIWD2()) {
		TableName = "chapters";
	} else if (GameCheck::IsGemRBDemo()) {
		//TODO: set MusicName
		TableName = "chapters";
		Message = "*";
	}

	if (TableName.empty()) {
		EndTextScreen();
		return;
	}

	if (GemRB::HasResource("textscrn", IE_2DA_CLASS_ID, true)) {
		if (AutoTable textTable = core->gamedata->LoadTable("textscrn", true)) {
			const auto txtRow = textTable->GetRowIndex(std::string_view(TableName));
			if (txtRow != TableMgr::npos) {
				ID = textTable->QueryFieldSigned<int>(txtRow, 0);
				MusicName = textTable->QueryField(txtRow, 1);
				Message = textTable->QueryField(txtRow, 2);
			}
		}
	}

	if (Message != "*") {
		GemRB::DisplayString(ieStrRef(std::atoi(Message.c_str())), ColorRed);
	}

	AutoTable table = core->gamedata->LoadTable(ResRef(TableName));
	if (!table) { // GemRB's script stops with an error here and leaves the game paused
		EndTextScreen();
		return;
	}
	std::string LoadPic;
	unsigned int chapter = 0;
	if (GameCheck::IsBG2OrEE()) {
		LoadPic = table->QueryDefault();
		if (!LoadPic.empty() && LoadPic[0] == '*') { // BG2 epilogues
			ID = 63;
			LoadPic.erase(std::remove(LoadPic.begin(), LoadPic.end(), '*'), LoadPic.end());
		} else {
			ID = 62;
		}
	} else if (ID == -1) {
		//default: try to determine ID from current chapter
		ID = int(GemRB::GetGameVar("CHAPTER") & 0x7fffffff);
		chapter = unsigned(ID) + 1;
	}

	// Textscreen should always stop currently playing music before starting
	// to play any chapter music.
	GemRB::HardEndPL();

	if (MusicName != "*") {
		GemRB::LoadMusicPL((MusicName + ".mus").c_str());
	}

	Window* window = GemRB::LoadWindow(ScriptingId(ID), "GUICHAP");
	Screen = window;
	SetWindowAction(window, [](Window*) { ReactivateGame(); }, Window::Closed);
	TextArea* textArea = GetControl<TextArea>(window, 2);
	SetFlags(textArea, IE_GUI_VIEW_IGNORE_EVENTS, BitOp::OR);
	SetColor(textArea, ColorWhitish, TA_COLOR_INITIALS);

	SetDisabled(GemRB::GetView("GAMEWIN"), true);

	if (GameCheck::IsBG1OrEE()) {
		// these suckers couldn't use a fixed row
		FindTextRow(table);
	} else if (GameCheck::IsBG2OrEE()) {
		FindTextRow(table);
		if (LoadPic == "NONE") { // (at least) tutu tries to load a nonexisting image
			LoadPic.clear();
		}
		if (!LoadPic.empty()) {
			if (ID == 63) {
				//only for BG2 epilogue windows
				Button* picButton = GetControl<Button>(window, 4);
				SetPicture(picButton, GemRB::GetSprite(ResRef(LoadPic)));
				SetState(picButton, IE_GUI_BUTTON_LOCKED);
			} else {
				SetBackground(window, ResRef(LoadPic));
			}
		}
	} else {
		Row = chapter;
	}

	//caption
	//don't display the fake -1 string (No caption in toscst.2da)
	const int caption = table->QueryFieldSigned<int>(Row, 0); // "NONE" reads as 0
	Control* label = GetControl(window, 0x10000000);
	if (label && caption > 0) {
		SetText(label, ieStrRef(caption));
	}

	//done
	Button* button = GetControl<Button>(window, 0);
	SetText(button, ieStrRef(GameCheck::IsGemRBDemo() ? 84 : 11973));
	OnPress(button, [](Control*) { EndTextScreen(); });
	MakeDefault(button);

	//replay
	button = GetControl<Button>(window, 3);
	SetText(button, ieStrRef(GameCheck::IsGemRBDemo() ? 85 : 16510));
	OnPress(button, [](Control*) { ReplayTextScreen(); });

	//if this was opened from somewhere other than game control close that window
	GUICommonWindows::CloseTopWindow();

	window->DisplayModal(Window::ModalShadow::None);

	ReplayTextScreen();
}

}

}
