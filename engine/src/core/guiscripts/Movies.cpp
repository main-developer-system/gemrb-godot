// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts: GUIMOVIE.py (the movies seen so far) and GUISONGS.py (instead of
// credits, you can listen to the songs of the game). Both use the GUIMOVIE window.
#include "CharGen.h"

#include "Button.h"
#include "Interface.h"
#include "TextArea.h"
#include "Window.h"

namespace ie::gs {

using namespace GUIClasses;

// an untyped cell in SetOptions: a strref, or the text itself
static String Label(const std::string& cell)
{
	const auto number = Cell::Number(cell);
	return number ? GemRB::GetString(ieStrRef(*number)) : StringFromUtf8(cell);
}

static Window* Open(const std::vector<String>& opts, std::function<void(Control*)> play, std::function<void(Control*)> credits, std::function<void(Control*)> done)
{
	Window* win = GemRB::LoadWindow(0, "GUIMOVIE");
	TextArea* list = GetControl<TextArea>(win, 0);
	SetOptions(list, opts);
	SetVarAssoc(list, "MovieIndex", 0);
	const auto button = [win](ScriptingId id, int strref, std::function<void(Control*)> press) {
		Button* btn = GetControl<Button>(win, id);
		SetText(btn, ieStrRef(strref));
		OnPress(btn, std::move(press));
		return btn;
	};
	button(2, 17318, std::move(play));
	button(3, 15591, std::move(credits));
	button(4, 11973, std::move(done));
	return win;
}

namespace GUISONGS {

static WindowRef MovieWindow;
static AutoTable MoviesTable;
static int ColOffset = 0;

void OnLoad()
{
	const char* CreditsRef = "";
	if (GameCheck::IsBG1()) {
		MoviesTable = Cell::Load("MUSIC");
		ColOffset = 1;
		CreditsRef = "credits";
	} else {
		MoviesTable = Cell::Load("SONGLIST");
		ColOffset = 0;
		CreditsRef = "endcrdit";
	}
	std::vector<String> opts;
	for (int i = ColOffset; i < int(MoviesTable->GetRowCount()); ++i) {
		opts.push_back(Label(Cell::Str(MoviesTable, i, 0)));
	}

	Window* win = Open(
		opts,
		[](Control*) {
			const int s = int(GemRB::GetVar("MovieIndex")) + ColOffset;
			GemRB::LoadMusicPL(Cell::Str(MoviesTable, s, 1 - ColOffset).c_str(), true);
		},
		[CreditsRef](Control*) { core->PlayMovie(CreditsRef); },
		[](Control*) {
			MovieWindow.Close();
			core->SetNextScript(GameCheck::HasTOB() ? "Start2" : "Start");
		});
	MovieWindow = win;
	Focus(win);
}

}

namespace GUIMOVIE {

static WindowRef MovieWindow;

void OnLoad()
{
	AutoTable MoviesTable = Cell::Load("MOVIDESC");
	// only what was seen: PlayMovie sets a variable of the movie's name
	std::vector<std::string> seen;
	std::vector<String> opts;
	for (int i = 0; i < int(MoviesTable->GetRowCount()); ++i) {
		const std::string name = MoviesTable->GetRowName(TableMgr::index_t(i));
		if (GemRB::GetVar(name.c_str()) != 1) continue;
		seen.push_back(name);
		opts.push_back(Label(Cell::Str(MoviesTable, i, 0)));
	}

	Window* win = Open(
		opts,
		[seen](Control*) {
			const size_t s = GemRB::GetVar("MovieIndex");
			if (s < seen.size()) core->PlayMovie(ResRef(seen[s]));
		},
		[](Control*) {
			// arbitrary choice between custom jukebox and actual credits
			if (GameCheck::IsBG1() || GameCheck::IsBG2OrEE()) {
				MovieWindow.Close();
				core->SetNextScript("GUISONGS");
			} else {
				core->PlayMovie("CREDITS");
			}
		},
		[](Control*) { MovieWindow.Close(); });
	MovieWindow = win;
	MakeEscape(GetControl<Button>(win, 4));
	Focus(win);
}

}

}
