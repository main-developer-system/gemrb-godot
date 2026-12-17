// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/GUIOPT.py, GUIOPTControls.py and GUIOPTExtra.py: the options window
// with its video, audio, character sounds, gameplay, feedback and autopause windows, the
// quit confirmation, and GemRB's extra options (GUI enhancements and the INI editor).
// Saving and loading go through GUISAVE and GUILOAD, which report themselves until ported.
#include "GUIScripts.h"
#include "GUIDefines.h"

#include "Button.h"
#include "GameData.h"
#include "IniFile.h"
#include "Interface.h"
#include "Log.h"
#include "TableMgr.h"
#include "TextArea.h"
#include "Video.h"
#include "Window.h"

#include <filesystem>
#include <variant>

namespace ie::gs {

using namespace GUIClasses;

static constexpr Color ColorWhitish { 215, 215, 215, 255 };
// ie_sounds.py
static constexpr int GEM_SND_VOL_MUSIC = 1;
static constexpr int GEM_SND_VOL_AMBIENTS = 2;

static String FromUTF8(const std::string& s)
{
	return String(s.begin(), s.end());
}

// a Python value that is either a strref or a plain string (SetText accepts both)
using TextRef = std::variant<std::monostate, ieStrRef, String>;

static void SetTextRef(Control* ctrl, const TextRef& t)
{
	if (std::holds_alternative<ieStrRef>(t)) {
		SetText(ctrl, std::get<ieStrRef>(t));
	} else if (std::holds_alternative<String>(t)) {
		SetText(ctrl, std::get<String>(t));
	} else {
		SetText(ctrl, String()); // SetText (None)
	}
}

namespace GemRB {

// GemRB_SetGamma
void SetGamma(int brightness, int contrast)
{
	if (brightness < 0 || brightness > 40) {
		throw std::runtime_error("Brightness must be 0-40");
	}
	if (contrast < 0 || contrast > 5) {
		throw std::runtime_error("Contrast must be 0-5");
	}
	VideoDriver->SetGamma(brightness, contrast);
}

// GemRB_SetFullScreen
void SetFullScreen(int fullscreen)
{
	VideoDriver->SetFullscreenMode(fullscreen);
}

// GemRB_UpdateVolume: the music loop and ambient manager are not ported yet
void UpdateVolume(int type)
{
	if (type & 1) {
		RunPending("MusicLoop", "UpdateVolume");
	}
	if (type & 2) {
		RunPending("AmbientManager", "UpdateVolume");
	}
}

// GemRB_SaveConfig
bool SaveConfig()
{
	UpdateActorConfig(); // Button doesn't trigger this in its OnMouseUp handler where it calls SetVar
	return core->SaveConfig();
}

}

// ---- GUIOPTControls.py ----
namespace GUIOPTControls {

static ieStrRef STR_OPT_DONE()
{
	return GameCheck::IsPST() ? ieStrRef(1403) : ieStrRef(11973);
}

static ieStrRef STR_OPT_CANCEL()
{
	return GameCheck::IsPST() ? ieStrRef(4196) : ieStrRef(13727);
}

static Window* GetWindow()
{
	auto* win = static_cast<Window*>(GemRB::GetView("SUB_WIN", 1));
	return win ? win : static_cast<Window*>(GemRB::GetView("SUB_WIN", 0));
}

static bool HasMouseOver()
{
	return GameCheck::IsPST() || GameCheck::IsIWD2();
}

static Control* HelpTA()
{
	return static_cast<Control*>(GemRB::GetView("OPTHELP"));
}

// helpTA.SetText (the strref or text); a strref kept as the help text area's value
static void SetHelp(const TextRef& t)
{
	Control* help = HelpTA();
	if (!help) throw std::runtime_error("OPTHELP not found");
	SetTextRef(help, t);
}

static TextRef HelpDefault()
{
	Control* help = HelpTA();
	if (!help) return std::monostate();
	return ieStrRef(GetValue(help));
}

static void OptBuddyLabel(std::optional<ScriptingId> nameID, const TextRef& strRef = std::monostate(), const TextRef& focusedText = std::monostate(), const TextRef& defaultText = std::monostate())
{
	if (!nameID) {
		return;
	}

	Window* window = GetWindow();
	Button* button = GetControl<Button>(window, *nameID);
	if (GameCheck::IsPST()) {
		SetBAM(button, "GPERBU10", 0, 0);
	}
	SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::SET);
	SetState(button, IE_GUI_BUTTON_LOCKED);
	if (!std::holds_alternative<std::monostate>(strRef) && GameCheck::IsPST()) {
		SetTextRef(button, strRef);
	}

