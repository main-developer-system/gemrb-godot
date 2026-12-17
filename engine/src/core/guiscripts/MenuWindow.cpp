// SPDX-FileCopyrightText: 2026 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/MenuWindow.py - functions for menu/options sidebar window
#include "GUIScripts.h"

#include "Game.h"
#include "Interface.h"

#include <map>
#include <stdexcept>
#include <string>

namespace ie::gs::MenuWindow {

using namespace GUIClasses;

static const char* MageSpellsKey()
{
	if (GameCheck::IsIWD2()) return "Spellbook";
	if (GameCheck::IsPST()) return "Mage_Spells";
	return "Wizard_Spells";
}

static const char* CharacterStatsKey()
{
	return GameCheck::IsPST() ? "Character_Stats" : "Character_Record";
}

// The following tables deal with the different control indexes and string refs of each game
// so that actual interface code can be game neutral
// the dictionary keys match entries in keymap.2da
struct Tables {
	std::map<std::string, int> AITip;
	std::map<std::string, int> OptionTip;
	std::map<std::string, int> OptionControl;
};

static const Tables& GetTables()
{
	static const Tables tables = [] {
		Tables t;
		const std::string mage = MageSpellsKey();
		const std::string stats = CharacterStatsKey();
		t.AITip = { { "Deactivate", 15918 }, { "Enable", 15917 } };
		if (GameCheck::IsPST()) { //Torment
			t.AITip = { { "Deactivate", 41631 }, { "Enable", 41646 } };
			t.OptionTip = { // dictionary to the stringrefs in each games dialog.tlk
				{ "Inventory", 41601 }, { "Map", 41625 }, { mage, 41624 }, { "Priest_Spells", 4709 }, { stats, 4707 }, { "Journal", 41623 },
				{ "Options", 41626 }, { "Rest", 41628 }, { "Follow", 41647 }, { "Expand", 41660 }, { "Toggle_AI", 1 }, { "Return_To_Game", 1 }, { "Party", 1 }
			};
			t.OptionControl = { // dictionary to the control indexes in the window (.CHU)
				{ "Inventory", 1 }, { "Map", 2 }, { mage, 3 }, { "Priest_Spells", 7 }, { stats, 5 }, { "Journal", 6 },
				{ "Options", 8 }, { "Rest", 9 }, { "Follow", 0 }, { "Expand", 10 }, { "Toggle_AI", 4 },
				{ "Return_To_Game", 0 }, { "Party", 8 }, { "Time", 9 } // not in pst
			};
		} else if (GameCheck::IsIWD2()) { //Icewind Dale 2
			t.OptionTip = {
				{ "Inventory", 16307 }, { "Map", 16310 }, { mage, 16309 }, { stats, 16306 }, { "Journal", 16308 },
				{ "Options", 16311 }, { "Rest", 11942 }, { "Follow", 41647 }, { "Expand", 41660 }, { "Toggle_AI", 1 }, { "Return_To_Game", 16313 }, { "Party", 16312 },
				{ "SelectAll", 10485 }
			};
			t.OptionControl = {
				{ "Inventory", 5 }, { "Map", 7 }, { stats, 8 }, { "Journal", 6 },
				{ "Options", 9 }, { "Rest", 12 }, { "Follow", 0 }, { "Expand", 10 }, { "Toggle_AI", 14 },
				{ "Return_To_Game", 0 }, { "Party", 13 }, { "Time", 10 }, // not in pst
				{ mage, 4 }, { "SelectAll", 11 }
			};
		} else { // Baldurs Gate, Icewind Dale
			t.OptionTip = {
				{ "Inventory", 16307 }, { "Map", 16310 }, { mage, 16309 }, { "Priest_Spells", 14930 }, { stats, 16306 }, { "Journal", 16308 },
				{ "Options", 16311 }, { "Rest", 11942 }, { "Follow", 41647 }, { "Expand", 41660 }, { "Toggle_AI", 1 }, { "Return_To_Game", 16313 }, { "Party", 16312 }
			};
			t.OptionControl = {
				{ "Inventory", 3 }, { "Map", 1 }, { mage, 5 }, { "Priest_Spells", 6 }, { stats, 4 }, { "Journal", 2 },
				{ "Options", 7 }, { "Rest", 9 }, { "Follow", 0 }, { "Expand", 10 }, { "Toggle_AI", 6 },
				{ "Return_To_Game", 0 }, { "Party", 8 }, { "Time", 9 } // not in pst
			};
		}
		return t;
	}();
	return tables;
}

static int Control_(const std::string& key)
{
	return GetTables().OptionControl.at(key);
}

// Generic option button init. Pass it the options window. Index is a key to the dicts,
// IsPage means whether the game should mark the button selected
Button* InitOptionButton(Window* win, const char* index, bool hotKey)
{
	Button* button = GetControl<Button>(win, ScriptingId(Control_(index)));
	if (!button) {
		Log(LogLevel::Message, "GUIScript", "InitOptionButton cannot find the button: {}", index);
		return nullptr;
	}

	SetTooltip(button, ieStrRef(GetTables().OptionTip.at(index)));
	if (hotKey) {
		SetHotKey(button, index, true);
	}

	// this variable isn't used anywhere (though it might be useful to use it for knowing what window is open)
	// however, we still need to set one because we do depend on the button having a value
	SetVarAssoc(button, "OPT_BTN", Control::value_t(Control_(index)));
	return button;
}

void SetupMenuWindowControls(Window* win, bool gears)
{
	// Binds all of the basic controls and windows to the options pane.
	const bool bg1 = GameCheck::IsBG1();
	const bool bg2 = GameCheck::IsBG2OrEE();
	const bool iwd1 = GameCheck::IsIWD1();
	const bool how = GameCheck::HasHOW();
	const bool iwd2 = GameCheck::IsIWD2();
	const bool pst = GameCheck::IsPST();
	//store these instead of doing 50 calls...

	Button* escButton = CreateButton(win, 99, Region(0, 0, 0, 0));
	OnPress(escButton, [](Control*) { GUICommonWindows::CloseTopWindow(); });
	MakeEscape(escButton);

	Button* button;
	if (iwd2) { // IWD2 has one spellbook to rule them all
		InitOptionButton(win, MageSpellsKey());

		// AI
		button = InitOptionButton(win, "Toggle_AI");
		OnPress(button, [](Control*) { AIPress(); });
		AIPress(0); // this initialises the state and tooltip

		// Select All
		button = InitOptionButton(win, "SelectAll", false);
		OnPress(button, [](Control*) { GUICommon::SelectAllOnPress(); });
	} else if (pst) { // pst has these three controls here instead of portrait pane
		// (Un)Lock view on character
		button = InitOptionButton(win, "Follow", false); // or 41648 Unlock ...
		OnPress(button, [](Control*) { RunPending("MenuWindow", "OnLockViewPress"); });
		// AI
		button = InitOptionButton(win, "Toggle_AI");
		OnPress(button, [](Control*) { AIPress(); });
		AIPress(0); //this initialises the state and tooltip

		// Big MessageWindow popup
		InitOptionButton(win, "Expand", false);
	} else { // pst lacks this control here. it is on the clock. iwd2 seems to skip it
		// Return to Game
		button = InitOptionButton(win, "Return_To_Game");

		if (bg1) {
			// enabled BAM isn't present in .chu, defining it here
			SetSprites(button, "GUILSOP", 0, 16, 17, 28, 16);
		} else if (iwd1) {
			// disabled/selected frame isn't present in .chu, defining it here
			SetSprites(button, "GUILSOP", 0, 16, 17, 16, 16);
		}
	}

	// Party management / character arbitration. Distinct form reform party window.
	if (!pst) {
		button = GetControl<Button>(win, ScriptingId(Control_("Party")));
		OnPress(button, nullptr); //TODO: OpenPartyWindow
		if (bg1 || bg2) {
			SetState(button, IE_GUI_BUTTON_DISABLED);
			SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::OR);
		} else {
			SetTooltip(button, ieStrRef(GetTables().OptionTip.at("Party")));
		}
	}

