// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// Interface::GetGUIScriptEngine: GemRB loads its Python GUIScript plugin here. This port's
// GUI scripts are C++ (GUIScripts.h); the engine finds a module's function by the names the
// core passes and runs it. A function not ported yet is reported once.
#include "GUIScripts.h"
#include "CharGen.h"

#include "GameControl.h"
#include "Interface.h"
#include "Log.h"

#include <exception>
#include <functional>
#include <map>
#include <string>

namespace ie {

namespace {

using gs::Parameter;
using Function = std::function<Parameter(const ScriptEngine::FunctionParameters&)>;

template<void (*F)()>
Parameter Call(const ScriptEngine::FunctionParameters&)
{
	F();
	return Parameter();
}

// pst and iwd2 have their own GUIREC.py; the common one is ported
static bool GameCheck_IsPSTOrIWD2()
{
	return gs::GameCheck::IsPST() || gs::GameCheck::IsIWD2();
}

const std::map<std::string, Function>& Functions()
{
	static const std::map<std::string, Function> table = {
		{ "Game.EnterGame", [](const auto&) {
			 // GUIScripts/<game>/Game.py: BG2's is ported
			 if (!gs::GameCheck::IsBG2OrEE()) return gs::RunPending("Game", "EnterGame");
			 gs::Game::EnterGame();
			 return Parameter();
		 } },
		// GUIScripts/bg2: the start screen
		{ "Start.OnLoad", [](const auto&) {
			 if (!gs::GameCheck::IsBG2OrEE()) return gs::RunPending("Start", "OnLoad");
			 gs::Start::OnLoad();
			 return Parameter();
		 } },
		{ "Main.Init", Call<gs::Main::Init> },
		{ "Start2.OnLoad", Call<gs::Start2::OnLoad> },
		{ "StartOpt.OnLoad", Call<gs::StartOpt::OnLoad> },
		{ "QuitGame.OnLoad", Call<gs::QuitGame::OnLoad> },
		{ "DemoEnd.OnLoad", Call<gs::DemoEnd::OnLoad> },
		{ "TextScreen.StartTextScreen", Call<gs::TextScreen::StartTextScreen> },
		{ "LoadScreen.StartLoadScreen", Call<gs::LoadScreen::StartLoadScreen> },
		{ "MessageWindow.OnLoad", Call<gs::MessageWindow::OnLoad> },
		{ "MessageWindow.UpdateControlStatus", [](const auto& params) {
			 gs::MessageWindow::UpdateControlStatus(!params.empty() && params[0].template Value<bool>());
			 return Parameter();
		 } },
		{ "GUIWORLD.DialogStarted", Call<gs::GUIWORLD::DialogStarted> },
		{ "GUIWORLD.DialogEnded", Call<gs::GUIWORLD::DialogEnded> },
		{ "GUIWORLD.NextDialogState", Call<gs::GUIWORLD::NextDialogState> },
		{ "GUIWORLD.OpenContinueMessageWindow", Call<gs::GUIWORLD::OpenContinueMessageWindow> },
		{ "GUIWORLD.OpenEndMessageWindow", Call<gs::GUIWORLD::OpenEndMessageWindow> },
		{ "GUIWORLD.CloseContinueWindow", Call<gs::GUIWORLD::CloseContinueWindow> },
		{ "ActionsWindow.UpdateActionsWindow", Call<gs::ActionsWindow::UpdateActionsWindow> },
		{ "ActionsWindow.EmptyControls", Call<gs::ActionsWindow::EmptyControls> },
		{ "PortraitWindow.UpdatePortraitWindow", Call<gs::PortraitWindow::UpdatePortraitWindow> },
		{ "GUICommonWindows.SelectionChanged", Call<gs::GUICommonWindows::SelectionChanged> },
		{ "GUICommonWindows.CloseTopWindow", Call<gs::GUICommonWindows::CloseTopWindow> },
		// keymap.2da and the options bar call these with the pressed button, or none
		{ "GUIINV.ToggleInventoryWindow", [](const auto& params) {
			 gs::GUIINV::ToggleInventoryWindow(params.empty() ? nullptr : params[0].template Value<Control*>());
			 return Parameter();
		 } },
		{ "GUIINV.OpenInventoryWindow", [](const auto& params) {
			 gs::GUIINV::OpenInventoryWindow(params.empty() ? nullptr : params[0].template Value<Control*>());
			 return Parameter();
		 } },
		{ "GUIWORLD.DeathWindow", Call<gs::GUIWORLD::DeathWindow> },
		{ "GUIWORLD.DeathWindowPlot", [](const auto&) { // only IWD2's GUIWORLD.py has it
			 return GameCheck_IsPSTOrIWD2() ? gs::RunPending("GUIWORLD", "DeathWindowPlot") : Parameter();
		 } },
		{ "PartyReform.OpenReformPartyWindow", Call<gs::PartyReform::OpenReformPartyWindow> },
		{ "GUIOPT.OpenQuitMsgWindow", Call<gs::GUIOPT::OpenQuitMsgWindow> },
		// the rest of keymap.2da
		{ "CommonWindow.ToggleGUIHidden", Call<gs::CommonWindow::ToggleGUIHidden> },
		{ "CommonWindow.PortraitPanePress", Call<gs::CommonWindow::PortraitPanePress> },
		{ "MessageWindow.ToggleMenuWindow", Call<gs::MessageWindow::ToggleMenuWindow> },
		{ "MenuWindow.OnLockViewPress", Call<gs::MenuWindow::OnLockViewPress> },
		{ "GUICommon.LocationPressed", Call<gs::GUICommon::LocationPressed> },
		{ "GUICommon.ResolveKey", [](const auto&) { return Parameter(); } }, // does nothing in GemRB too
		{ "GUICommonWindows.ToggleAlwaysRun", [](const auto&) {
			 if (GameControl* gc = core->GetGameControl()) gc->ToggleAlwaysRun();
			 return Parameter();
		 } },
		{ "Clock.UpdateClock", Call<gs::Clock::UpdateClock> },
		{ "GUIMA.ToggleMapWindow", [](const auto& params) {
			 gs::GUIMA::ToggleMapWindow(params.empty() ? nullptr : params[0].template Value<Control*>());
			 return Parameter();
		 } },
		{ "GUIMA.OpenMapWindow", [](const auto& params) {
			 gs::GUIMA::OpenMapWindow(params.empty() ? nullptr : params[0].template Value<Control*>());
			 return Parameter();
		 } },
		{ "GUIMA.ShowMap", Call<gs::GUIMA::ShowMap> },
		{ "GUIMG.ToggleSpellWindow", [](const auto& params) {
			 if (GameCheck_IsPSTOrIWD2()) return gs::RunPending("GUIMG", "ToggleSpellWindow");
			 gs::GUIMG::ToggleSpellWindow(params.empty() ? nullptr : params[0].template Value<Control*>());
			 return Parameter();
		 } },
		{ "GUIMG.OpenMageWindow", [](const auto& params) {
			 if (GameCheck_IsPSTOrIWD2()) return gs::RunPending("GUIMG", "OpenMageWindow");
			 gs::GUIMG::OpenMageWindow(params.empty() ? nullptr : params[0].template Value<Control*>());
			 return Parameter();
		 } },
		{ "GUIMG.OpenSorcererWindow", [](const auto& params) {
			 if (GameCheck_IsPSTOrIWD2()) return gs::RunPending("GUIMG", "OpenSorcererWindow");
			 gs::GUIMG::OpenSorcererWindow(params.empty() ? nullptr : params[0].template Value<Control*>());
			 return Parameter();
		 } },
		{ "GUIMG.OpenSequencerWindow", [](const auto& params) {
			 if (GameCheck_IsPSTOrIWD2()) return gs::RunPending("GUIMG", "OpenSequencerWindow");
			 gs::GUIMG::OpenSequencerWindow();
			 return Parameter();
		 } },
		{ "GUIPR.TogglePriestWindow", [](const auto& params) {
			 if (GameCheck_IsPSTOrIWD2()) return gs::RunPending("GUIPR", "TogglePriestWindow");
			 gs::GUIPR::TogglePriestWindow(params.empty() ? nullptr : params[0].template Value<Control*>());
			 return Parameter();
		 } },
		{ "GUILOAD.OnLoad", [](const auto&) {
			 gs::GUILOAD::OnLoad();
			 return Parameter();
		 } },
		{ "GUILOAD.QuickLoadPressed", [](const auto&) {
			 gs::GUILOAD::QuickLoadPressed();
			 return Parameter();
		 } },
		{ "GUISAVE.OpenSaveWindow", [](const auto&) {
			 if (GameCheck_IsPSTOrIWD2()) return gs::RunPending("GUISAVE", "OpenSaveWindow");
			 gs::GUISAVE::OpenSaveWindow();
			 return Parameter();
		 } },
		{ "GUISAVE.QuickSavePressed", [](const auto&) {
			 if (GameCheck_IsPSTOrIWD2()) return gs::RunPending("GUISAVE", "QuickSavePressed");
			 gs::GUISAVE::QuickSavePressed();
			 return Parameter();
		 } },
		{ "GUIOPT.ToggleOptionsWindow", [](const auto& params) {
			 if (GameCheck_IsPSTOrIWD2()) return gs::RunPending("GUIOPT", "ToggleOptionsWindow");
			 gs::GUIOPT::ToggleOptionsWindow(params.empty() ? nullptr : params[0].template Value<Control*>());
			 return Parameter();
		 } },
		{ "GUIOPT.OpenOptionsWindow", [](const auto& params) {
			 if (GameCheck_IsPSTOrIWD2()) return gs::RunPending("GUIOPT", "OpenOptionsWindow");
			 gs::GUIOPT::OpenOptionsWindow(params.empty() ? nullptr : params[0].template Value<Control*>());
			 return Parameter();
		 } },
		{ "GUIPR.OpenPriestWindow", [](const auto& params) {
			 if (GameCheck_IsPSTOrIWD2()) return gs::RunPending("GUIPR", "OpenPriestWindow");
			 gs::GUIPR::OpenPriestWindow(params.empty() ? nullptr : params[0].template Value<Control*>());
			 return Parameter();
		 } },
		{ "GUIREC.ToggleRecordsWindow", [](const auto& params) {
			 if (GameCheck_IsPSTOrIWD2()) return gs::RunPending("GUIREC", "ToggleRecordsWindow");
			 gs::GUIREC::ToggleRecordsWindow(params.empty() ? nullptr : params[0].template Value<Control*>());
			 return Parameter();
		 } },
		{ "GUIREC.OpenRecordsWindow", [](const auto& params) {
			 if (GameCheck_IsPSTOrIWD2()) return gs::RunPending("GUIREC", "OpenRecordsWindow");
			 gs::GUIREC::OpenRecordsWindow(params.empty() ? nullptr : params[0].template Value<Control*>());
			 return Parameter();
		 } },
		// GUIScripts/<game>/GUIJRNL.py: BG2's is ported
		{ "GUIJRNL.ToggleJournalWindow", [](const auto& params) {
			 if (!gs::GameCheck::IsBG2OrEE()) return gs::RunPending("GUIJRNL", "ToggleJournalWindow");
			 gs::GUIJRNL::ToggleJournalWindow(params.empty() ? nullptr : params[0].template Value<Control*>());
			 return Parameter();
		 } },
		{ "GUIJRNL.OpenJournalWindow", [](const auto& params) {
			 if (!gs::GameCheck::IsBG2OrEE()) return gs::RunPending("GUIJRNL", "OpenJournalWindow");
			 gs::GUIJRNL::OpenJournalWindow(params.empty() ? nullptr : params[0].template Value<Control*>());
			 return Parameter();
		 } },
		{ "GUIMA.OpenTravelWindow", [](const auto& params) {
			 // GameScript passes the travel direction (WMPDirection, an enum, so an integer)
			 std::optional<int> travel;
			 if (!params.empty() && !params[0].IsNull()) {
				 if (params[0].Type() == typeid(long)) {
					 travel = int(params[0].template Value<long>());
				 } else if (params[0].Type() == typeid(unsigned long)) {
					 travel = int(params[0].template Value<unsigned long>());
				 }
			 }
			 gs::GUIMA::OpenTravelWindow(travel);
			 return Parameter();
		 } },
		{ "Container.OpenContainerWindow", Call<gs::GUIContainer::OpenContainerWindow> },
		{ "Container.CloseContainerWindow", Call<gs::GUIContainer::CloseContainerWindow> },
		{ "GUISTORE.OpenStoreWindow", Call<gs::GUISTORE::OpenStoreWindow> },
		{ "GUISTORE.CloseStoreWindow", Call<gs::GUISTORE::CloseStoreWindow> },
		{ "MenuWindow.RestPress", Call<gs::MenuWindow::RestPress> },
		{ "MenuWindow.AIPress", [](const auto&) {
			 gs::MenuWindow::AIPress();
			 return Parameter();
		 } },
		{ "MenuWindow.UpdateMenuWindowControls", Call<gs::MenuWindow::UpdateMenuWindowControls> },
		{ "Game.GameExpansion", [](const auto&) { // GUIScripts/bg2/Game.py
			 if (!gs::GameCheck::IsBG2OrEE()) return gs::RunPending("Game", "GameExpansion");
			 gs::Game::GameExpansion();
			 return Parameter();
		 } },
		{ "GUIMOVIE.OnLoad", Call<gs::GUIMOVIE::OnLoad> },
		{ "GUISONGS.OnLoad", Call<gs::GUISONGS::OnLoad> },
		{ "GUICommonWindows.UpdateAnimation", [](const auto&) { // only does something in pst
			 return gs::GemRB::HasResource("ANIMS", IE_2DA_CLASS_ID, true) ? gs::RunPending("GUICommonWindows", "UpdateAnimation") : Parameter();
		 } },
		{ "LUCommon.ApplyFeats", [](const auto&) { // only does something in iwd2
			 return gs::GameCheck::IsIWD2() ? gs::RunPending("LUCommon", "ApplyFeats") : Parameter();
		 } },
		{ "LUCommon.CanLevelUp", [](const auto& params) {
			 // the core passes InParty as an unsigned number (kept as unsigned long) and reads the answer as bool
			 return Parameter(gs::LUCommon::CanLevelUp(params.empty() ? 0 : int(params[0].template Value<unsigned long>())));
		 } },
	};
	return table;
}

class CppGUIScripts : public ScriptEngine {
public:
	bool Init() override { return true; }
	// the C++ modules are all there from the start
	bool LoadScript(const std::string&) override { return true; }
	Parameter RunFunction(const char* module, const char* function, const FunctionParameters& params, bool report_error) override
	{
		const std::string name = std::string(module ? module : "") + "." + (function ? function : "");
		const auto& table = Functions();
		auto it = table.find(name);
		if (it == table.end() && std::string_view(module ? module : "") == "ActionsWindow") {
			// the button handlers, which keymap.2da also names (Dialog, Group_Stop...)
			if (gs::ActionsWindow::RunHandler(function ? function : "")) return Parameter();
		}
		if (it == table.end()) {
			// GUIScripts/bg2: character creation
			const auto& steps = gs::CharGenScripts();
			const auto step = steps.find(module ? module : "");
			if (step != steps.end() && std::string_view(function ? function : "") == "OnLoad" && gs::GameCheck::IsBG2OrEE()) {
				try {
					step->second();
				} catch (const std::exception& e) {
					if (report_error) Log(LogLevel::Error, "GUIScript", "{} failed: {}", name, e.what());
				}
				return Parameter();
			}
			return gs::RunPending(module ? module : "", function ? function : "");
		}
		try {
			return it->second(params);
		} catch (const std::exception& e) {
			// a Python exception in GemRB: printed, and the game goes on
			if (report_error) Log(LogLevel::Error, "GUIScript", "{} failed: {}", name, e.what());
			return Parameter();
		}
	}
	bool ExecString(const std::string&, bool) override { return false; }
};

}

PluginHolder<ScriptEngine> Interface::GetGUIScriptEngine() const
{
	static PluginHolder<ScriptEngine> engine = std::make_shared<CppGUIScripts>();
	return engine;
}

}