	Control* help_ta = HelpTA();
	if (help_ta && HasMouseOver()) {
		SetAction(button, [focusedText](Control*) { SetHelp(focusedText); }, Control::HoverBegin);
		SetAction(button, [defaultText](Control*) { SetHelp(defaultText); }, Control::HoverEnd);
	} else {
		OnPress(button, [focusedText](Control*) { SetHelp(focusedText); });
	}
}

Control* OptSlider(const TextRef& ctlhelp, ScriptingId slider_id, std::optional<ScriptingId> nameID, const TextRef& nameStrRef, const char* variable, std::function<void()> action = nullptr, Control::value_t value = 1)
{
	// Standard slider for option windows
	Window* window = GetWindow();
	Control* slider = GetControl(window, slider_id);
	Control* helpTA = HelpTA();

	SetVarAssoc(slider, variable, value);
	if (action) {
		SetAction(slider, [action](Control*) { action(); }, Control::ValueChange);
	} else {
		SetAction(slider, [ctlhelp](Control*) { SetHelp(ctlhelp); }, Control::ValueChange);
	}

	const TextRef helpValue = ieStrRef(GetValue(helpTA));
	OptBuddyLabel(nameID, nameStrRef, ctlhelp, helpValue);

	if (HasMouseOver()) {
		SetAction(slider, [ctlhelp](Control*) { SetHelp(ctlhelp); }, Control::HoverBegin);
		SetAction(slider, [](Control*) { SetHelp(HelpDefault()); }, Control::HoverEnd);
	}
	return slider;
}

Button* OptRadio(std::function<void()> action, ScriptingId button_id, std::optional<ScriptingId> nameID, const char* variable, Control::value_t value, const TextRef& nameStrRef = std::monostate(), const TextRef& focusedText = std::monostate(), const TextRef& defaultText = std::monostate())
{
	// Standard radio button for option windows
	Window* window = GetWindow();
	Button* button = GetControl<Button>(window, button_id);
	SetFlags(button, IE_GUI_BUTTON_RADIOBUTTON, BitOp::OR);
	OnPress(button, [action](Control*) { if (action) action(); });
	SetVarAssoc(button, variable, value);

	if (GameCheck::IsIWD2()) {
		SetSprites(button, "GBTNOPT4", 0, 0, 1, 2, 3);
	} else if (GameCheck::IsIWD1() || GameCheck::IsBG1()) {
		SetSprites(button, "TOGGLE", 0, 0, 1, 3, 2);
	}

	OptBuddyLabel(nameID, nameStrRef, focusedText, defaultText);
	return button;
}

Button* OptCheckbox(const TextRef& ctlhelp, ScriptingId button_id, std::optional<ScriptingId> nameID, const TextRef& nameStrRef, const char* variable, std::function<void()> handler = nullptr, Control::value_t value = 1)
{
	// Standard checkbox for option windows
	Window* window = GetWindow();
	Button* button = GetControl<Button>(window, button_id);
	SetFlags(button, IE_GUI_BUTTON_CHECKBOX, BitOp::OR);
	if (variable) {
		SetVarAssoc(button, variable, value);
	}

	if (GameCheck::IsBG2OrEE()) { // checked only in bg2 and bg2ee
		SetSprites(button, "ROUNDBUT", 0, 0, 1, 2, 3);
	} else if (GameCheck::IsIWD2()) {
		SetSprites(button, "GBTNOPT4", 0, 0, 1, 2, 3);
	} else if (GameCheck::IsIWD1() || GameCheck::IsBG1()) {
		SetSprites(button, "GMPPARBC", 3, 1, 2, 3, 5);
	} else if (GameCheck::IsPST()) {
		SetSprites(button, "GPERBUT4", 0, 0, 1, 2, 3);
	}

	auto callback = [ctlhelp](Control*) { SetHelp(ctlhelp); };
	if (handler) {
		OnPress(button, [handler](Control*) { handler(); });
	} else if (HasMouseOver()) {
		SetAction(button, callback, Control::HoverBegin);
	} else {
		OnPress(button, callback);
	}

	OptBuddyLabel(nameID, nameStrRef, ctlhelp, HelpDefault());
	return button;
}

void OptButton(std::function<void()> action, ScriptingId button_id, ieStrRef button_strref)
{
	// Standard subwindow button for option windows
	Window* window = GetWindow();
	Button* button = GetControl<Button>(window, button_id);
	OnPress(button, [action](Control*) { action(); });
	SetText(button, button_strref);
}

void OptDone(std::function<void()> action, ScriptingId button_id)
{
	// Standard `Done' button for option windows
	Window* window = GetWindow();
	Button* button = GetControl<Button>(window, button_id);
	SetText(button, STR_OPT_DONE()); // Done
	OnPress(button, [action](Control*) { action(); });
	MakeDefault(button);

	if (GameCheck::IsPST()) {
		SetVarAssoc(button, "Cancel", 0);
	}
}

void OptCancel(std::function<void()> action, ScriptingId button_id)
{
	// Standard `Cancel' button for option windows
	Window* window = GetWindow();
	Button* button = GetControl<Button>(window, button_id);
	SetText(button, STR_OPT_CANCEL()); // Cancel
	OnPress(button, [action](Control*) { action(); });
	MakeEscape(button);

	if (GameCheck::IsPST()) {
		SetVarAssoc(button, "Cancel", 1);
	}
}

Control* OptHelpText(ScriptingId text_id, const TextRef& text_strref)
{
	// Standard textarea with context help for option windows
	Window* window = GetWindow();
	Control* text = GetControl(window, text_id);
	SetTextRef(text, text_strref);
	AddAlias(text, "OPTHELP", 0, true);
	// text.SetValue (text_strref): only a strref fits a control's value
	if (std::holds_alternative<ieStrRef>(text_strref)) {
		text->SetValue(Control::value_t(std::get<ieStrRef>(text_strref)));
	}
	return text;
}

}

using namespace GUIOPTControls;