	// Map
	button = InitOptionButton(win, "Map");
	if (bg1) {
		SetSprites(button, "GUILSOP", 0, 0, 1, 20, 0);
	} else if (iwd1) {
		SetSprites(button, "GUILSOP", 0, 0, 1, 20, 20);
	}

	// Journal
	button = InitOptionButton(win, "Journal");
	if (bg1) {
		SetSprites(button, "GUILSOP", 0, 4, 5, 22, 4);
	} else if (iwd1) {
		SetSprites(button, "GUILSOP", 0, 4, 5, 22, 22);
	}

	// Inventory
	button = InitOptionButton(win, "Inventory");
	if (bg1) {
		SetSprites(button, "GUILSOP", 0, 2, 3, 21, 2);
	} else if (iwd1) {
		SetSprites(button, "GUILSOP", 0, 2, 3, 21, 21);
	}

	// Records
	button = InitOptionButton(win, CharacterStatsKey());
	if (bg1) {
		SetSprites(button, "GUILSOP", 0, 6, 7, 23, 6);
	} else if (iwd1) {
		SetSprites(button, "GUILSOP", 0, 6, 7, 23, 23);
	}

	if (!iwd2) { // All Other Games Have Fancy Distinct Spell Pages
		// Mage
		button = InitOptionButton(win, MageSpellsKey());
		if (bg1) {
			SetSprites(button, "GUILSOP", 0, 8, 9, 24, 8);
		} else if (iwd1) {
			SetSprites(button, "GUILSOP", 0, 8, 9, 24, 24);
		}

		// Priest
		button = InitOptionButton(win, "Priest_Spells");
		if (bg1) {
			SetSprites(button, "GUILSOP", 0, 10, 11, 25, 10);
		} else if (iwd1) {
			SetSprites(button, "GUILSOP", 0, 10, 11, 25, 25);
		}
	}

