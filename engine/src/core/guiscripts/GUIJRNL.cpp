// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/bg2/GUIJRNL.py: the journal (quests, done quests, journal, user notes,
// chapters, sorting, adding notes), with the GemRB journal calls it uses.
#include "GUIScripts.h"
#include "GUIDefines.h"

#include "Button.h"
#include "EventMgr.h"
#include "Game.h"
#include "GameData.h"
#include "Interface.h"
#include "Label.h"
#include "Log.h"
#include "TextArea.h"
#include "TlkFile.h"
#include "Window.h"

#include <algorithm>

namespace ie::gs {

using namespace GUIClasses;

static constexpr Color ColorWhitish { 215, 215, 215, 255 };
static constexpr Color ColorBlackish { 33, 44, 44, 205 };

static String ToString(long value)
{
	const std::string s = std::to_string(value);
	return String(s.begin(), s.end());
}

namespace GemRB {

static ie::Game* GameOrThrow()
{
	ie::Game* game = core->GetGame();
	if (!game) throw std::runtime_error("No game loaded!");
	return game;
}

// GemRB_GetJournalSize
int GetJournalSize(int chapter, int section)
{
	const ie::Game* game = GameOrThrow();
	int count = 0;
	for (unsigned int i = 0; i < game->GetJournalCount(); i++) {
		const GAMJournalEntry* je = game->GetJournalEntry(i);
		if ((section == -1 || section == je->Section) && (chapter == je->Chapter))
			count++;
	}
	return count;
}

// GemRB_GetJournalEntry
std::optional<JournalEntry> GetJournalEntry(int chapter, int index, int section)
{
	const ie::Game* game = GameOrThrow();
	int count = 0;
	for (unsigned int i = 0; i < game->GetJournalCount(); i++) {
		const GAMJournalEntry* je = game->GetJournalEntry(i);
		if ((section == -1 || section == je->Section) && (chapter == je->Chapter)) {
			if (index == count) {
				return JournalEntry { je->Text, je->GameTime, je->Section, je->Chapter };
			}
			count++;
		}
	}
	return std::nullopt;
}

// GemRB_SetJournalEntry with text: a new custom string, then its entry
void SetJournalEntry(const String& text, int section, ieDword chapter, ieStrRef feedback)
{
	ie::Game* game = GameOrThrow();
	// create new ref and entry
	ieStrRef strref = ieStrRef(core->strings->GetNextStrRef());
	strref = core->UpdateString(strref, text);
	SetJournalEntry(strref, section, chapter, feedback);
	(void) game;
}

// GemRB_SetJournalEntry with a strref
void SetJournalEntry(ieStrRef strref, int section, ieDword chapter, ieStrRef feedback)
{
	ie::Game* game = GameOrThrow();
	if (strref == ieStrRef::INVALID) {
		// delete the whole journal
		section = -1;
	}
	if (section == -1) {
		//delete one or all entries
		game->DeleteJournalEntry(strref);
	} else {
		if (chapter == ieDword(-1)) {
			chapter = game->GetGlobal("CHAPTER", -1);
		}
		game->AddJournalEntry(strref, (JournalSection) section, (ieByte) chapter, feedback);
	}
}

// GemRB_GetGameVar
ieDword GetGameVar(const char* variable)
{
	return GameOrThrow()->GetGlobal(ieVariable(variable), 0);
}

}

namespace GUIJRNL {

static ieDword Section = 1;
static ieDword Chapter = 0;
static int Order = 0;
static long StartTime = 0;
static long StartYear = 0;

static void UpdateLogWindow(Window* JournalWindow);
static void ToggleOrderWindow();
static void AddUserEntry();

static void PrevChapterPress()
{
	ieDword firstChapter;
	if (GameCheck::IsTOB()) {
		firstChapter = 0;
	} else {
		firstChapter = 1;
	}

	if (Chapter > firstChapter) {
		Chapter = Chapter - 1;
		UpdateLogWindow(nullptr);
	}
}

static void NextChapterPress()
{
	if (Chapter < GemRB::GetGameVar("chapter")) {
		Chapter = Chapter + 1;
		UpdateLogWindow(nullptr);
	}
}

static void InitJournalWindow(Window* JournalWindow)
{
	AddAlias(JournalWindow, "WIN_JRNL");

	AutoTable Table = core->gamedata->LoadTable("YEARS");
	StartTime = Table->QueryFieldSigned<long>("STARTTIME", "VALUE") / 4500;
	StartYear = Table->QueryFieldSigned<long>("STARTYEAR", "VALUE");

	// prev. chapter
	Button* button = GetControl<Button>(JournalWindow, 3);
	OnPress(button, [](Control*) { PrevChapterPress(); });
	SetHotKey(button, GEM_LEFT, 0, true);

	// next chapter
	button = GetControl<Button>(JournalWindow, 4);
	OnPress(button, [](Control*) { NextChapterPress(); });
	SetHotKey(button, GEM_RIGHT, 0, true);

	auto Update = [JournalWindow](Control*) { UpdateLogWindow(JournalWindow); };

	GemRB::SetVar("Section", Section);

	auto sectionButton = [&](ScriptingId id, Control::value_t value, ieStrRef text) {
		Button* b = GetControl<Button>(JournalWindow, id);
		SetFlags(b, IE_GUI_BUTTON_RADIOBUTTON, BitOp::OR);
		SetVarAssoc(b, "Section", value);
		SetText(b, text);
		OnPress(b, Update);
	};
	// Quests completed
	sectionButton(7, 2, ieStrRef(45486));
	// Journal
	sectionButton(8, 4, ieStrRef(15333));
	// User
	sectionButton(9, 0, ieStrRef(45487));
	// Quests
	sectionButton(6, 1, ieStrRef(45485));

	// Order
	button = GetControl<Button>(JournalWindow, 10);
	SetText(button, ieStrRef(4627));
	OnPress(button, [](Control*) { ToggleOrderWindow(); });
	Chapter = GemRB::GetGameVar("chapter");
	if (Chapter > 65535) {
		Chapter = 0;
	}

	UpdateLogWindow(JournalWindow);
}

static void ToggleOrderWindow()
{
	Window* JournalWindow = GemRB::GetView<Window>("WIN_JRNL");
	Button* button = GetControl<Button>(JournalWindow, 10);
	if (Order) {
		Order = 0;
		SetText(button, ieStrRef(4627));
	} else {
		Order = 1;
		SetText(button, ieStrRef(4628));
	}
	UpdateLogWindow(nullptr);
}

// GemRB.GetString(entry['Text']).split("\n",1)
static std::pair<String, std::optional<String>> SplitEntry(ieStrRef text)
{
	const String s = GemRB::GetString(text);
	const size_t nl = s.find(u'\n');
	if (nl == String::npos) return { s, std::nullopt };
	return { s.substr(0, nl), s.substr(nl + 1) };
}

static String RStrip(String s)
{
	while (!s.empty() && (s.back() == u' ' || s.back() == u'\n' || s.back() == u'\t' || s.back() == u'\r')) s.pop_back();
	return s;
}

static String GetGameTime(long time)
{
	const long hours = time / 4500;
	const long days = hours / 24;
	const String year = ToString(StartYear + days / 365);
	const long dayandmonth = StartTime + days % 365;
	GemRB::SetToken("GAMEDAYS", ToString(days)); // Other IE games use "GAMEDAY"
	GemRB::SetToken("HOUR", ToString(hours % 24));
	GemRB::SetVar("DAYANDMONTH", ieDword(dayandmonth));
	GemRB::SetToken("YEAR", year);
	return GemRB::GetString(ieStrRef(15980));
}

static void SaveEntry(Window* window, const String& text)
{
	if (!text.empty()) {
		GemRB::SetJournalEntry(text, int(Section), Chapter, ieStrRef(61434));
	}
	window->Close();
	UpdateLogWindow(nullptr);
}

static void DeleteEntry(Window* window)
{
	window->Close();
	Window* Window = GemRB::LoadWindow(8, "GUIJRNL");

	Button* button = GetControl<Button>(Window, 0);
	SetText(button, ieStrRef(11973));
	OnPress(button, [Window](Control*) {
		// TODO: pass entries' strref
		// GemRB.SetJournalEntry (strref, -1, Chapter, 25301)
		Window->Close();
	});

	button = GetControl<Button>(Window, 1);
	SetText(button, ieStrRef(13727));
	OnPress(button, [Window](Control*) { Window->Close(); });

	SetText(GetControl(Window, 3), ieStrRef(57669));
}

static void AddUserEntry()
{
	// used a separate, stripped down, window
	Window* Window = GemRB::LoadWindow(9, "GUIJRNL");

	Control* del = GetControl(Window, 5);
	if (del) {
		del->RemoveFromSuperview();
		delete del;
	}

	// Window.ReplaceSubview (0, IE_GUI_TEXTAREA, "NORMAL")
	Control* old = GetControl(Window, 0);
	const Region frame = GetFrame(old);
	old->RemoveFromSuperview();
	delete old;
	TextArea* Text = CreateTextArea(Window, 0, frame, "NORMAL");
	SetFlags(Text, IE_GUI_TEXTAREA_EDITABLE, BitOp::OR);
	SetColor(Text, ColorBlackish, TA_COLOR_NORMAL);
	SetColor(Text, Color(0xf0, 0xb0, 0x80, 255), TA_COLOR_BACKGROUND);
	Focus(Text);

	// title
	SetText(GetControl(Window, 0x10000005), GetGameTime(long(GemRB::GetGameTime())));

	Button* button = GetControl<Button>(Window, 1);
	SetText(button, ieStrRef(11973));
	OnPress(button, [Window, Text](Control*) { SaveEntry(Window, Text->QueryText()); });

	button = GetControl<Button>(Window, 2);
	SetText(button, ieStrRef(13727));
	OnPress(button, [Window](Control*) { Window->Close(); });

	// revert
	button = GetControl<Button>(Window, 3);
	SetText(button, ieStrRef(2240));
	SetDisabled(button, true);

	button = GetControl<Button>(Window, 4);
	SetText(button, ieStrRef(13957));
	OnPress(button, [Window](Control*) { DeleteEntry(Window); });

	Window->DisplayModal(Window::ModalShadow::Gray);
}

static void UpdateLogWindow(Window* JournalWindow)
{
	if (!JournalWindow) {
		JournalWindow = GemRB::GetView<Window>("WIN_JRNL");
	}

	Section = GemRB::GetVar("Section");
	GemRB::SetToken("CurrentChapter", ToString(long(Chapter)));
	// CurrentChapter
	Control* label = GetControl(JournalWindow, 5);
	SetText(label, ieStrRef(15873));
	SetFlags(label, IE_GUI_VIEW_IGNORE_EVENTS, BitOp::OR); // needed to prevent scrollbar appearing
	SetColor(label, ColorWhitish, TA_COLOR_INITIALS);
	Log(LogLevel::Message, "GUIScript", "Chapter {} Section {}", Chapter, Section);

	TextArea* Text = GetControl<TextArea>(JournalWindow, 1);
	JournalWindow->SetEventProxy(Text);
	SetFlags(Text, IE_GUI_TEXTAREA_AUTOSCROLL);

	Text->ClearText();
	std::vector<GemRB::JournalEntry> EntryList;
	for (int i = 0; i < GemRB::GetJournalSize(int(Chapter), int(Section)); i++) {
		auto je = GemRB::GetJournalEntry(int(Chapter), i, int(Section));
		if (!je) {
			continue;
		}
		EntryList.push_back(*je);
	}
	//sorting method
	Control* Label = GetControl(JournalWindow, 0x1000000a);
	if (Order) {
		SetText(Label, ieStrRef(45228));
		std::stable_sort(EntryList.begin(), EntryList.end(), [](const auto& a, const auto& b) {
			return SplitEntry(a.Text).first < SplitEntry(b.Text).first;
		});
	} else {
		SetText(Label, ieStrRef(45202));
		std::stable_sort(EntryList.begin(), EntryList.end(), [](const auto& a, const auto& b) {
			return a.GameTime < b.GameTime;
		});
	}

	Button* button = GetControl<Button>(JournalWindow, 10);
	if (Section == 0) {
		SetText(Label, u"");
		// "Add" button instead of sorting
		SetText(button, ieStrRef(45488));
		OnPress(button, [](Control*) { AddUserEntry(); });
		// NOTE: too annoying to implement:
		// - clicking on an entry allows editing
		// - clicking on empty area added new entry
	} else {
		SetText(button, ieStrRef(4627));
		OnPress(button, [](Control*) { ToggleOrderWindow(); });
	}

	String Color = u"800000";
	// only the personal and player journal sections used a different title color
	if (Section == 4) {
		Color = u"003d00";
	}
	for (const auto& je : EntryList) {
		const String entryTime = GetGameTime(long(je.GameTime));
		String JournalTitle;
		String JournalText;

		// user notes use date as the title
		if (Section == 0) {
			JournalTitle = u"\n[color=003d00]" + entryTime + u"[/color]\n";
			JournalText = RStrip(GemRB::GetString(je.Text)) + u"\n";
		} else {
			// each journal entry consists of the title and description
			// but the game displays the entry date between the two
			const auto je2 = SplitEntry(je.Text);
			JournalTitle = u"\n[color=" + Color + u"]" + je2.first + u"[/color]\n" + entryTime;
			if (!je2.second) {
				// broken entry, bg1 style (no title)
				JournalText = u"";
			} else {
				JournalText = u"\n" + RStrip(*je2.second) + u"\n";
			}
		}

		Text->AppendText(JournalTitle + JournalText);
	}
}

static GUICommonWindows::TopWinLoader& ToggleLoader()
{
	static GUICommonWindows::TopWinLoader loader = GUICommonWindows::CreateTopWinLoader(2, "GUIJRNL", GUICommonWindows::ToggleWindow, InitJournalWindow, nullptr, true);
	return loader;
}

static GUICommonWindows::TopWinLoader& OpenLoader()
{
	static GUICommonWindows::TopWinLoader loader = GUICommonWindows::CreateTopWinLoader(2, "GUIJRNL", GUICommonWindows::OpenWindowOnce, InitJournalWindow, nullptr, true);
	return loader;
}

Window* ToggleJournalWindow(Control* btn)
{
	return ToggleLoader()(btn);
}

Window* OpenJournalWindow(Control* btn)
{
	return OpenLoader()(btn);
}

}
}