// ---- GUIOPTExtra.py ----
namespace GUIOPTExtra {

struct ControlIDs {
	ScriptingId win, help, done, cancel;
	std::array<std::optional<ScriptingId>, 9> slot; // '1'..'8'
	std::array<std::optional<ScriptingId>, 9> label; // '1t'..'8t'
};

static ControlIDs GetControlIDs()
{
	if (GameCheck::IsPST()) {
		return { 9, 1, 16, 17, { std::nullopt, 2, 3, 4, 5, 6, 7, 8, std::nullopt }, { std::nullopt, 9, 10, 11, 12, 13, 14, 15, std::nullopt } };
	}
	return { 10, 15, 11, 14, { std::nullopt, 1, 2, 3, 4, 5, 13, 25, 26 }, { std::nullopt, 17, 18, 19, 20, 21, 22, 24, 27 } };
}

static int ScreenW() { return GemRB::GetSystemVariable(SV_WIDTH); }
static int ScreenH() { return GemRB::GetSystemVariable(SV_HEIGHT); }

static void DeleteControl(Window* win, ScriptingId id)
{
	Control* ctrl = GetControl(win, id);
	if (!ctrl) return;
	ctrl->RemoveFromSuperview();
	delete ctrl;
}

static void CloseConfigWindow()
{
	static_cast<Window*>(GemRB::GetView("SUB_WIN", 1))->Close();
	GemRB::SaveConfig();
}

static Window* PrepareBlankWindow(const String& title, const String& introText, const std::vector<int>& usedControls, const std::vector<int>& usedPSTcontrols)
{
	const ControlIDs controlIDs = GetControlIDs();
	Window* window = GemRB::LoadWindow(controlIDs.win, "GUIOPT");
	{ const Color bg(0, 0, 0, 180); window->SetBackground(nullptr, &bg); }
	SetFrame(window, Region(0, 0, ScreenW(), ScreenH()));
	SetFlags(window, WF_BORDERLESS, BitOp::OR);
	AddAlias(window, "SUB_WIN", 1);

	Control* Title = GetControl(window, ScriptingId(-1 + 0x10000000));
	SetFrame(Title, Region(0, 10, ScreenW(), 20));
	SetText(Title, title);

	OptHelpText(controlIDs.help, introText);
	OptDone(CloseConfigWindow, controlIDs.done);
	OptCancel([window]() { window->Close(); }, controlIDs.cancel);

	for (int cid = 1; cid < 40; cid++) {
		bool used = GameCheck::IsPST() && std::find(usedPSTcontrols.begin(), usedPSTcontrols.end(), cid) != usedPSTcontrols.end();
		used = used || (!GameCheck::IsPST() && std::find(usedControls.begin(), usedControls.end(), cid) != usedControls.end());
		if (used) {
			DeleteControl(window, ScriptingId(cid + 0x10000000));
			continue;
		}
		DeleteControl(window, ScriptingId(cid + 0x10000000));
		DeleteControl(window, ScriptingId(cid));
	}
	return window;
}

struct KeyData {
	String key;
	std::string controlType;
	std::optional<std::string> value; // -1 in Python when not in the file
	String desc;
};

static std::vector<KeyData> PrepareINIKeyList()
{
	AutoTable iniMeta = core->gamedata->LoadTable("inimeta", false);
	std::vector<KeyData> coolKeys;
	if (iniMeta) {
		for (TableMgr::index_t ri = 0; ri < iniMeta->GetRowCount(); ri++) {
			const std::string key = iniMeta->GetRowName(ri);
			const std::string controlType = iniMeta->QueryField(key, "CONTROL");
			std::string cleanKey = key;
			std::replace(cleanKey.begin(), cleanKey.end(), '_', ' ');
			coolKeys.push_back({ FromUTF8(cleanKey), controlType, std::nullopt, String() });
		}
	}

	GemRB::SaveConfig(); // to ensure the files already exist
	const std::string iniFile = core->gamedata->IniConfig();
	IniFile config;
	if (auto s = DataStream::OpenFile((std::filesystem::path(core->gamedata->ConfigPath()) / ("gem-" + iniFile)).string())) {
		config.Open(*s);
	}

	const std::string defaultControlType; // deliberately invalid value
	auto find = [&coolKeys](const String& key) {
		return std::find_if(coolKeys.begin(), coolKeys.end(), [&key](const KeyData& k) { return k.key == key; });
	};
	for (const auto& section : config.Sections()) {
		if (section.name == "Movies" || section.name == "Multiplayer") {
			continue;
		}
		for (const auto& key : section.keyOrder) {
			const std::string& value = *section.Get(key);
			auto it = find(FromUTF8(key));
			if (it != coolKeys.end()) {
				it->value = value;
			} else {
				coolKeys.push_back({ FromUTF8(key), defaultControlType, value, String() });
			}
		}
	}

	static const std::vector<std::pair<const char*, const char*>> descs = {
		{ "Maximum Frame Rate", "Important: this is not drawing FPS! This setting determines how quickly the game ticks its own clock. The default of 30 means 15 ticks per second. This influences effect application, script action execution, walking and in general speeds up or slows down the gameplay." },
		{ "Zoom Lock", "Set to 0 to enable zooming in and out with the mouse wheel. Middle button click resets the zoom level." },
		{ "Cheats", "Toggle the availability of the debug console accessible with ctrl-space and cheat keys." },
		{ "Suppress Extra Difficulty Damage", "Scale up enemy damage at higher difficulty levels?" },
		{ "Maximum HP", "Roll HP on level up or use the maximum the dice allow?" },
		{ "Heal Party on Rest", "When resting outside, do you want to rest until fully healed? Healing spells will be cast every 8 hours, but this can still make you sleep for hundreds of days. You can fail quests that rely on timers." },
		{ "Infravision", "Color actors detected by infravision differently?" },
		{ "3E Thief Sneak Attack", "Use sneak attack damage calculations instead of the backstab multiplier?" },
		{ "Display Movie Subtitles", "Display subtitles in movies? Same as Display Subtitles." },
		{ "Display Subtitles", "Same as Display Movie Subtitles." },
		{ "Duplicate Floating Text", "Duplicate any floating text to the message window?" },
		{ "Subtitles", "Print character quotes (from their voice set) to the message window? Otherwise only the audio will play. Can also be used to override the two movie subtitle settings if they are disabled." },
		{ "Bored Timeout", "How often do pcs get bored and comment on it or area specifics." },
		{ "Hotkeys On Tooltips", "Should button tooltips show their associated hotkey?" },
		{ "HP Over Head", "Always display PC hitpoints over their heads, not just when pressing TAB?" },
		{ "EnableRollFeedback", "IWD2: the optional detailed feedback on combat and action rolls." },
		{ "Strref On", "Debug option to prefix every string with its string reference from dialog.tlk." },
		{ "DefaultCharGenPointsPool", "IWD2: the starting points to distribute when creating characters." },
	};
	for (const auto& [desc, text] : descs) {
		auto it = find(FromUTF8(desc));
		if (it == coolKeys.end()) {
			continue;
		}
		it->desc = FromUTF8(text);
	}
	return coolKeys;
}

static std::string GuessControlType(const KeyData& keyData)
{
	if (!keyData.controlType.empty()) {
		return keyData.controlType;
	}

	static const std::vector<String> special = { u"Bored Timeout", u"GUIEnhancements", u"Mouse Scroll Speed", u"Keyboard Scroll Speed",
						     u"Command Sound Frequency", u"Selection Sound Frequency", u"Auto Pause State", u"Gamma Correction" };
	const String& key = keyData.key;
	if (std::find(special.begin(), special.end(), key) != special.end() || key.find(u"Volume") != String::npos || key.find(u"Level") != String::npos) {
		return "textedit";
	}
	if (keyData.value && (*keyData.value == "0" || *keyData.value == "1")) {
		return "checkbox";
	}
	return "textedit";
}

static void AddKeyControls(Window* window, const KeyData& keyData, Point position, int offsetC, int offsetR, const String& introText)
{
	const std::string controlType = GuessControlType(keyData);
	const ScriptingId firstID = ScriptingId(offsetC * 1000 + offsetR);
	const ScriptingId secondID = ScriptingId(offsetC * 10000 + offsetR);
	const String desc = keyData.desc.empty() ? introText : keyData.desc;
	const int labelW = offsetC == 2 ? 200 : 250;

	Button* labelBtn = CreateButton(window, firstID, Region(position.x, position.y, labelW, 20));
	OptBuddyLabel(firstID, std::monostate(), desc, introText);
	SetFlags(labelBtn, IE_GUI_BUTTON_ALIGN_RIGHT, BitOp::OR);
	SetText(labelBtn, keyData.key);
	const Region btnFrame = GetFrame(labelBtn);

	if (controlType == "none") {
		if (keyData.key == u"Spacer") {
			SetText(labelBtn, String());
		}
		SetState(labelBtn, IE_GUI_BUTTON_DISABLED); // tooltip fix
		return;
	} else if (controlType == "checkbox") {
		CreateButton(window, secondID, Region(btnFrame.x + btnFrame.w + 10, position.y, 40, 25));
		const std::string key(keyData.key.begin(), keyData.key.end());
		// the variable name must outlive the control's association: keep it in a static store
		static std::vector<std::unique_ptr<std::string>> names;
		names.push_back(std::make_unique<std::string>(key));
		OptCheckbox(desc, secondID, std::nullopt, std::monostate(), names.back()->c_str());
	} else if (controlType == "textedit") {
		TextArea* secondCtrl = CreateTextArea(window, secondID, Region(btnFrame.x + btnFrame.w + 10, position.y + 5, 50, 20), "NORMAL");
		SetFlags(secondCtrl, IE_GUI_TEXTAREA_EDITABLE, BitOp::OR);
		SetColor(secondCtrl, ColorWhitish, TA_COLOR_NORMAL);
		SetText(secondCtrl, keyData.value ? FromUTF8(*keyData.value) : u"-1");
		const std::string key(keyData.key.begin(), keyData.key.end());
		SetAction(secondCtrl, [key, secondCtrl](Control*) {
			// int (secondCtrl.QueryText ()): Python raises on text that is not a number
			const String text = secondCtrl->QueryText();
			const std::string narrow(text.begin(), text.end());
			size_t used = 0;
			const int value = std::stoi(narrow, &used);
			GemRB::SetVar(key.c_str(), ieDword(value));
		}, Control::ValueChange);
	} else {
		Log(LogLevel::Message, "GUIScript", "Unhandled inimeta.2da control type: {}", controlType);
		return;
	}
}

static void OpenINIConfigWindow()
{
	const std::vector<KeyData> iniKeys = PrepareINIKeyList();
	const String iniFile = FromUTF8(core->gamedata->IniConfig());
	const String title = u"Detailed configuration from gem-" + iniFile;
	const String introText = u"Here you can change various settings that may otherwise not be exposed in the options window. It's the same as editing the [color=0xff0000]gem-" + iniFile + u"[/color] file directly.\n\nFirst some of the more interesting options are listed, then every other that appears in the file, except for the list of already seen movies. Some may require a restart to truly take effect.";
	Window* window = PrepareBlankWindow(title, introText, { 11, 14, 15, 16 }, { 1, 16, 17 });

	View* help = GemRB::GetView("OPTHELP");
	if (ScreenW() > 800) {
		SetFrame(help, Region((ScreenW() - 800) / 2, 50, 800, 80));
	} else {
		SetFrame(help, Region(10, 50, ScreenW() - 20, 80));
	}
	GemRB::Scroll(help, 0, 0, false);

	const int newRowH = 25;
	const int newRowW = 250 + 10 + 50;
	const int topStart = 150; // title + help + gaps
	int xSingleRowOffset;
	if (ScreenW() >= 800) {
		xSingleRowOffset = ScreenW() / 2 - newRowW - 30;
	} else {
		xSingleRowOffset = ScreenW() / 2 - 2 * newRowW / 3;
	}

	int i = 0;
	const int keyCount = int(iniKeys.size());
	int deepestPosition = 0;
	for (const KeyData& keyData : iniKeys) {
		int c, r;
		Point position;
		if (i > keyCount / 2 && ScreenW() >= 800) {
			c = 2;
			r = i - keyCount / 2;
			position = Point(ScreenW() / 2, topStart + newRowH * r);
		} else {
			c = 1;
			r = i;
			position = Point(xSingleRowOffset, topStart + newRowH * r);
		}
		if (position.y > deepestPosition) {
			deepestPosition = position.y;
		}
		AddKeyControls(window, keyData, position, c, r, introText);
		i += 1;
	}

	const int yDone = deepestPosition + newRowH + 30;
	Control* button = GetControl(window, GameCheck::IsPST() ? 16 : 11);
	const Region btnFrame = GetFrame(button);
	SetPos(button, ScreenW() / 2 + 10, yDone);
	button = GetControl(window, GameCheck::IsPST() ? 17 : 14);
	SetPos(button, ScreenW() / 2 - btnFrame.w - 10, yDone);
	CreateButton(window, 123, Region(0, yDone + btnFrame.h + 30, 5, 5));

	window->DisplayModal(Window::ModalShadow::Gray);
}

static void DeleteControlsFrom(Window* window, int first)
{
	for (int cid = first; cid < 40; cid++) {
		DeleteControl(window, ScriptingId(cid));
		DeleteControl(window, ScriptingId(cid + 0x10000000));
	}
}

static void OpenGUIEnhancementsWindow()
{
	static const std::array<String, 9> title = {
		u"",
		u"New color for empty containers",
		u"Autoidentify on item transfer",
		u"Open bag contents directly",
		u"Stop scrolling on focus loss",
		u"Outline learnable scrolls",
		u"Remember already identified items",
		u"Snap portrait window to top window",
		u"Dim dialog replies already picked"
	};
	static const std::array<String, 9> desc = {
		u"Here you can toggle various little improvements over the originals.",
		u"Chests, stashes and other containers will be drawn in grey when highlighted instead of the default color. This makes it easy to distinguish those you have already fully looted.",
		u"When moving items between pcs or containers, plus when opening an item description, try autoidentifying the item first to save a few clicks. It's still based on lore.",
		u"Skip displaying the bag/quiver/ammo belt description window and open their item list immediately instead.",
		u"When the mouse leaves the GemRB window, stop any area scrolling that was triggered near the border.",
		u"Lightly outline inventory slots with spell scrolls that can still be learned from.",
		u"Within the same session, remember any items that were identified. This means that if another of its kind is found, it will be autoidentified. And if you already have several copies, only identifying one is needed.",
		u"When a top window like the inventory or store is opened, move the portrait window next to it for easier switching between party members.",
		u"Since the game was loaded, show the dialog replies you already picked in a dimmed color when the same dialog offers them again."
	};

	const ControlIDs controlIDs = GetControlIDs();
	Window* window = GemRB::LoadWindow(controlIDs.win, "GUIOPT");
	AddAlias(window, "SUB_WIN", 1);
	SetFlags(window, WF_BORDERLESS, BitOp::OR);
	Control* Title = GetControl(window, ScriptingId(-1 + 0x10000000));
	String titleText = u"GemRB GUI enhancements";
	if (GameCheck::IsPST() || GameCheck::IsBG1()) {
		for (auto& ch : titleText) ch = char16_t(std::toupper(int(ch)));
	}
	SetText(Title, titleText);

	OptHelpText(controlIDs.help, desc[0]);
	OptDone(CloseConfigWindow, controlIDs.done);
	OptCancel([window]() { window->Close(); }, controlIDs.cancel);

	static const std::array<int, 9> flags = { 0, GE_CONTAINERS, GE_TRY_IDENTIFY_ON_TRANSFER, GE_ALWAYS_OPEN_CONTAINER_ITEMS, GE_UNFOCUS_STOPS_SCROLLING, GE_MARK_SCROLLS, GE_PERSISTENT_IDENTIFICATION, GE_SNAP_PORTWIN, GE_DIM_SPOKEN_CHOICES };
	for (size_t i = 1; i < 8; i++) {
		OptCheckbox(desc[i], *controlIDs.slot[i], controlIDs.label[i], title[i], "GUIEnhancements", nullptr, flags[i]);
	}
	const bool hasSlot8 = controlIDs.slot[8] && controlIDs.label[8] && GetControl(window, *controlIDs.slot[8]) && GetControl(window, *controlIDs.label[8]);
	if (hasSlot8) {
		OptCheckbox(desc[8], *controlIDs.slot[8], controlIDs.label[8], title[8], "GUIEnhancements", nullptr, flags[8]);
	}

	if (!GameCheck::IsPST()) {
		static const std::array<int, 10> cids = { 5, 6, 7, 8, 9, 11, 22, 27, 28, 31 };
		for (size_t idx = 0; idx < cids.size(); idx++) {
			Control* label = GetControl(window, ScriptingId(cids[idx] + 0x10000000));
			if (label && idx < 8) {
				SetText(label, title[idx + 1]);
			}
		}
	}

	DeleteControlsFrom(window, hasSlot8 ? 28 : 26);
	window->DisplayModal(Window::ModalShadow::Gray);
}

static void OpenGemRBOptionsWindow()
{
	Window* window = GemRB::LoadWindow(GameCheck::IsPST() ? 4 : 5, "GUIOPT");

	Button* Button1 = GetControl<Button>(window, 0);
	OnPress(Button1, [](Control*) { OpenGUIEnhancementsWindow(); });
	SetText(Button1, u"Enhancements");
	MakeDefault(Button1);

	Button* Button2 = GetControl<Button>(window, 1);
	OnPress(Button2, [](Control*) { OpenINIConfigWindow(); });
	SetText(Button2, u"Hidden options");

	Button* Back = GetControl<Button>(window, 2);
	OnPress(Back, [window](Control*) { window->Close(); });
	SetText(Back, u"Back");

	Control* text = GetControl(window, 3);
	SetText(text, u"Extra configuration windows and GemRB-only option setting.");

	window->DisplayModal(Window::ModalShadow::Gray);
}

void AddGemRBOptionsButton(Window* window, const Region& frame, int xOff, int yOff, const ResRef& sprite, int cycle = 0)
{
	Button* extraOpts = CreateButton(window, 50, Region(frame.x + xOff, frame.y + yOff, frame.w, frame.h));
	if (GameCheck::IsBG2EE()) {
		if (sprite == ResRef("GUIOSTCL")) { // can't do this in the caller
			RunPending("GUIOPTExtra", "AddGemRBOptionsButton (ReparentSubview)");
		}
		SetFlags(extraOpts, IE_GUI_BUTTON_CAPS, BitOp::OR);
		SetText(extraOpts, u"GemRB   options");
	} else {
		if (GameCheck::IsBG2()) {
			SetFlags(extraOpts, IE_GUI_BUTTON_CAPS, BitOp::OR);
		}
		SetText(extraOpts, u"GemRB options");
	}

	if (GameCheck::IsIWD1() || GameCheck::IsIWD2()) {
		SetSprites(extraOpts, sprite, cycle, 1, 2, 0, 3);
	} else { // PST, bg2ee, bg2
		SetSprites(extraOpts, sprite, cycle, 0, 1, 2, 3);
	}
	OnPress(extraOpts, [](Control*) { OpenGemRBOptionsWindow(); });
}

}

