// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/PortraitWindow.py and the portrait and selection parts of
// GUICommonWindows.py.
#include "GUIScripts.h"

#include "Game.h"
#include "Interface.h"
#include "ie_stats.h"

#include <algorithm>
#include <optional>
#include <stdexcept>
#include <vector>

namespace ie::gs {

using namespace GUIClasses;

namespace GUICommonWindows {

// set by the windows that show one character at a time (inventory, records...)
static std::function<void()> SelectionChangeHandler;
static Control* DragButton = nullptr;

void OpenInventoryWindowClick(Control* btn)
{
	GemRB::GameSelectPC(int(GetValue(btn)), true, SELECT_REPLACE);
	GUIINV::OpenInventoryWindow(nullptr);
}

void SetSelectionChangeHandler(std::function<void()> handler)
{
	// Updates the selection handler.

	// Switching from walking to non-walking environment:
	// set the first selected PC in walking env as a selected
	// in nonwalking env
	if (!SelectionChangeHandler && handler) {
		const int sel = GemRB::GameGetFirstSelectedPC();
		if (sel) {
			GemRB::GameSelectPCSingle(sel);
		}
	}

	SelectionChangeHandler = std::move(handler);
}

void RunSelectionChangeHandler()
{
	if (SelectionChangeHandler) SelectionChangeHandler();
}

static void SnapPortraitWindow(bool snap)
{
	// prerequisites
	if (GameCheck::IsPST() || GameCheck::IsIWD2()) {
		return; // not using a vertical window
	}
	if ((GemRB::GetVar("GUIEnhancements") & GE_SNAP_PORTWIN) == 0 && snap) {
		return;
	}
	const int screenW = GemRB::GetSystemVariable(SV_WIDTH);
	if (screenW <= 800) {
		return; // pointless
	}

	PortraitWindow::SnapPortraitWindow(snap);
}

// window.SetAction(handler, ACTION_WINDOW_*)
static void SetWindowAction(Window* win, std::function<void(Window*)> handler, Window::Action action)
{
	win->SetAction(std::move(handler), action);
}

// CreateTopWinLoader.PauseState: None, or the pause state to go back to
static std::optional<bool> PauseState;

void TopWindowClosed(Window* /*window*/)
{
	Window* optwin = GemRB::GetView<Window>("OPTWIN");
	const ieDword btnid = GemRB::GetVar("OPTBTN");
	Button* button = optwin ? GetControl<Button>(optwin, ScriptingId(btnid)) : nullptr;
	if (button) {
		SetState(button, IE_GUI_BUTTON_UNPRESSED);
	}
	Button* rtgbtn = optwin ? GetControl<Button>(optwin, 0) : nullptr; // return to game button
	if (rtgbtn) { // not in PST or IWD2
		SetState(rtgbtn, IE_GUI_BUTTON_SELECTED);
	}

	Log(LogLevel::Message, "GUIScript", "pause state {}", PauseState ? (*PauseState ? "True" : "False") : "None");
	if (PauseState) {
		GemRB::GamePause(*PauseState, 3);
	}

	View* GameWin = GemRB::GetView("GAMEWIN");
	SetDisabled(GameWin, false);

	if (!CommonWindow::IsGameGUIHidden() && GemRB::GetView("ACTWIN") && !(GameCheck::IsIWD2() || GameCheck::IsPST())) {
		SetVisible(GemRB::GetView("ACTWIN"), true);
		SetVisible(GemRB::GetView("MSGWIN"), true);
	}

	View* InvFeedback = GemRB::GetView("MsgSys", 1);
	if (GameCheck::IsIWD2() && InvFeedback) {
		RunPending("GUICommonWindows", "TopWindowClosed (iwd2 feedback)");
	}

	SnapPortraitWindow(false);

	SetSelectionChangeHandler(nullptr);
	SelectionChanged();
}

static int DefaultWinPos()
{
	if (GameCheck::IsIWD2()) {
		return WINDOW_TOP | WINDOW_HCENTER;
	} else if (GameCheck::IsPST() && GemRB::GetSystemVariable(SV_HEIGHT) < 480 + 73) {
		return WINDOW_TOP | WINDOW_HCENTER;
	}
	return WINDOW_CENTER;
}

static void SetTopWindow(Window* window, const std::function<void(Window*)>& selectionHandler)
{
	Window* topwin = GemRB::GetView<Window>("WIN_TOP");
	if (topwin == window) {
		return;
	}

	const int pc = GemRB::GameGetSelectedPCSingle();

	bool preserveSelection;
	if (topwin) {
		topwin->Close(); // invalidates topwin so must use a different variable
		preserveSelection = true;
	} else {
		preserveSelection = false;
	}

	if (window) {
		AddAlias(window, "WIN_TOP");
		Focus(window);

		Clock::UpdateClock();
		SnapPortraitWindow(true);

		std::function<void()> handler;
		if (selectionHandler) {
			handler = [window, selectionHandler]() { selectionHandler(window); };
		}

		SetSelectionChangeHandler(handler);
		if (preserveSelection) {
			// we are going to another topwin so preserve the selection
			GemRB::GameSelectPCSingle(pc);
		}
	} else {
		SetSelectionChangeHandler(nullptr);
	}
}

Window* OpenWindowOnce(ScriptingId id, const ScriptingGroup_t& pack, int pos)
{
	Window* window = GemRB::GetView<Window>(pack.c_str(), id);
	if (window) {
		Focus(window);
		return nullptr;
	}
	return GemRB::LoadWindow(id, pack, Window::WindowPosition(pos));
}

Window* ToggleWindow(ScriptingId id, const ScriptingGroup_t& pack, int pos)
{
	// do nothing while in a store
	if (GemRB::GetView("WIN_STORE")) {
		return nullptr;
	}

	Window* window = GemRB::GetView<Window>(pack.c_str(), id);
	if (window) {
		window->Close();
		Clock::UpdateClock();
		return nullptr;
	}
	return GemRB::LoadWindow(id, pack, Window::WindowPosition(pos));
}

TopWinLoader CreateTopWinLoader(ScriptingId id, const char* pack, WindowLoaderFn loader, std::function<void(Window*)> initer,
				 std::function<void(Window*)> selectionHandler, bool pause, int pos)
{
	if (pos < 0) pos = DefaultWinPos();
	const ScriptingGroup_t group(pack);
	return [=](Control* btn) -> Window* {
		Window* topwin = GemRB::GetView<Window>("WIN_TOP");
		if (topwin && !topwin->HasFocus()) {
			return nullptr; // we cannot close the current WIN_TOP unless it has focus
		}

		Window* window = loader(id, group, pos);

		if (window) {
			// set this before calling initer so initer can change it if it wants
			SetFlags(window, WF_ALPHA_CHANNEL, BitOp::NAND);
			if (initer) {
				initer(window);
			}

			if (selectionHandler) {
				selectionHandler(window);
				SetWindowAction(window, [selectionHandler](Window* w) { selectionHandler(w); }, Window::GainedFocus);
			}

			SetTopWindow(window, selectionHandler);
			SetWindowAction(window, [](Window* w) { TopWindowClosed(w); }, Window::Closed);

			if (pause) {
				PauseState = GemRB::GamePause(3, 1);
				GemRB::GamePause(1, 3);
			} else {
				PauseState.reset();
			}

			Window* optwin = GemRB::GetView<Window>("OPTWIN");
			if (optwin) {
				if (Button* b = dynamic_cast<Button*>(btn)) {
					SetState(b, IE_GUI_BUTTON_SELECTED);
					GemRB::SetVar("OPTBTN", ieDword(b->GetScriptingRef()->Id));
				}
				Button* rtgbtn = GetControl<Button>(optwin, 0); // return to game button
				if (rtgbtn) { // not in PST or IWD2
					SetState(rtgbtn, IE_GUI_BUTTON_UNPRESSED);
				}
			}

			View* GameWin = GemRB::GetView("GAMEWIN");
			SetDisabled(GameWin, true);

			if (!CommonWindow::IsGameGUIHidden() && GemRB::GetView("ACTWIN") && !(GameCheck::IsIWD2() || GameCheck::IsPST())) {
				// hide some windows to declutter higher resolutions and avoid unwanted interaction
				SetVisible(GemRB::GetView("ACTWIN"), false);
				SetVisible(GemRB::GetView("MSGWIN"), false);
			}
		}

		return window;
	};
}

static void ButtonDragSourceHandler(Control* btn)
{
	DragButton = btn;
}

static void ButtonDragDestHandler(Control* btn)
{
	const int pcID = int(GetValue(btn));
	// So far this is only used for portrait buttons
	if (DragButton) { // DragButton will be none for item drags instantiated by clicking (not dragging) an inventory item
		if (DragButton->DictVariable() == "portrait" && btn->DictVariable() == "portrait") {
			if (ie::Game* game = core->GetGame()) game->SwapPCs(unsigned(GetValue(DragButton)), unsigned(pcID));
		}
	} else if (btn->DictVariable() == "portrait") { // TODO: something like this: DragButton.VarName.startswith("slot")
		InventoryCommon::OnDropItemToPC(pcID);
	}
	DragButton = nullptr;
}

void PortraitButtonOnPress(Control* btn)
{
	// Selects the portrait individually.
	const int pcID = int(GetValue(btn));

	if (GemRB::GameControlGetTargetMode() != TARGET_MODE_NONE) {
		GemRB::ActOnPC(pcID);
		return;
	}

	if (!SelectionChangeHandler) {
		if (GemRB::GameIsPCSelected(pcID)) {
			GemRB::GameControlSetScreenFlags(SF_CENTERONACTOR, BitOp::OR);
		}
		GemRB::GameSelectPC(pcID, true, SELECT_REPLACE);
	} else {
		GemRB::GameSelectPCSingle(pcID);
	}
}

void PortraitButtonOnShiftPress(Control* btn)
{
	// Handles selecting multiple portraits with shift.
	const int pcID = int(GetValue(btn));
	if (!SelectionChangeHandler) {
		GemRB::GameSelectPC(pcID, !GemRB::GameIsPCSelected(pcID));
	} else {
		GemRB::GameSelectPCSingle(pcID);
	}
}

void CloseTopWindow()
{
	Window* window = GemRB::GetView<Window>("WIN_TOP");
	// we cannot close the current WIN_TOP unless it has focus
	if (window && window->HasFocus()) {
		window->Close();
		Clock::UpdateClock();
	}
}

void SelectionChanged()
{
	// Ran by the Game class when a PC selection is changed.
	// FIXME: hack. If defined, display single selection
	ActionsWindow::SetActionLevel(UAW_STANDARD);
	if (!SelectionChangeHandler) {
		ActionsWindow::UpdateActionsWindow();
	} else {
		const int pc = GemRB::GameGetSelectedPCSingle();
		GUICommon::UpdateMageSchool(pc);
	}

	PortraitWindow::UpdatePortraitWindow();
	RunPending("Container", "CloseContainerWindow");
	if (SelectionChangeHandler) {
		SelectionChangeHandler();
	}
	MenuWindow::UpdateMenuWindowControls();
}

bool HasSelectionChangeHandler()
{
	return bool(SelectionChangeHandler);
}

}

namespace PortraitWindow {

static constexpr int FRAME_PC_SELECTED = 0;
static constexpr int FRAME_PC_TARGET = 1;

static const char* StatesFont()
{
	return GameCheck::IsIWD1() || GameCheck::IsIWD2() ? "STATES" : "STATES2";
}

static void SetupDamageInfo(Button* button)
{
	const int pc = int(GetValue(button));
	const int hp = GemRB::GetPlayerStat(pc, IE_HITPOINTS);
	const int hpMax = GemRB::GetPlayerStat(pc, IE_MAXHITPOINTS);
	const int state = GemRB::GetPlayerStat(pc, IE_STATE_ID);
	const bool hpVisible = GemRB::HasVisibleHP(pc); // GetPlayerStat answers "?" otherwise

	double ratio;
	if (hpMax < 1 || !hpVisible) {
		ratio = 0.0;
	} else {
		ratio = hp / double(hpMax);
	}

	if (hp < 1 || (state & STATE_DEAD)) {
		const Color c(64, 64, 64, 255);
		SetOverlay(button, 0, c, c);
	}

	int band;
	Color color;
	if (ratio == 1.0) {
		band = 0;
		color = Color(255, 255, 255, 255); // white
	} else if (ratio >= 0.75) {
		band = 1;
		color = Color(0, 255, 0, 255); // green
	} else if (ratio >= 0.50) {
		band = 2;
		color = Color(255, 255, 0, 255); // yellow
	} else if (ratio >= 0.25) {
		band = 3;
		color = Color(255, 128, 0, 255); // orange
	} else {
		band = 4;
		color = Color(255, 0, 0, 255); // red
	}

	if (GemRB::GetVar("Old Portrait Health") || !GameCheck::IsIWD2()) {
		// draw the blood overlay
		if (hp >= 1 && !(state & STATE_DEAD)) {
			SetOverlay(button, ratio, Color(0x70, 0, 0, 0xff), Color(0xf7, 0, 0, 0xff));
		}
	} else {
		// scale the hp bar under the portraits and recolor it
		// GUIHITPT has 5 frames with different severity colors
		// luckily their ids follow a nice pattern
		Button* hpBar = GetControl<Button>(button->GetWindow(), ScriptingId(pc - 1 + 50));
		SetBAM(hpBar, "GUIHITPT", band, 0);
		SetPictureClipping(hpBar, ratio);
		SetFlags(hpBar, IE_GUI_BUTTON_NO_IMAGE, BitOp::OR);
		SetState(hpBar, IE_GUI_BUTTON_LOCKED);
	}

	String ratioStr;
	if (hpVisible) {
		ratioStr = StringFromUtf8(std::format("{}/{}", hp, hpMax).c_str());
	}
	SetTooltip(button, GemRB::GetPlayerName(pc, 1) + u"\n" + ratioStr);

	if (GameCheck::IsIWD1() || GameCheck::IsIWD2()) {
		Control* hpLabel = GetControl(button->GetWindow(), ScriptingId(99 + pc));
		SetColor(hpLabel, color, TA_COLOR_NORMAL);
		SetText(hpLabel, ratioStr);
	}
}

static void SetupPortraitButton(Button* button, int pcID, int needControls);

// returns buttons and a numerical index
// does nothing new in iwd2 due to layout
// in the rest, it will enable extra button generation for higher resolutions
static std::vector<Button*> GetPortraitButtons(Window* window, int extraSlots = 0)
{
	std::vector<Button*> portraitList;
	const int oldSlotCount = 6 + extraSlots;
	const int maxPartySize = int(GemRB::GetVar("MaxPartySize")); // GameCheck.MAX_PARTY_SIZE

	for (int i = 0; i < std::min(oldSlotCount, maxPartySize + extraSlots); i++) {
		Button* btn = GetControl<Button>(window, ScriptingId(i));
		if (!btn) continue;
		SetHotKey(btn, KeyboardKey('1' + i), 0, true);
		SetVarAssoc(btn, "portrait", Control::value_t(i + 1));
		portraitList.push_back(btn);
	}

	// nothing left to do
	const int partySize = GemRB::GetPartySize();
	if (partySize <= oldSlotCount) return portraitList;

	// parties larger than six: the extra buttons GemRB generates come with the
	// vertical layout code; until then the first six show
	RunPending("PortraitWindow", "GetPortraitButtons (more than 6)");
	return portraitList;
}

static Label* AddStatusFlagLabel(Button* button, int i)
{
	// label for status flags (dialog, store, level up)
	unsigned char align = IE_FONT_ALIGN_TOP | IE_FONT_ALIGN_RIGHT | IE_FONT_SINGLE_LINE;
	if (GameCheck::IsBG2OrEE()) {
		align = IE_FONT_ALIGN_TOP | IE_FONT_ALIGN_CENTER | IE_FONT_SINGLE_LINE;
	}
	// GButton.CreateLabel: the button's own frame
	Region frame = GetFrame(button);
	frame.x = frame.y = 0;
	Label* label = CreateLabel(button, ScriptingId(199 + i), frame, StatesFont(), String(), align); //level up icon is on the right
	SetFrame(label, GetInsetFrame(button, 4));
	return label;
}

// overlay a label, so we can display the hp with the correct font. Regular button label
//   is used by effect icons
static TextArea* AddHPLabel(Button* button, int i)
{
	const int iwd1 = GameCheck::IsIWD1() ? 1 : 0;
	const Region frame = GetInsetFrame(button, 3 + iwd1 * 3, 2, 2, 1 + iwd1);
	TextArea* label = CreateTextArea(button, ScriptingId(99 + i), Region(frame.x, frame.y, frame.w, 10), "NUMFONT");
	SetColor(label, Color(33, 44, 44, 205), TA_COLOR_BACKGROUND); // ColorBlackish
	SetFlags(label, IE_GUI_VIEW_IGNORE_EVENTS, BitOp::OR);
	return label;
}

static void SetupButtonBorders(Button* button)
{
	// unlike other buttons, this one lacks extra frames for a selection effect
	// so we create it and shift it to cover the grooves of the image
	// except iwd2's second frame already has it incorporated (but we miscolor it)
	const Color yellow(255, 255, 0, 255);
	const Color green(0, 255, 0, 255);
	const Region target = GetInsetFrame(button, 2, 2, 3, 3);
	if (GameCheck::IsIWD2()) {
		SetBorder(button, FRAME_PC_SELECTED, green);
		SetBorder(button, FRAME_PC_TARGET, yellow, false, false, &target);
	} else {
		const Region selected = GetInsetFrame(button, 4, 3, 4, 3);
		SetBorder(button, FRAME_PC_SELECTED, green, false, false, &selected);
		SetBorder(button, FRAME_PC_TARGET, yellow, false, false, &target);
	}
}

static void SetupPortraitButton(Button* button, int pcID, int needControls)
{
	SetVarAssoc(button, "portrait", Control::value_t(pcID));
	SetFont(button, StatesFont());
	SetFlags(button, IE_GUI_BUTTON_PICTURE | IE_GUI_BUTTON_HORIZONTAL | IE_GUI_BUTTON_ALIGN_LEFT | IE_GUI_BUTTON_ALIGN_BOTTOM, BitOp::SET);
	SetState(button, IE_GUI_BUTTON_LOCKED);
	int xAnchor = 7, yAnchor = 7;
	if (GameCheck::IsIWD1()) {
		xAnchor = yAnchor = 5;
	} else if (GameCheck::IsIWD2()) {
		xAnchor = yAnchor = 2;
	}
	GUICommon::SetButtonAnchor(button, xAnchor, yAnchor);

	if (needControls || GameCheck::IsIWD2()) {
		OnRightPress(button, GUICommonWindows::OpenInventoryWindowClick);
	} else {
		OnRightPress(button, GUICommonWindows::PortraitButtonOnPress);
	}

	OnPress(button, GUICommonWindows::PortraitButtonOnPress);
	OnShiftPress(button, GUICommonWindows::PortraitButtonOnShiftPress);
	SetAction(button, GUICommonWindows::PortraitButtonOnShiftPress, Control::Click, GEM_MB_ACTION, GEM_MOD_CTRL, 1);
	SetAction(button, GUICommonWindows::ButtonDragSourceHandler, Control::DragDropSource);
	SetAction(button, GUICommonWindows::ButtonDragDestHandler, Control::DragDropDest);
	SetAction(button, [](Control* btn) { GemRB::GameControlLocateActor(int(GetValue(btn))); }, Control::HoverBegin);
	SetAction(button, [](Control*) { GemRB::GameControlLocateActor(-1); }, Control::HoverEnd);

	AddStatusFlagLabel(button, pcID);
	SetupButtonBorders(button);
	if (GameCheck::IsIWD1() || GameCheck::IsIWD2()) {
		AddHPLabel(button, pcID);
	}

	// if you're using bigger parties, you probably don't care about the
	// pairwise hotkeys and would prefer the individual ones — so override
	if (pcID == 10) {
		SetHotKey(button, KeyboardKey('0'), 0, true);
	} else {
		SetHotKey(button, KeyboardKey('0' + pcID), 0, true);
	}
}

static int OriginalH = -1; // set by the first snap

void SnapPortraitWindow(bool snap)
{
	// Moves the window close to the "top window".
	Window* window = GemRB::GetView<Window>("PORTWIN");
	if (!window) {
		return;
	}

	const int screenW = GemRB::GetSystemVariable(SV_WIDTH);
	const int screenH = GemRB::GetSystemVariable(SV_HEIGHT);

	// snap or unsnap, so the portraits are closer to original positions
	const Region portWinFrame = GetFrame(window);
	if (snap) {
		// make adjacent, vertically center if needed; resize first if there's space?
		Window* topWin = GemRB::GetView<Window>("WIN_TOP");
		if (!topWin) {
			return;
		}

		const Region topWinFrame = GetFrame(topWin);
		const int newX = topWinFrame.x + topWinFrame.w;
		int newY = portWinFrame.y;
		const int newH = portWinFrame.h;
		OriginalH = portWinFrame.h;

		// is there empty space on the portrait window? Just ignore the potential bottom buttons
		Control* portButton = GetControl(window, 0);
		const Region pbFrame = GetFrame(portButton);
		const int space = portWinFrame.h - 10 - (pbFrame.h + 5) * std::max(6, GemRB::GetPartySize());
		if (space > portWinFrame.y - topWinFrame.y) {
			newY -= (portWinFrame.y - topWinFrame.y);
		}
		// to resize instead:
		// FIXME: shrinking the height cuts the window from the top, not the bottom
		// 	newH = portWinFrame["h"] - space
		// 	newY = (screenH - newH) // 2
		SetFrame(window, Region(newX, newY, portWinFrame.w, newH));
	} else {
		// restore to right border
		if (OriginalH < 0) return; // somehow we unsnapped without first snapping
		SetFrame(window, Region(0, 0, portWinFrame.w, OriginalH));
		SetPos(window, screenW - portWinFrame.w, (screenH - OriginalH) / 2);
	}
}

static void MinimizePortraits() //bg2
{
	GemRB::GameSetScreenFlags(GS_PORTRAITPANE, BitOp::OR);
}

Window* OpenPortraitWindow(int needcontrols, int pos)
{
	//take care, this window is different in how/iwd
	Window* window;
	if (GameCheck::HasHOW() && needcontrols) {
		window = GemRB::LoadWindow(26, GUICommon::GetWindowPack(), Window::WindowPosition(pos));
	} else {
		window = GemRB::LoadWindow(1, GUICommon::GetWindowPack(), Window::WindowPosition(pos));
	}
	if (!window) throw std::runtime_error("OpenPortraitWindow: no portrait window");

	AddAlias(window, "PORTWIN");
	SetFlags(window, WF_BORDERLESS | IE_GUI_VIEW_IGNORE_EVENTS, BitOp::OR);

	if (needcontrols) {
		// 1280 and higher don't have this control
		Button* button = GetControl<Button>(window, 8);
		int ypos = 0;
		if (button) {
			if (GameCheck::IsIWD()) {
				// Rest (iwd)
				SetTooltip(button, ieStrRef(11942));
				OnPress(button, [](Control*) { MenuWindow::RestPress(); });
			} else {
				OnPress(button, [](Control*) { MinimizePortraits(); });
			}
		} else if (GameCheck::HasHOW()) {
			// Rest (how)
			ypos = GetFrame(window).h - 37;
			button = CreateButton(window, 8, Region(6, ypos, 55, 37));
			SetSprites(button, "GUIRSBUT", 0, 0, 1, 0, 0);
			SetTooltip(button, ieStrRef(11942));
			OnPress(button, [](Control*) { MenuWindow::RestPress(); });

			ypos -= 37;
			CreateButton(window, 6, Region(6, ypos, 27, 36));
		}

		// AI
		button = GetControl<Button>(window, 6);
		//fixing a gui bug, and while we are at it, hacking it to be easier
		SetSprites(button, "GUIBTACT", 0, 46, 47, 48, 49);
		// InitOptionButton (Window, 'Toggle_AI', MenuWindow.AIPress): the keymap binds the press
		MenuWindow::InitOptionButton(window, "Toggle_AI", true);
		MenuWindow::AIPress(0); // this initialises the state and tooltip

		//Select All
		if (GameCheck::HasHOW()) {
			button = CreateButton(window, 7, Region(33, ypos, 27, 36));
			SetSprites(button, "GUIBTACT", 0, 50, 51, 50, 51);
		} else {
			button = GetControl<Button>(window, 7);
		}
		SetTooltip(button, ieStrRef(10485));
		OnPress(button, [](Control*) { GUICommon::SelectAllOnPress(); });
	} else if (!GameCheck::IsIWD2()) { // Rest
		if (Button* button = GetControl<Button>(window, 6)) {
			SetTooltip(button, ieStrRef(11942));
			OnPress(button, [](Control*) { MenuWindow::RestPress(); });
		}
	}

	for (Button* button : GetPortraitButtons(window)) {
		SetupPortraitButton(button, int(GetValue(button)), needcontrols);
	}

	UpdatePortraitWindow();
	return window;
}

void UpdatePortraitWindow()
{
	// Updates all of the portraits.
	Window* window = GemRB::GetView<Window>("PORTWIN");
	if (!window) return;

	const int pc = GemRB::GameGetSelectedPCSingle();

	const auto SetIcons = [&](Button* button) {
		const int pcID = int(GetValue(button));
		// character - 1 == bam cycle
		std::string flag(1, char(32));
		std::string blank = flag;
		if (GameCheck::IsBG2OrEE()) {
			flag = blank = std::string(1, char(238));

			// as far as I can tell only BG2 has icons for talk or store
			if (pcID == int(GemRB::GetVar("DLG_SPEAKER"))) {
				flag = std::string(1, char(154)); // dialog icon
			} else if (pcID == int(GemRB::GetVar("BARTER_PC")) && !GemRB::GetView("WIN_INV")) { // don't show in bags
				flag = std::string(1, char(155)); // shopping icon
			}
		}

		if (LUCommon::CanLevelUp(pcID)) {
			if (GameCheck::IsBG2OrEE()) {
				flag = flag + blank + std::string(1, char(255));
			} else {
				flag = std::string(1, char(255));
			}
		} else if (GameCheck::IsBG2OrEE()) {
			flag = flag + blank + blank;
		} else {
			flag.clear();
		}

		Control* flagLabel = GetControl(window, ScriptingId(199 + pcID));
		SetTextBytes(flagLabel, flag);

		//add effects on the portrait
		const std::string effects = GemRB::GetPlayerStates(pcID);
		const size_t numCols = (GameCheck::IsIWD2() || GameCheck::IsBG2EE()) ? 4 : 3;
		const size_t numEffects = effects.size();

		// calculate the partial row
		const size_t idx = numEffects % numCols;
		std::string states = effects.substr(0, idx);
		// now do any rows that are full
		for (size_t x = idx; x < numEffects; x++) {
			if ((x - idx) % numCols == 0) states.push_back('\n');
			states.push_back(effects[x]);
		}
		SetTextBytes(button, states);
	};

	const auto EnablePortrait = [&](Button* button) {
		SetVisible(button, true);
		const int pcID = int(GetValue(button));
		SetPicture(button, GemRB::GetPlayerPortrait(pcID, 1), "NOPORTSM");
		SetIcons(button);
		SetupDamageInfo(button);

		if (GUICommonWindows::HasSelectionChangeHandler()) {
			EnableBorder(button, FRAME_PC_SELECTED, pc == pcID);
		} else {
			EnableBorder(button, FRAME_PC_SELECTED, GemRB::GameIsPCSelected(pcID));
		}
	};

	for (Button* button : GetPortraitButtons(window)) {
		const int pcID = int(GetValue(button));
		if (pcID > GemRB::GetPartySize()) {
			SetVisible(button, false);
		} else if (pc && pcID != pc && GemRB::GetView("WIN_STORE") && GemRB::GetView("WIN_INV")) {
			// opened a bag in inventory
			SetVisible(button, false);
		} else if ((GemRB::GetPlayerStat(pcID, IE_STATE_ID) & STATE_DEAD) && GemRB::GetView("WIN_STORE") && !GemRB::GetView("WINHEAL")) {
			// dead pcs are hidden in all stores but temples
			SetVisible(button, false);
		} else {
			EnablePortrait(button);
		}
	}
}

}

}