	// Options
	button = InitOptionButton(win, "Options");
	if (bg1) {
		SetSprites(button, "GUILSOP", 0, 12, 13, 26, 12);
	} else if (iwd1) {
		SetSprites(button, "GUILSOP", 0, 12, 13, 26, 26);
	}
	const Region buttonOptionFrame = GetFrame(button);

	// pause button
	int rb;
	if (gears) {
		if (how) { // how doesn't have this in the right place
			const int pos = GetFrame(win).h - 71;
			CreateButton(win, ScriptingId(Control_("Time")), Region(0, pos, 64, 71));
		}
		Clock::CreateClockButton(GetControl<Button>(win, ScriptingId(Control_("Time"))));
		rb = iwd2 ? Control_("Rest") : 11;
	} else {
		rb = Control_("Rest");
	}

	// BG1 doesn't have a rest button on the main window, so this creates one
	// from what would be the multiplayer arbitration control
	if (bg1) {
		button = GetControl<Button>(win, 8);
		SetSprites(button, "GUIRSBUT", 0, 0, 1, 0, 0);
		button->SetState(Button::State::UNPRESSED); // SetStatus (IE_GUI_BUTTON_ENABLED)
		SetSize(button, 55, 37);
		SetPos(button, 4, 359);
		SetFlags(button, IE_GUI_BUTTON_PICTURE, BitOp::SET);
		rb = 8;
	}

	// Rest
	button = GetControl<Button>(win, ScriptingId(rb));
	if (button) {
		SetTooltip(button, ieStrRef(GetTables().OptionTip.at("Rest")));
		OnPress(button, [](Control*) { RestPress(); });
	} else if (rb == 11 && bg2) {
		// The 15 gap came from the guiw8.chu that is the network button
		const int pos = buttonOptionFrame.y + buttonOptionFrame.h + 15;
		button = CreateButton(win, ScriptingId(rb), Region(buttonOptionFrame.x, pos, buttonOptionFrame.w, buttonOptionFrame.h));
		SetSprites(button, "GUIRSBUT", 0, 0, 1, 0, 0);
		SetTooltip(button, ieStrRef(GetTables().OptionTip.at("Rest")));
		OnPress(button, [](Control*) { RestPress(); });
	}

	UpdateMenuWindowControls();
}

// all this for just two special buttons without shaded disabled frames
void UpdateMenuWindowControls()
{
	if (!GameCheck::IsPST()) return;
	// pst's spellbook buttons wait for GUICommon.CantUseSpellbookWindow
	RunPending("MenuWindow", "UpdateMenuWindowControls");
}

void AIPress(int toggle)
{
	// Toggles the party AI or refreshes the button state if toggle = 0
	Button* button;
	if (GameCheck::IsPST() || GameCheck::IsIWD2()) {
		Window* optionsWindow = GemRB::GetView<Window>("OPTWIN");
		button = GetControl<Button>(optionsWindow, ScriptingId(Control_("Toggle_AI")));
	} else {
		Window* portraitWin = GemRB::GetView<Window>("PORTWIN");
		button = GetControl<Button>(portraitWin, ScriptingId(Control_("Toggle_AI")));
	}
	if (!button) throw std::runtime_error("AIPress: no AI button");

	if (toggle) {
		GemRB::GameSetScreenFlags(GS_PARTYAI, BitOp::XOR);
	}

	const ieDword AI = GemRB::GetGUIFlags() & GS_PARTYAI;
	if (AI) {
		GemRB::SetVar("AI", 0);
		SetTooltip(button, ieStrRef(GetTables().AITip.at("Deactivate")));
		SetState(button, IE_GUI_BUTTON_SELECTED);
	} else {
		GemRB::SetVar("AI", GS_PARTYAI);
		SetTooltip(button, ieStrRef(GetTables().AITip.at("Enable")));
		SetState(button, IE_GUI_BUTTON_ENABLED);
	}

	if (GameCheck::IsPST()) {
		RunPending("GemRB", "SetGlobal partyScriptsActive");
	}

	// force redrawing, in case a hotkey triggered this function
	SetVarAssoc(button, "AI", GS_PARTYAI);
}

static void RealRestPress()
{
	// only bg2 has area-based rest movies
	// outside movies start at 2, 1 is for inns
	// 15 means run all checks to see if resting is possible
	const GemRB::RestInfo info = GemRB::RestParty(15, GameCheck::IsBG2OrEE() ? 0 : 2, 1);
	if (info.Error) {
		if (GameCheck::IsPST()) {
			// open error window
			RunPending("MenuWindow", "RealRestPress (pst error window)");
		} else {
			GemRB::DisplayString(info.ErrorMsg, ColorRed);
		}
	}
}

void RestPress()
{
	GUICommonWindows::CloseTopWindow();
	// only rest if the dream scripts haven't already
	// bg2 completely offloaded resting to them - if there's a talk, it has to call Rest(Party) itself
	if (!GemRB::RunRestScripts()) {
		// ensure the scripts run before the actual rest
		GemRB::SetTimedEvent(RealRestPress, 2);
	}
}

}