// ---- GUIOPT.py ----
namespace GUIOPT {

static Window* QuitMsgWindow = nullptr;

static void OpenQuitMsgWindow();
static void LoadGamePress();
static void OpenSaveMsgWindow();
static void OpenVideoOptionsWindow();
static void OpenAudioOptionsWindow();
static void OpenGameplayOptionsWindow();
static void OpenHotkeyOptionsWindow();
static void OpenMovieWindow();

static void InitOptionsWindow(Window* window)
{
	// Open main options window

	GUIContainer::CloseContainerWindow();

	Button* ReturnButton = GetControl<Button>(window, 11);
	SetText(ReturnButton, ieStrRef(10308));
	OnPress(ReturnButton, [window](Control*) { window->Close(); });
	MakeEscape(ReturnButton);

	Button* button = GetControl<Button>(window, 10);
	SetText(button, ieStrRef(13731));
	OnPress(button, [](Control*) { OpenQuitMsgWindow(); });

	button = GetControl<Button>(window, 5);
	SetText(button, ieStrRef(13729));
	OnPress(button, [](Control*) { LoadGamePress(); });

	button = GetControl<Button>(window, 6);
	SetText(button, ieStrRef(13730));
	OnPress(button, [](Control*) { OpenSaveMsgWindow(); });

	button = GetControl<Button>(window, 7);
	SetText(button, ieStrRef(17162));
	OnPress(button, [](Control*) { OpenVideoOptionsWindow(); });

	button = GetControl<Button>(window, 8);
	SetText(button, ieStrRef(17164));
	OnPress(button, [](Control*) { OpenAudioOptionsWindow(); });

	button = GetControl<Button>(window, 9);
	SetText(button, ieStrRef(17165));
	OnPress(button, [](Control*) { OpenGameplayOptionsWindow(); });

	Control* VersionLabel = GetControl(window, 0x1000000b);
	SetText(VersionLabel, u"GemRB v0.9.5-git"); // GemRB.Version (GEMRB_STRING of the GemRB this ports)

	Button* MoviesButton = nullptr;
	if (GameCheck::IsIWD2()) {
		Button* KeyboardButton = GetControl<Button>(window, 13);
		SetText(KeyboardButton, ieStrRef(33468));
		OnPress(KeyboardButton, [](Control*) { OpenHotkeyOptionsWindow(); });

		MoviesButton = GetControl<Button>(window, 14);
		SetText(MoviesButton, ieStrRef(15415));
		OnPress(MoviesButton, [](Control*) { OpenMovieWindow(); });
	}

	Region frame = GetFrame(ReturnButton);
	if (GameCheck::IsIWD2()) {
		frame = GetFrame(MoviesButton);
		GUIOPTExtra::AddGemRBOptionsButton(window, frame, 0, 110, "GBTNLRG2");
	} else if (GameCheck::IsBG2()) {
		GUIOPTExtra::AddGemRBOptionsButton(window, frame, 0, -40, "GUBOTC", 1);
	} else if (GameCheck::IsAnyEE()) {
		GUIOPTExtra::AddGemRBOptionsButton(window, frame, 0, -50, "GUIOSTCL");
	} else if (GameCheck::IsBG1()) {
		GUIOPTExtra::AddGemRBOptionsButton(window, frame, 0, 55, "BIGBUTT");
	} else if (GameCheck::IsIWD1()) {
		GUIOPTExtra::AddGemRBOptionsButton(window, frame, 0, 50, "STONEOPT", 1);
	}
}

static GUICommonWindows::TopWinLoader& Loader(bool toggle)
{
	static GUICommonWindows::TopWinLoader toggleLoader = GUICommonWindows::CreateTopWinLoader(2, "GUIOPT", GUICommonWindows::ToggleWindow, InitOptionsWindow, nullptr, true);
	static GUICommonWindows::TopWinLoader openLoader = GUICommonWindows::CreateTopWinLoader(2, "GUIOPT", GUICommonWindows::OpenWindowOnce, InitOptionsWindow, nullptr, true);
	return toggle ? toggleLoader : openLoader;
}

Window* ToggleOptionsWindow(Control* btn) { return Loader(true)(btn); }
Window* OpenOptionsWindow(Control* btn) { return Loader(false)(btn); }

static void TrySavingConfiguration()
{
	if (!GemRB::SaveConfig()) {
		Log(LogLevel::Message, "GUIScript", "ARGH, could not write config to disk!!");
	}
}

static void PreselectRadioGroup(const char* variable, Control::value_t value, const std::vector<ScriptingId>& buttonIds, Window* window)
{
	for (ScriptingId i : buttonIds) {
		Button* button = GetControl<Button>(window, i);
		if (GetValue(button) == value) {
			SetState(button, IE_GUI_BUTTON_SELECTED);
		} else {
			SetState(button, IE_GUI_BUTTON_ENABLED);
		}
	}
	GemRB::SetVar(variable, ieDword(value));
}

static void CloseSubWin0()
{
	static_cast<Window*>(GemRB::GetView("SUB_WIN", 0))->Close();
	TrySavingConfiguration();
}

static void SetGfxCorrection()
{
	const int Brightness = int(GemRB::GetVar("Brightness Correction"));
	int Gamma = int(GemRB::GetVar("Gamma Correction"));
	if (GameCheck::IsHOW() || GameCheck::IsIWD2()) { // 10/11 ticks
		Gamma /= 2;
	}
	GemRB::SetGamma(Brightness, Gamma);
}

static void DisplayHelpFullScreen()
{
	SetText(static_cast<Control*>(GemRB::GetView("OPTHELP")), ieStrRef(18000));
	GemRB::SetFullScreen(int(GemRB::GetVar("Full Screen")));
}

static void DisplayHelpBPP()
{
	SetText(static_cast<Control*>(GemRB::GetView("OPTHELP")), ieStrRef(17205));
}

static void OpenVideoOptionsWindow()
{
	// Open video options window
	Window* window = GemRB::LoadWindow(6, "GUIOPT");
	AddAlias(window, "SUB_WIN", 0);
	SetFlags(window, WF_BORDERLESS, BitOp::OR);

	OptHelpText(33, ieStrRef(18038));
	OptDone(CloseSubWin0, 21);
	OptCancel(CloseSubWin0, 32);

	if (!GameCheck::IsAnyEE()) {
		OptSlider(ieStrRef(17203), 3, 35, ieStrRef(17129), "Brightness Correction", []() {
			SetText(static_cast<Control*>(GemRB::GetView("OPTHELP")), ieStrRef(17203));
			SetGfxCorrection();
		}, 4);
		OptSlider(ieStrRef(17204), 22, 36, ieStrRef(17128), "Gamma Correction", []() {
			SetText(static_cast<Control*>(GemRB::GetView("OPTHELP")), ieStrRef(17204));
			SetGfxCorrection();
		});
	}

	const char* Variable = "BitsPerPixel";
	const Control::value_t Value = GemRB::GetVar(Variable);
	const std::vector<ScriptingId> ButtonIds = { 5, 6, 7 };
	if (!GameCheck::IsAnyEE()) {
		OptRadio(DisplayHelpBPP, ButtonIds[0], 37, Variable, 16, std::monostate(), ieStrRef(17205), ieStrRef(18038));
		OptRadio(DisplayHelpBPP, ButtonIds[1], 37, Variable, 24, std::monostate(), ieStrRef(17205), ieStrRef(18038));
		OptRadio(DisplayHelpBPP, ButtonIds[2], 37, Variable, 32, std::monostate(), ieStrRef(17205), ieStrRef(18038));
		PreselectRadioGroup(Variable, Value, ButtonIds, window);
	}

	OptCheckbox(ieStrRef(18000), 9, GameCheck::IsAnyEE() ? 15 : 38, ieStrRef(17131), "Full Screen", DisplayHelpFullScreen);
	if (!GameCheck::IsAnyEE()) {
		OptCheckbox(ieStrRef(20620), 51, 50, ieStrRef(20617), "Translucent Shadows");
		OptCheckbox(ieStrRef(15135), 40, 44, ieStrRef(17134), "SoftMirrorBlt");
		OptCheckbox(ieStrRef(18006), 41, 46, ieStrRef(17136), "SoftSrcKeyBlt"); // software standard blit
		OptCheckbox(ieStrRef(18007), 42, 48, ieStrRef(17135), "SoftBltFast"); // software transparent blit
	}

	if (GameCheck::IsIWD1() || GameCheck::IsIWD2()) {
		OptCheckbox(ieStrRef(15141), 56, 52, ieStrRef(14447), "TranslucentBlt");
		OptCheckbox(ieStrRef(18004), 57, 54, ieStrRef(14578), "StaticAnims");
	}

	window->DisplayModal(Window::ModalShadow::Gray);
}

static void DisplayHelpCommandSounds()
{
	SetText(static_cast<Control*>(GemRB::GetView("OPTHELP")), ieStrRef(18016));
}

static void DisplayHelpSelectionSounds()
{
	SetText(static_cast<Control*>(GemRB::GetView("OPTHELP")), ieStrRef(11352));
}

static void OpenCharacterSoundsWindow()
{
	// Open character sounds window
	Window* window = GemRB::LoadWindow(12, "GUIOPT");
	AddAlias(window, "SUB_WIN", 1);
	SetFlags(window, WF_BORDERLESS, BitOp::OR);

	OptHelpText(16, ieStrRef(18041));
	OptDone([window]() { window->Close(); }, 24);
	OptCancel([window]() { window->Close(); }, 25);

	OptCheckbox(ieStrRef(18015), 5, 20, ieStrRef(17138), "Subtitles");
	OptCheckbox(ieStrRef(18013), 6, 18, ieStrRef(17139), "Attack Sounds");
	OptCheckbox(ieStrRef(18014), 7, 19, ieStrRef(17140), "Footsteps");

	const char* Variable = "Command Sounds Frequency";
	Control::value_t Value = GemRB::GetVar(Variable);
	std::vector<ScriptingId> ButtonIds = { 8, 9, 10 };
	OptRadio(DisplayHelpCommandSounds, ButtonIds[0], 21, Variable, 3);
	OptRadio(DisplayHelpCommandSounds, ButtonIds[1], 21, Variable, 2);
	OptRadio(DisplayHelpCommandSounds, ButtonIds[2], 21, Variable, 1);
	PreselectRadioGroup(Variable, Value, ButtonIds, window);

	Variable = "Selection Sounds Frequency";
	Value = GemRB::GetVar(Variable);
	ButtonIds = { 58, 59, 60 };
	OptRadio(DisplayHelpSelectionSounds, ButtonIds[0], 57, Variable, 3);
	OptRadio(DisplayHelpSelectionSounds, ButtonIds[1], 57, Variable, 2);
	OptRadio(DisplayHelpSelectionSounds, ButtonIds[2], 57, Variable, 1);
	PreselectRadioGroup(Variable, Value, ButtonIds, window);

	window->DisplayModal(Window::ModalShadow::Gray);
}

static void OpenAudioOptionsWindow()
{
	// Open audio options window
	Window* window = GemRB::LoadWindow(7, "GUIOPT");
	AddAlias(window, "SUB_WIN", 0);
	SetFlags(window, WF_BORDERLESS, BitOp::OR);

	OptHelpText(14, ieStrRef(18040));
	OptDone(CloseSubWin0, 24);
	OptCancel(CloseSubWin0, 25);
	OptButton(OpenCharacterSoundsWindow, 13, ieStrRef(17778));

	OptSlider(ieStrRef(18008), 1, 16, ieStrRef(16514), "Volume Ambients", []() {
		SetText(static_cast<Control*>(GemRB::GetView("OPTHELP")), ieStrRef(18008));
		GemRB::UpdateVolume(GEM_SND_VOL_AMBIENTS);
	}, 10);
	OptSlider(ieStrRef(18009), 2, 17, ieStrRef(16515), "Volume SFX", nullptr, 10);
	OptSlider(ieStrRef(18010), 3, 18, ieStrRef(16512), "Volume Voices", nullptr, 10);
	OptSlider(ieStrRef(18011), 4, 19, ieStrRef(16511), "Volume Music", []() {
		SetText(static_cast<Control*>(GemRB::GetView("OPTHELP")), ieStrRef(18011));
		GemRB::UpdateVolume(GEM_SND_VOL_MUSIC);
	}, 10);
	OptSlider(ieStrRef(18012), 22, 20, ieStrRef(16546), "Volume Movie", nullptr, 10);

	if (!GameCheck::IsAnyEE()) {
		OptCheckbox(ieStrRef(18022), 26, 28, ieStrRef(20689), "Environmental Audio");
	}

	window->DisplayModal(Window::ModalShadow::Gray);
}

static void OpenFeedbackOptionsWindow()
{
	// Open feedback options window
	Window* window = GemRB::LoadWindow(9, "GUIOPT");
	AddAlias(window, "SUB_WIN", 1);
	SetFlags(window, WF_BORDERLESS, BitOp::OR);

	OptHelpText(28, ieStrRef(18043));
	GemRB::SetVar("Circle Feedback", GemRB::GetVar("GUI Feedback Level") - 1);

	OptDone([window]() { window->Close(); }, 26);
	OptCancel([window]() { window->Close(); }, 27);

	OptSlider(ieStrRef(18024), 8, 30, ieStrRef(13688), "Circle Feedback", []() {
		SetText(static_cast<Control*>(GemRB::GetView("OPTHELP")), ieStrRef(18024));
		GemRB::SetVar("GUI Feedback Level", GemRB::GetVar("Circle Feedback") + 1);
	});
	OptSlider(ieStrRef(18025), 9, 31, ieStrRef(17769), "Locator Feedback Level");

	OptCheckbox(ieStrRef(18026), 10, 32, ieStrRef(17149), "Effect Text Level", nullptr, 1);
	OptCheckbox(ieStrRef(18027), 11, 33, ieStrRef(17150), "Effect Text Level", nullptr, 2);
	OptCheckbox(ieStrRef(18028), 12, 34, ieStrRef(17151), "Effect Text Level", nullptr, 4);
	OptCheckbox(ieStrRef(18029), 13, 35, ieStrRef(17152), "Effect Text Level", nullptr, 8);
	OptCheckbox(ieStrRef(18030), 14, 36, ieStrRef(17181), "Effect Text Level", nullptr, 16);
	OptCheckbox(ieStrRef(18031), 15, 37, ieStrRef(17153), "Effect Text Level", nullptr, 32);
	GemRB::SetVar("Effect Text Level", GemRB::GetVar("Effect Text Level") | 64);

	window->DisplayModal(Window::ModalShadow::Gray);
}

static void OpenAutopauseOptionsWindow()
{
	// Open autopause options window
	Window* window = GemRB::LoadWindow(10, "GUIOPT");
	AddAlias(window, "SUB_WIN", 1);
	SetFlags(window, WF_BORDERLESS, BitOp::OR);

	OptHelpText(15, ieStrRef(18044));
	OptDone([window]() { window->Close(); }, 11);
	OptCancel([window]() { window->Close(); }, 14);

	OptCheckbox(ieStrRef(18032), 1, 17, ieStrRef(17155), "Auto Pause State", nullptr, 4); // hit
	OptCheckbox(ieStrRef(18033), 2, 18, ieStrRef(17156), "Auto Pause State", nullptr, 8); // wounded
	OptCheckbox(ieStrRef(18034), 3, 19, ieStrRef(17157), "Auto Pause State", nullptr, 16); // dead
	OptCheckbox(ieStrRef(18035), 4, 20, ieStrRef(17158), "Auto Pause State", nullptr, 2); // attacked
	OptCheckbox(ieStrRef(18036), 5, 21, ieStrRef(17159), "Auto Pause State", nullptr, 1); // weapon unusable
	OptCheckbox(ieStrRef(18037), 13, 22, ieStrRef(17160), "Auto Pause State", nullptr, 32); // target gone
	OptCheckbox(ieStrRef(10640), 25, 24, ieStrRef(10639), "Auto Pause State", nullptr, 64); // end of round
	if (GameCheck::IsIWD2() || GameCheck::IsIWD1()) {
		OptCheckbox(ieStrRef(23514), 30, 31, ieStrRef(23516), "Auto Pause State", nullptr, 128); // enemy sighted
		OptCheckbox(ieStrRef(18560), 26, 28, ieStrRef(16519), "Auto Pause State", nullptr, 256); // trap found
		OptCheckbox(ieStrRef(26311), 36, 37, ieStrRef(26310), "Auto Pause State", nullptr, 512); // spell cast
		OptCheckbox(ieStrRef(24888), 33, 34, ieStrRef(10574), "Auto Pause Center", nullptr, 1);
	} else if (GetControl(window, 26)) {
		OptCheckbox(ieStrRef(23514), 26, 27, ieStrRef(23516), "Auto Pause State", nullptr, 128); // enemy sighted
	}

	if (GameCheck::IsBG2() || GameCheck::IsAnyEE()) {
		OptCheckbox(ieStrRef(31872), 31, 33, ieStrRef(31875), "Auto Pause State", nullptr, 512); // spell cast
		OptCheckbox(ieStrRef(58171), 34, 30, ieStrRef(57354), "Auto Pause State", nullptr, 256); // trap found
		OptCheckbox(ieStrRef(10571), 37, 36, ieStrRef(10574), "Auto Pause Center", nullptr, 1);
	}

	window->DisplayModal(Window::ModalShadow::Gray);
}

static void OpenGameplayOptionsWindow()
{
	// Open gameplay options window
	Window* window = GemRB::LoadWindow(8, "GUIOPT");
	AddAlias(window, "SUB_WIN", 0);
	SetFlags(window, WF_BORDERLESS, BitOp::OR);

	OptHelpText(40, ieStrRef(18042));
	OptDone(CloseSubWin0, 7);
	OptCancel(CloseSubWin0, 20);

	OptSlider(ieStrRef(18017), 1, 21, ieStrRef(17143), "Tooltips", []() {
		SetText(static_cast<Control*>(GemRB::GetView("OPTHELP")), ieStrRef(18017));
		core->ApplyTooltipDelay();
	}, 10);
	OptSlider(ieStrRef(18018), 2, 22, ieStrRef(17144), "Mouse Scroll Speed", []() {
		SetText(static_cast<Control*>(GemRB::GetView("OPTHELP")), ieStrRef(18018));
		core->SetMouseScrollSpeed(int(GemRB::GetVar("Mouse Scroll Speed")));
	}, 5);
	OptSlider(ieStrRef(18019), 3, 23, ieStrRef(17145), "Keyboard Scroll Speed", nullptr, 5);
	OptSlider(ieStrRef(18020), 12, 24, ieStrRef(13911), "Difficulty Level", nullptr);
	if (GemRB::GetVar("Nightmare Mode") == 1) {
		SetDisabled(GetControl(window, 12), true);
	}

	OptCheckbox(ieStrRef(18021), 14, 25, ieStrRef(13697), "Always Dither");
	OptCheckbox(ieStrRef(18023), 19, 27, ieStrRef(17182), "Gore");
	OptCheckbox(ieStrRef(11797), 42, 44, ieStrRef(11795), "Infravision");
	OptCheckbox(ieStrRef(20619), 47, 46, ieStrRef(20618), "Weather");
	if (GameCheck::IsBG2() || GameCheck::IsAnyEE()) {
		OptCheckbox(ieStrRef(2242), 50, 48, ieStrRef(2241), "Heal Party on Rest");
	} else if (GameCheck::IsIWD2() || GameCheck::IsIWD1()) {
		OptCheckbox(ieStrRef(15136), 50, 49, ieStrRef(17378), "Maximum HP");
	}

	OptButton(OpenFeedbackOptionsWindow, 5, ieStrRef(17163));
	OptButton(OpenAutopauseOptionsWindow, 6, ieStrRef(17166));
	if (GameCheck::IsBG2() || GameCheck::IsAnyEE()) {
		OptButton(OpenHotkeyOptionsWindow, 51, ieStrRef(816));
	}

	window->DisplayModal(Window::ModalShadow::Gray);
}

static void OpenMovieWindow()
{
	// iwd2's movie window plays movies, which this engine does not do yet
	RunPending("GUIOPT", "OpenMovieWindow");
}

static void OpenSaveMsgWindow()
{
	GemRB::SetVar("QuitAfterSave", 0);
	RunPending("GUISAVE", "OpenSaveWindow");
}

static void LoadGamePress()
{
	// GemRB.SetNextScript ("GUILOAD"): the load screen is not ported yet
	RunPending("GUILOAD", "OnLoad");
}

static void CloseQuitMsgWindow()
{
	if (QuitMsgWindow) {
		QuitMsgWindow->Close();
	}
	QuitMsgWindow = nullptr;
	GemRB::SetVar("AskAndExit", 0);
}

static void SaveGamePress()
{
	CloseQuitMsgWindow();
	GemRB::SetVar("QuitAfterSave", 1);
	RunPending("GUISAVE", "OpenSaveWindow");
}

static void QuitGamePress()
{
	if (GemRB::GetVar("AskAndExit") == 1) {
		core->QuitFlag |= QF_EXITGAME; // GemRB.Quit
		return;
	}

	CloseQuitMsgWindow();
	GUICommonWindows::CloseTopWindow();
	core->QuitFlag = QF_QUITGAME; // GemRB.QuitGame
	// GemRB.SetNextScript ("Start"): the start screen is not ported yet
	RunPending("Start", "OnLoad");
}

static void OpenQuitMsgWindow()
{
	if (QuitMsgWindow) {
		return;
	}

	Window* window = QuitMsgWindow = GemRB::LoadWindow(5, "GUIOPT");
	SetFlags(window, WF_BORDERLESS, BitOp::OR);

	Button* button = GetControl<Button>(window, 0);
	SetText(button, ieStrRef(15589));
	OnPress(button, [](Control*) { SaveGamePress(); });
	if (GemRB::GetView("GC") != nullptr) {
		SetState(button, IE_GUI_BUTTON_ENABLED);
	} else {
		SetState(button, IE_GUI_BUTTON_DISABLED);
	}

	button = GetControl<Button>(window, 1);
	SetText(button, ieStrRef(15417));
	OnPress(button, [](Control*) { QuitGamePress(); });
	MakeDefault(button);

	button = GetControl<Button>(window, 2);
	SetText(button, GUIOPTControls::STR_OPT_CANCEL());
	OnPress(button, [](Control*) { CloseQuitMsgWindow(); });
	MakeEscape(button);

	SetText(GetControl(window, 3), ieStrRef(16456));

	window->DisplayModal(Window::ModalShadow::Gray);
}

static void OpenHotkeyOptionsWindow()
{
	Log(LogLevel::Message, "GUIScript", "TODO: implement OpenHotkeyOptionsWindow!");
}

}
}
