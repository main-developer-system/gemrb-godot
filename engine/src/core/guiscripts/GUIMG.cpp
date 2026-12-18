// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/GUIMG.py: the mage (and sorcerer) spellbook, with the spell info,
// remove and unmemorize windows, the contingency list and the contingency and sequencer
// builder that the engine opens (InterfaceGUI's OpenSequencerWindow). Also the
// GUICommon spellbook helpers and Spellbook.GetMemorizedSpells.
#include "GUIScripts.h"
#include "GUIDefines.h"

#include "Actor.h"
#include "Button.h"
#include "EventMgr.h"
#include "GameData.h"
#include "Interface.h"
#include "Label.h"
#include "Log.h"
#include "Spellbook.h"
#include "TableMgr.h"
#include "TextArea.h"
#include "Window.h"
#include "ie_stats.h"

#include <algorithm>
#include <map>

namespace ie::gs {

using namespace GUIClasses;

// GUIDefines.py
static constexpr int A_ANI_BLEND = 2;
static constexpr int A_ANI_PLAYONCE = 8;

static String ToString(long value)
{
	const std::string s = std::to_string(value);
	return String(s.begin(), s.end());
}

// ---- GUICommon.py ----
namespace GUICommon {

bool CantUseSpellbookWindow(int pc, bool priest)
{
	if (GameCheck::IsIWD2()) {
		return false;
	}

	const std::string ClassName = GetClassRowName(pc);
	bool CantCast;
	if (priest) {
		CantCast = CommonTables::ClassSkills->QueryField(ClassName, "DRUIDSPELL") == "*";
		CantCast &= CommonTables::ClassSkills->QueryField(ClassName, "CLERICSPELL") == "*";
	} else {
		CantCast = CommonTables::ClassSkills->QueryField(ClassName, "MAGESPELL") == "*";
	}
	return CantCast;
}

int GetGUISpellButtonCount()
{
	if (GameCheck::HasHOW() || GameCheck::IsBG2OrEE()) {
		return 24;
	}
	return 20;
}

// AdjustWindowVisibility is in GUIINV.cpp

}

// ---- Spellbook.py ----
namespace Spellbook {

std::vector<MemoSpell> GetMemorizedSpells(int actor, int BookType, int level)
{
	std::vector<MemoSpell> memoSpells;
	std::vector<ResRef> spellResRefs;

	const int spellCount = GemRB::GetMemorizedSpellsCount(actor, BookType, level, false);
	for (int i = 0; i < spellCount; i++) {
		const GemRB::MemorizedSpell Spell0 = GemRB::GetMemorizedSpell(actor, BookType, level, i);
		const auto pos = std::find(spellResRefs.begin(), spellResRefs.end(), Spell0.SpellResRef);
		if (pos != spellResRefs.end()) {
			MemoSpell& spell = memoSpells[size_t(pos - spellResRefs.begin())];
			spell.KnownCount += 1;
			spell.MemoCount += Spell0.Flags;
			continue;
		}

		spellResRefs.push_back(Spell0.SpellResRef);
		const auto info = GemRB::GetSpell(Spell0.SpellResRef);
		if (!info) throw std::runtime_error("GetMemorizedSpells: spell not found");
		MemoSpell spell;
		spell.info = *info;
		spell.KnownCount = 1;
		spell.MemoCount = Spell0.Flags;
		spell.SpellIndex = i;
		memoSpells.push_back(spell);
	}
	return memoSpells;
}

}

// ---- GUIMG.py ----
namespace GUIMG {

static Window* MageWindow = nullptr;
static int MageSpellLevel = 0;
static bool Sorcerer = false;
static Window* OtherWindow = nullptr;
static std::optional<std::vector<std::vector<ResRef>>> Exclusions;
static std::optional<std::vector<std::pair<ieStrRef, ieStrRef>>> ContCond, ContTarg;
static int SpellType = 0;
static int Level = 1;
static std::optional<int> spellLevelOffset;
static Control* ToggleArgs = nullptr; // ToggleSpellWindow.Args

static ResRef FlashResRef()
{
	// Not in GemRB: the BG2 demo has no FLASHBR, and without one the book would not refresh
	if (GameCheck::IsBG2OrEE() && GemRB::HasResource("FLASHBR", IE_BAM_CLASS_ID, true)) return "FLASHBR";
	return "FLASH";
}

static void InitMageWindow(Window* window);
static void UpdateMageWindow(Window* window);
static void MageSelectionChanged(Window* oldwin);
static void OpenContingenciesWindow();
static void MagePrevLevelPress();
static void MageNextLevelPress();
static void RefreshMageLevel();
static void OpenMageSpellInfoWindow(const GemRB::SpellInfo& spell, const std::string& kind, int currentIndex);
static void OnMageMemorizeSpell(Control* btn);
static void OpenMageSpellUnmemorizeWindow(Control* btn);
static void OnMageUnmemorizeSpell(Control* btn);
static void OnMageRemoveSpell(int spellIndex);

static GUICommonWindows::TopWinLoader& Loader(int id, bool toggle)
{
	static GUICommonWindows::TopWinLoader toggleMage = GUICommonWindows::CreateTopWinLoader(2, "GUIMG", GUICommonWindows::ToggleWindow, InitMageWindow, MageSelectionChanged, true);
	static GUICommonWindows::TopWinLoader openMage = GUICommonWindows::CreateTopWinLoader(2, "GUIMG", GUICommonWindows::OpenWindowOnce, InitMageWindow, MageSelectionChanged, true);
	static GUICommonWindows::TopWinLoader toggleSorcerer = GUICommonWindows::CreateTopWinLoader(8, "GUIMG", GUICommonWindows::ToggleWindow, InitMageWindow, MageSelectionChanged, true);
	static GUICommonWindows::TopWinLoader openSorcerer = GUICommonWindows::CreateTopWinLoader(8, "GUIMG", GUICommonWindows::OpenWindowOnce, InitMageWindow, MageSelectionChanged, true);
	if (id == 2) return toggle ? toggleMage : openMage;
	return toggle ? toggleSorcerer : openSorcerer;
}

Window* ToggleMageWindow(Control* btn) { return Loader(2, true)(btn); }
Window* OpenMageWindow(Control* btn) { return Loader(2, false)(btn); }
Window* ToggleSorcererWindow(Control* btn) { return Loader(8, true)(btn); }
Window* OpenSorcererWindow(Control* btn) { return Loader(8, false)(btn); }

Window* ToggleSpellWindow(Control* btn)
{
	// added game check, since although sorcerers have almost no use for their spellbook, there's no other way to quickly check spell descriptions
	const int pc = GemRB::GameGetSelectedPCSingle();
	Sorcerer = GameCheck::IsBG2OrEE() && Spellbook::HasSorcererBook(pc) > 0;
	ToggleArgs = btn;

	if (Sorcerer) {
		return ToggleSorcererWindow(btn);
	}
	return ToggleMageWindow(btn);
}

// GWindow.DeleteControl
static void DeleteControl(Window* win, ScriptingId id)
{
	Control* ctrl = GetControl(win, id);
	if (!ctrl) return;
	ctrl->RemoveFromSuperview();
	delete ctrl;
}

static void InitMageWindow(Window* window)
{
	MageWindow = window;

	Button* button = GetControl<Button>(MageWindow, 1);
	OnPress(button, [](Control*) { MagePrevLevelPress(); });
	SetHotKey(button, GEM_LEFT, 0, true);

	button = GetControl<Button>(MageWindow, 2);
	OnPress(button, [](Control*) { MageNextLevelPress(); });
	SetHotKey(button, GEM_RIGHT, 0, true);

	// contingencies
	button = GetControl<Button>(MageWindow, 55);
	if (GameCheck::IsAnyEE()) {
		button = GetControl<Button>(MageWindow, 59);
	}
	if (button) {
		OnPress(button, [](Control*) { OpenContingenciesWindow(); });
		const int pc = GemRB::GameGetSelectedPCSingle();
		if (GemRB::CountEffects(pc, "CastSpellOnCondition", -1, -1) + GemRB::CountEffects(pc, "Sequencer:Store", -1, -1) == 0) {
			if (GameCheck::IsAnyEE()) {
				SetVisible(button, false);
			} else {
				SetState(button, IE_GUI_BUTTON_DISABLED);
				SetText(button, String());
			}
		} else {
			SetState(button, IE_GUI_BUTTON_ENABLED);
			SetText(button, ieStrRef(34586));
			if (GameCheck::IsAnyEE()) {
				SetVisible(button, true);
			}
		}
	}

	//setup level buttons
	if (GameCheck::IsBG2()) {
		spellLevelOffset = 56;
	} else if (GameCheck::IsAnyEE()) {
		spellLevelOffset = 61;
	}
	if (spellLevelOffset) {
		for (int i = 0; i < 9; i++) {
			button = GetControl<Button>(MageWindow, ScriptingId(*spellLevelOffset + i));
			OnPress(button, [](Control*) { RefreshMageLevel(); });
			SetFlags(button, IE_GUI_BUTTON_RADIOBUTTON, BitOp::OR);
			SetVarAssoc(button, "MageSpellLevel", i);
		}

		button = GetControl<Button>(MageWindow, ScriptingId(*spellLevelOffset + MageSpellLevel));
		SetState(button, IE_GUI_BUTTON_SELECTED);
	}

	// Setup memorized spells buttons
	if (!Sorcerer) {
		for (int i = 0; i < 12; i++) {
			button = GetControl<Button>(MageWindow, ScriptingId(3 + i));
			SetBorder(button, 0, Color(0, 0, 0, 64), false, true);
			SetSprites(button, "SPELFRAM", 0, 0, 0, 0, 0);
			SetState(button, IE_GUI_BUTTON_LOCKED);
			SetAnimation(button, ResRef());
			SetVarAssoc(button, "Memorized", i);
		}
	}

	// reposition from a 4x3 grid to the bottom or top
	// for mages that's the memoed spells, for sorcerers the known
	if (GameCheck::IsBG2EE()) {
		for (int i = 0; i < 12; i++) {
			button = GetControl<Button>(MageWindow, ScriptingId(3 + i + 24 * int(Sorcerer)));
			const int row = i / 4;
			const int col = i % 4;
			const int width = 54 + 8 * (1 + int(Sorcerer)); // slot + padding
			int x, y;
			// don't bother transposing 4x3 grid to 3x4 grid
			if (Sorcerer) {
				const Region frame = GetFrame(button);
				x = frame.x - (314 - 166);
				y = frame.y - (536 - 234);
			} else {
				x = 100 + row * width * 4 + col * width + 66 * int(Sorcerer);
				y = 644;
			}
			SetPos(button, x, y);
			// the bam isn't centered, so let's cheat
			SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::OR);
		}

		// some extra slot button, sorcerer button and a label on a button
		DeleteControl(MageWindow, 51);
		if (Sorcerer) {
			DeleteControl(MageWindow, 59);
		} else {
			DeleteControl(MageWindow, 0x10000000 + 51);
		}
	}

	// Setup book spells buttons
	for (int i = 0; i < GUICommon::GetGUISpellButtonCount(); i++) {
		button = GetControl<Button>(MageWindow, ScriptingId(27 + i));
		SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::SET);
		SetState(button, IE_GUI_BUTTON_LOCKED);
		button->SetValue(Control::value_t(i));
	}

	UpdateMageWindow(MageWindow);
}

static String SpellNameOf(const ResRef& ref)
{
	const auto spell = GemRB::GetSpell(ref);
	if (!spell) throw std::runtime_error("UpdateMageWindow: spell not found");
	return GemRB::GetString(spell->SpellName);
}

static void UpdateMageWindow(Window* window)
{
	const int pc = GemRB::GameGetSelectedPCSingle();
	const int spelltype = IE_SPELL_TYPE_WIZARD;
	const int level = MageSpellLevel;
	const int max_mem_cnt = GemRB::GetMemorizableSpellsCount(pc, spelltype, level, true);

	GUICommon::AdjustWindowVisibility(window, pc, GUICommon::CantUseSpellbookWindow(pc, false));

	Control* label = GetControl(window, 0x10000032);
	if (GameCheck::IsBG2OrEE()) {
		GemRB::SetToken("SPELLLEVEL", ToString(level + 1));
		SetText(label, ieStrRef(10345));
	} else {
		GemRB::SetToken("LEVEL", ToString(level + 1));
		SetText(label, ieStrRef(12137));
	}

	label = GetControl(window, 0x10000035);
	SetText(label, GemRB::GetPlayerName(pc, 0));

	const int known_cnt = GemRB::GetKnownSpellsCount(pc, spelltype, level);
	const int mem_cnt = GemRB::GetMemorizedSpellsCount(pc, spelltype, level, false);
	const int true_mem_cnt = GemRB::GetMemorizedSpellsCount(pc, spelltype, level, true);
	if (!Sorcerer) {
		for (int i = 0; i < 12; i++) {
			Button* button = GetControl<Button>(window, ScriptingId(3 + i));
			if (i < mem_cnt) {
				const GemRB::MemorizedSpell ms = GemRB::GetMemorizedSpell(pc, spelltype, level, i);
				SetSpellIcon(button, ms.SpellResRef, 0);
				if (!GameCheck::IsBG2EE()) {
					SetFlags(button, IE_GUI_BUTTON_PICTURE, BitOp::SET);
				}
				if (ms.Flags) {
					OnPress(button, [](Control* b) { OpenMageSpellUnmemorizeWindow(b); });
				} else {
					OnPress(button, [](Control* b) { OnMageUnmemorizeSpell(b); });
				}
				const auto spell = GemRB::GetSpell(ms.SpellResRef);
				if (!spell) throw std::runtime_error("UpdateMageWindow: spell not found");
				OnRightPress(button, [spell = *spell](Control*) { OpenMageSpellInfoWindow(spell, "Memorized", -1); });
				EnableBorder(button, 0, ms.Flags == 0);
				SetTooltip(button, spell->SpellName);
			} else {
				if (i < max_mem_cnt) {
					SetFlags(button, IE_GUI_BUTTON_NORMAL, BitOp::SET);
				} else {
					SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::SET);
				}
				OnPress(button, nullptr);
				OnRightPress(button, nullptr);
				SetTooltip(button, String());
				EnableBorder(button, 0, false);
			}
		}
	} else {
		label = GetControl(window, 0x10000040);
		if (known_cnt) {
			// we give sorcerers all charges for all the spells, so some extra math is needed
			SetText(label, GemRB::GetString(ieStrRef(61256)) + u" " + ToString(true_mem_cnt / known_cnt) + u"/" + ToString(max_mem_cnt));
		} else {
			SetText(label, String());
		}
	}

	// bg2 sorted the spells
	std::vector<std::pair<ResRef, int>> knownSpells;
	for (int i = 0; i < known_cnt; i++) {
		knownSpells.emplace_back(GemRB::GetKnownSpell(pc, spelltype, level, i), i);
	}
	if (GameCheck::IsBG2OrEE() || GameCheck::IsBGEE()) {
		std::stable_sort(knownSpells.begin(), knownSpells.end(), [](const auto& a, const auto& b) {
			return SpellNameOf(a.first) < SpellNameOf(b.first);
		});
	}

	const int btncount = GUICommon::GetGUISpellButtonCount();
	int i = 0;
	for (i = 0; i < known_cnt; i++) {
		Button* button = GetControl<Button>(window, ScriptingId(27 + i));
		const ResRef& ks = knownSpells[size_t(i)].first;
		button->SetValue(Control::value_t(knownSpells[size_t(i)].second));
		SetSpellIcon(button, ks, 0);
		OnPress(button, [](Control* b) { OnMageMemorizeSpell(b); });
		const auto spell = GemRB::GetSpell(ks);
		if (!spell) throw std::runtime_error("UpdateMageWindow: spell not found");
		// spell['CurrentIndex'] = i, saved for later
		OnRightPress(button, [spell = *spell, i](Control* b) { OpenMageSpellInfoWindow(spell, b->DictVariable().c_str(), i); });
		SetTooltip(button, spell->SpellName);
	}

	if (known_cnt == 0) {
		i = -1;
	} else {
		i = known_cnt - 1;
	}
	for (i = i + 1; i < btncount; i++) {
		Button* button = GetControl<Button>(window, ScriptingId(27 + i));
		SetFlags(button, IE_GUI_BUTTON_PICTURE, BitOp::NAND);
		OnPress(button, nullptr);
		OnRightPress(button, nullptr);
		SetTooltip(button, String());
		EnableBorder(button, 0, false);
	}
}

static void MageSelectionChanged(Window* oldwin)
{
	// added game check, since although sorcerers have almost no use for their spellbook, there's no other way to quickly check spell descriptions
	UpdateMageWindow(oldwin);
	const int pc = GemRB::GameGetSelectedPCSingle();
	Sorcerer = GameCheck::IsBG2OrEE() && Spellbook::HasSorcererBook(pc);
	if (Sorcerer) {
		OpenSorcererWindow(ToggleArgs);
	} else {
		OpenMageWindow(ToggleArgs);
	}
}

static void MagePrevLevelPress()
{
	if (MageSpellLevel > 0) {
		MageSpellLevel = MageSpellLevel - 1;
		GemRB::SetVar("MageSpellLevel", ieDword(MageSpellLevel));
		RefreshMageLevel();
	}
}

static void MageNextLevelPress()
{
	if (MageSpellLevel < 8) {
		MageSpellLevel = MageSpellLevel + 1;
		GemRB::SetVar("MageSpellLevel", ieDword(MageSpellLevel));
		RefreshMageLevel();
	}
}

static void RefreshMageLevel()
{
	MageSpellLevel = int(GemRB::GetVar("MageSpellLevel"));
	if (spellLevelOffset) {
		Button* button = GetControl<Button>(MageWindow, ScriptingId(*spellLevelOffset + MageSpellLevel));
		SetState(button, IE_GUI_BUTTON_SELECTED);
	}
	UpdateMageWindow(MageWindow);
}

static void OpenMageSpellRemoveWindow(Window* parentWin, int spellIndex);

static void OpenMageSpellInfoWindow(const GemRB::SpellInfo& spell, const std::string& kind, int currentIndex)
{
	Window* window = GemRB::LoadWindow(3, "GUIMG");

	//back
	Button* button = GetControl<Button>(window, 5);
	SetText(button, ieStrRef(15416));
	OnPress(button, [window](Control*) { window->Close(); });

	//erase
	button = GetControl<Button>(window, 6);
	if (button) {
		if (kind == "Memorized" || Sorcerer) {
			OnPress(button, nullptr);
			SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::SET);
		} else {
			OnPress(button, [window, currentIndex](Control*) { OpenMageSpellRemoveWindow(window, currentIndex); });
			SetText(button, ieStrRef(63668));
		}
	}

	SetText(GetControl(window, 0x0fffffff), spell.SpellName);
	button = GetControl<Button>(window, 2);
	SetSpellIcon(button, spell.SpellResRef, 1);
	Control* text = GetControl(window, 3);
	SetText(text, spell.SpellDesc);
	window->SetEventProxy(text);
	window->DisplayModal(Window::ModalShadow::Gray);
}

static void OnMageMemorizeSpell(Control* btn)
{
	const int pc = GemRB::GameGetSelectedPCSingle();
	const int level = MageSpellLevel;
	const int spelltype = IE_SPELL_TYPE_WIZARD;
	Window* window = btn->GetWindow();

	auto Complete = [pc, level, window](Control*) {
		const int mem_cnt = GemRB::GetMemorizedSpellsCount(pc, spelltype, level, false);
		Button* AnimBtn = GetControl<Button>(window, ScriptingId(mem_cnt + 2));
		SetAnimation(AnimBtn, FlashResRef(), 0, A_ANI_PLAYONCE | A_ANI_BLEND);
		SetAction(AnimBtn, [window](Control*) { UpdateMageWindow(window); }, Button::Action::EndReached);
		UpdateMageWindow(window);
	};

	const int index = int(GetValue(btn));
	if (GemRB::MemorizeSpell(pc, spelltype, level, index)) {
		GemRB::PlaySound("GAM_24");
		SetAnimation(static_cast<Button*>(btn), FlashResRef(), 0, A_ANI_PLAYONCE | A_ANI_BLEND);
		SetAction(btn, Complete, Button::Action::EndReached);
	}
}

static Window* LoadConfirmWindow()
{
	if (GameCheck::IsBG2OrEE()) {
		return GemRB::LoadWindow(101, "GUIMG");
	}
	return GemRB::LoadWindow(5, "GUIMG");
}

static void OpenMageSpellRemoveWindow(Window* parentWin, int spellIndex)
{
	Window* window = LoadConfirmWindow();

	// "Are you sure you want to ....?"
	SetText(GetControl(window, 3), ieStrRef(63745));

	// Remove
	Button* button = GetControl<Button>(window, 0);
	SetText(button, ieStrRef(17507));
	OnPress(button, [window, parentWin, spellIndex](Control*) {
		OnMageRemoveSpell(spellIndex);
		window->Close();
		parentWin->Close();
	});
	MakeDefault(button);

	// Cancel
	button = GetControl<Button>(window, 1);
	SetText(button, ieStrRef(13727));
	OnPress(button, [window](Control*) { window->Close(); });
	MakeEscape(button);

	window->DisplayModal(Window::ModalShadow::Gray);
}

static void OpenMageSpellUnmemorizeWindow(Control* btn)
{
	Window* window = LoadConfirmWindow();

	// "Are you sure you want to ....?"
	SetText(GetControl(window, 3), ieStrRef(11824));

	// Remove
	Button* button = GetControl<Button>(window, 0);
	SetText(button, ieStrRef(17507));
	button->SetValue(GetValue(btn));
	OnPress(button, [window](Control* b) {
		OnMageUnmemorizeSpell(b);
		window->Close();
	});
	MakeDefault(button);

	// Cancel
	button = GetControl<Button>(window, 1);
	SetText(button, ieStrRef(13727));
	OnPress(button, [window](Control*) { window->Close(); });
	MakeEscape(button);

	window->DisplayModal(Window::ModalShadow::Gray);
}

static void OnMageUnmemorizeSpell(Control* btn)
{
	const int pc = GemRB::GameGetSelectedPCSingle();
	const int level = MageSpellLevel;
	const int spelltype = IE_SPELL_TYPE_WIZARD;

	const int index = int(GetValue(btn));
	if (GemRB::UnmemorizeSpell(pc, spelltype, level, index)) {
		GemRB::PlaySound("GAM_44");
		Button* button = GetControl<Button>(MageWindow, ScriptingId(index + 3));
		SetAnimation(button, FlashResRef(), 0, A_ANI_PLAYONCE | A_ANI_BLEND);
		SetAction(button, [](Control*) { UpdateMageWindow(MageWindow); }, Button::Action::EndReached);
	}
}

static void OnMageRemoveSpell(int spellIndex)
{
	const int pc = GemRB::GameGetSelectedPCSingle();
	const int level = MageSpellLevel;
	const int spelltype = IE_SPELL_TYPE_WIZARD;

	//remove spell from book
	GemRB::RemoveSpell(pc, spelltype, level, spellIndex);
	UpdateMageWindow(MageWindow);
}

// ---- contingencies and sequencers ----

static TextArea* ContingencyTextArea = nullptr;
static Button* TypeButton = nullptr;
static Button* OkButton = nullptr;
static int MaxLevel = 0, Target = 0, Count = 0;
static int pc = 0;
static ResRef Spell1, Spell2, Spell3, Source;
static std::map<ResRef, int> SpellList; // sorted like Python's sorted keys

static void LoadCondition()
{
	AutoTable Table = core->gamedata->LoadTable("contcond");
	ContCond.emplace();
	for (TableMgr::index_t i = 0; i < Table->GetRowCount(); i++) {
		//get the condition's name and description
		ContCond->emplace_back(ieStrRef(std::strtol(Table->QueryField(i, 0).c_str(), nullptr, 0)), ieStrRef(std::strtol(Table->QueryField(i, 1).c_str(), nullptr, 0)));
	}

	Table = core->gamedata->LoadTable("conttarg");
	ContTarg.emplace();
	for (TableMgr::index_t i = 0; i < Table->GetRowCount(); i++) {
		ContTarg->emplace_back(ieStrRef(std::strtol(Table->QueryField(i, 0).c_str(), nullptr, 0)), ieStrRef(std::strtol(Table->QueryField(i, 1).c_str(), nullptr, 0)));
	}
}

static void LoadExclusions()
{
	AutoTable ExclusionTable = core->gamedata->LoadTable("contingx");
	const TableMgr::index_t Columns = ExclusionTable->GetColumnCount();
	const TableMgr::index_t Rows = ExclusionTable->GetRowCount();
	Exclusions.emplace();
	for (TableMgr::index_t i = 0; i < Columns; i++) {
		Exclusions->emplace_back();
		for (TableMgr::index_t j = 0; j < Rows; j++) {
			const std::string& spell = ExclusionTable->QueryField(j, i);
			if (spell.empty() || spell[0] == '*') {
				break;
			}
			Exclusions->back().emplace_back(spell); // ResRef compares case-insensitively
		}
	}
}

static void BuildSpellList(int pc, int spelltype, int level)
{
	if (!Exclusions) {
		LoadExclusions();
	}

	SpellList.clear();
	std::vector<Spellbook::MemoSpell> memoedSpells = Spellbook::GetMemorizedSpells(pc, spelltype, level);

	// are we a sorcerer-style?
	const bool SorcererBook = Spellbook::HasSorcererBook(pc);

	std::vector<ResRef> names;
	for (const auto& s : memoedSpells) {
		names.push_back(s.info.SpellResRef);
	}

	if (SorcererBook) {
		int dec = 0;
		for (const ResRef* selected : { &Spell1, &Spell2, &Spell3 }) {
			if (std::find(names.begin(), names.end(), *selected) != names.end()) {
				dec += 1;
			}
		}
		// decrease count for all spells
		if (dec > 0) {
			for (auto& ms : memoedSpells) {
				ms.MemoCount -= dec;
			}
		}
	} else {
		for (auto& s : memoedSpells) {
			for (const ResRef* selected : { &Spell1, &Spell2, &Spell3 }) {
				if (s.info.SpellResRef == *selected) {
					s.MemoCount -= 1;
				}
			}
		}
	}

	for (const auto& s : memoedSpells) {
		if (s.MemoCount < 1) {
			continue;
		}
		const ResRef& spell = s.info.SpellResRef;
		const auto& excl = (*Exclusions)[size_t(level)];
		if (std::find(excl.begin(), excl.end(), spell) != excl.end()) {
			continue;
		}
		SpellList[spell] = s.MemoCount;
	}
}

static void ContingencyHelpSpell();
static void UpdateSpellList();

static void DeleteSpell(int which)
{
	if (which <= 1) Spell1 = Spell2;
	if (which <= 2) Spell2 = Spell3;
	Spell3 = ResRef();
	SetText(ContingencyTextArea, String());
	UpdateSpellList();
}

static void UpdateSpellList()
{
	Window* window = OtherWindow;
	const int Type = SpellType ? IE_SPELL_TYPE_PRIEST : IE_SPELL_TYPE_WIZARD;

	Control* label = GetControl(window, 0x1000001d);
	GemRB::SetToken("LEVEL", ToString(Level));
	SetText(label, ieStrRef(12137));

	BuildSpellList(pc, Type, Level - 1);
	std::vector<ResRef> names;
	for (const auto& [name, count] : SpellList) names.push_back(name);
	const size_t cnt = names.size();
	size_t j = 0;
	for (ScriptingId i = 11; i < 22; i++) {
		Button* button = GetControl<Button>(window, i);
		SetFont(button, "NUMBER");
		SetFlags(button, IE_GUI_BUTTON_ALIGN_RIGHT | IE_GUI_BUTTON_ALIGN_BOTTOM, BitOp::OR);
		if (j < cnt) {
			SetSpellIcon(button, names[j], 1);
			SetText(button, ToString(SpellList[names[j]]));
			SetVarAssoc(button, "PickedSpell", Control::value_t(j));
			OnPress(button, [](Control*) { ContingencyHelpSpell(); });
			SetState(button, IE_GUI_BUTTON_ENABLED);
		} else {
			SetSpellIcon(button, ResRef());
			SetText(button, String());
			SetState(button, IE_GUI_BUTTON_DISABLED);
		}
		j = j + 1;
	}

	Button* button = GetControl<Button>(window, 22);
	SetSpellIcon(button, Spell1, 1);
	OnPress(button, [](Control*) { DeleteSpell(1); });
	button = GetControl<Button>(window, 23);
	SetSpellIcon(button, Spell2, 1);
	OnPress(button, [](Control*) { DeleteSpell(2); });
	button = GetControl<Button>(window, 24);
	SetSpellIcon(button, Spell3, 1);
	OnPress(button, [](Control*) { DeleteSpell(3); });

	if (Spell1.IsEmpty()) {
		SetState(OkButton, IE_GUI_BUTTON_DISABLED);
	} else {
		SetState(OkButton, IE_GUI_BUTTON_ENABLED);
	}
}

static void ContTypePressed()
{
	Control* label = GetControl(OtherWindow, 0x10000002);
	SpellType = int(GemRB::GetVar("SpellType"));
	if (SpellType) {
		SetText(label, ieStrRef(54352));
		SetText(TypeButton, ieStrRef(18039));
	} else {
		SetText(label, ieStrRef(21836));
		SetText(TypeButton, ieStrRef(7204));
	}
	UpdateSpellList();
}

static ResRef DefendedSuffix(const ResRef& source)
{
	// Source+"d": ResRefs hold 8 characters, as Python's string would be cut by ResRefFromPy
	std::string name = source.c_str();
	name += "d";
	return ResRef(name.substr(0, 8));
}

static void ContingencyOk()
{
	//set the storage
	if (Target == 2) {
		GemRB::ApplyEffect(pc, "Sequencer:Store", 0, 0, Spell1, Spell2, Spell3, Source);
	} else {
		GemRB::ApplyEffect(pc, "CastSpellOnCondition", int(GemRB::GetVar("ContTarg")), int(GemRB::GetVar("ContCond")), Spell1, Spell2, Spell3, Source);
	}

	//set the innate
	if (GemRB::LearnSpell(pc, DefendedSuffix(Source), LS_MEMO)) {
		Log(LogLevel::Error, "ContingencyOk", "Failed to learn sequencer/contingency!");
	}
	OtherWindow->Close();
}

static void ContingencyCancel()
{
	GemRB::SetPlayerStat(pc, IE_IDENTIFYMODE, 0);
	OtherWindow->Close();
}

static void ContingencyHelpSpell()
{
	std::vector<ResRef> names;
	for (const auto& [name, count] : SpellList) names.push_back(name);
	const size_t i = GemRB::GetVar("PickedSpell");
	if (i >= names.size()) throw std::runtime_error("ContingencyHelpSpell: list index out of range");
	const ResRef spell = names[i];
	if (Spell1.IsEmpty() && Count > 0) {
		Spell1 = spell;
	} else if (Spell2.IsEmpty() && Count > 1) {
		Spell2 = spell;
	} else if (Spell3.IsEmpty() && Count > 2) {
		Spell3 = spell;
	}

	const auto spl = GemRB::GetSpell(spell);
	if (!spl) throw std::runtime_error("ContingencyHelpSpell: spell not found");
	SetText(ContingencyTextArea, spl->SpellDesc);
	UpdateSpellList();
}

// GTextArea.SetOptions (list, varname, val)
static void SetOptions(TextArea* ta, const std::vector<ieStrRef>& options, const char* varname, Control::value_t val)
{
	std::vector<SelectOption> TAOptions;
	for (size_t i = 0; i < options.size(); i++) {
		TAOptions.emplace_back(int(i), GemRB::GetString(options[i]));
	}
	ta->SetSelectOptions(TAOptions, false);
	if (varname) {
		SetVarAssoc(ta, varname, val);
	}
}

void OpenSequencerWindow()
{
	if (!ContCond) {
		LoadCondition();
	}

	Level = 1;
	Spell1 = ResRef();
	Spell2 = ResRef();
	Spell3 = ResRef();

	//the target player (who receives the contingency or sequencer)
	pc = int(GemRB::GetVar("P0"));
	const std::string ClassName = GUICommon::GetClassRowName(pc);

	//maximum spell level
	MaxLevel = int(GemRB::GetVar("P1"));

	//target 0 - any, 1 - caster only, 2 - sequencer
	//spell count 1-3
	const int p2 = int(GemRB::GetVar("P2"));
	Source = GemRB::GetSpellCastOn(pc);
	Log(LogLevel::Message, "GUIScript", "Source: {}", Source);
	Target = p2 >> 16;
	Count = p2 & 255;
	if (Count > 3) {
		Count = 3;
	}

	//saving the original portrait window
	Window* window = OtherWindow = GemRB::LoadWindow(6, "GUIMG");
	Control* Title = GetControl(window, 0x0fffffff);
	ContingencyTextArea = GetControl<TextArea>(window, 25);
	TextArea* CondSelect = GetControl<TextArea>(window, 4);
	Control* CondLabel = GetControl(window, 0x10000000);
	TextArea* TargSelect = GetControl<TextArea>(window, 6);
	Control* TargLabel = GetControl(window, 0x10000001);

	TypeButton = GetControl<Button>(window, 8);
	//no cleric spells available
	if (CommonTables::ClassSkills->QueryField(ClassName, "DRUIDSPELL") == "*" && CommonTables::ClassSkills->QueryField(ClassName, "CLERICSPELL") == "*") {
		SetState(TypeButton, IE_GUI_BUTTON_DISABLED);
	}

	if (Target == 2) {
		SetVisible(CondSelect, false);
		SetVisible(CondLabel, false);
		SetVisible(TargSelect, false);
		SetVisible(TargLabel, false);
	} else {
		SetAction(CondSelect, [](Control*) {
			const size_t i = GemRB::GetVar("ContCond");
			SetText(ContingencyTextArea, (*ContCond).at(i).second);
		}, ACTION_CUSTOM(0));
		std::vector<ieStrRef> conds;
		for (const auto& elem : *ContCond) conds.push_back(elem.first);
		SetOptions(CondSelect, conds, "ContCond", 0);
		SetAction(TargSelect, [](Control*) {
			const size_t i = GemRB::GetVar("ContTarg");
			SetText(ContingencyTextArea, (*ContTarg).at(i).second);
		}, ACTION_CUSTOM(0));
		if (Target) {
			SetOptions(TargSelect, { (*ContTarg)[0].first }, "ContTarg", 1);
		} else {
			std::vector<ieStrRef> targs;
			for (const auto& elem : *ContTarg) targs.push_back(elem.first);
			SetOptions(TargSelect, targs, "ContTarg", 0);
		}
	}

	GemRB::SetVar("SpellType", 0);
	SetVarAssoc(TypeButton, "SpellType", 0);
	SetFlags(TypeButton, IE_GUI_BUTTON_CHECKBOX, BitOp::OR);
	OnPress(TypeButton, [](Control*) { ContTypePressed(); });

	Button* button = GetControl<Button>(window, 9);
	OnPress(button, [](Control*) {
		if (Level < MaxLevel) {
			Level = Level + 1;
		}
		UpdateSpellList();
	});

	button = GetControl<Button>(window, 10);
	OnPress(button, [](Control*) {
		if (Level > 1) {
			Level = Level - 1;
		}
		UpdateSpellList();
	});

	OkButton = GetControl<Button>(window, 27);
	SetText(OkButton, ieStrRef(11973));
	MakeDefault(OkButton);
	SetState(OkButton, IE_GUI_BUTTON_DISABLED);

	Button* CancelButton = GetControl<Button>(window, 29);
	SetText(CancelButton, ieStrRef(13727));
	MakeEscape(CancelButton);

	OnPress(OkButton, [](Control*) { ContingencyOk(); });
	OnPress(CancelButton, [](Control*) { ContingencyCancel(); });

	ContTypePressed();
	window->DisplayModal(Window::ModalShadow::Gray);

	// this is here because core runs the selection change event handler too often
	if (Target == 2) {
		if (Count < 3) {
			SetText(Title, ieStrRef(55374));
			SetText(ContingencyTextArea, ieStrRef(60420));
		} else {
			SetText(Title, ieStrRef(55375));
			SetText(ContingencyTextArea, ieStrRef(55372));
		}
	} else {
		if (Count < 3) {
			SetText(Title, ieStrRef(11941));
		} else {
			SetText(Title, ieStrRef(55376));
		}
		SetText(ContingencyTextArea, ieStrRef(55373));
	}
}

static ResRef BigIcon(const ResRef& icon)
{
	// cont["Spell1Icon"][:-1] + "b"
	std::string name = icon.c_str();
	if (!name.empty()) name.pop_back();
	return ResRef(name + "b");
}

static void OpenContingenciesWindow()
{
	Window* window = OtherWindow = GemRB::LoadWindow(7, "GUIMG");

	Button* button = GetControl<Button>(window, 2);
	SetText(button, ieStrRef(11973));
	OnPress(button, [window](Control*) { window->Close(); });
	MakeDefault(button);

	const int pc = GemRB::GameGetSelectedPCSingle();
	const auto contingencies = GemRB::GetEffects(pc, "CastSpellOnCondition");
	const auto sequencers = GemRB::GetEffects(pc, "Sequencer:Store");
	using Text = std::variant<ieStrRef, String>;
	const std::vector<Text> targets = { ieStrRef(30992), ieStrRef(30990), ieStrRef(30994), u"Anyone" };
	const std::vector<Text> conditions = { u"Was hit", ieStrRef(30973), ieStrRef(30975), ieStrRef(30982), ieStrRef(30984), ieStrRef(30986), ieStrRef(30988), u"Attacked", u"Near 4'", u"Near 10'", u"Every round", u"Took damage", u"Killed", u"Time of day", u"In personal space", u"State", u"I died", u"Someone died", u"Got turned", u"HP <", u"HP% <", u"Spell state" };
	auto setText = [](Control* ctrl, const Text& t) {
		if (std::holds_alternative<ieStrRef>(t)) SetText(ctrl, std::get<ieStrRef>(t));
		else SetText(ctrl, std::get<String>(t));
	};

	for (int cidx = 0; cidx < 5; cidx++) {
		Control* rowID1 = GetControl(window, ScriptingId(0x10000000 + 31 + cidx));
		Control* rowID2 = GetControl(window, ScriptingId(0x10000000 + 37 + cidx));
		Control* rowID3 = GetControl(window, ScriptingId(0x10000000 + 43 + cidx));
		Button* spellBtn1 = GetControl<Button>(window, ScriptingId(25 + cidx));
		Button* spellBtn2 = GetControl<Button>(window, ScriptingId(31 + cidx));
		Button* spellBtn3 = GetControl<Button>(window, ScriptingId(37 + cidx));
		Button* handBtn = GetControl<Button>(window, ScriptingId(43 + cidx));
		for (Button* b : { spellBtn1, spellBtn2, spellBtn3 }) {
			SetFlags(b, IE_GUI_BUTTON_NO_IMAGE, BitOp::OR);
			SetState(b, IE_GUI_BUTTON_LOCKED);
		}

		const size_t idx = size_t(cidx);
		if (idx < contingencies.size() + sequencers.size()) {
			SetText(rowID1, ToString(cidx + 1));
			const bool isCont = idx < contingencies.size();
			const GemRB::EffectInfo& cont = isCont ? contingencies[idx] : sequencers[idx - contingencies.size()];
			if (isCont) {
				setText(rowID2, conditions.at(cont.Param2));
				setText(rowID3, targets.at(cont.Param1));
			} else {
				SetText(rowID2, ieStrRef(25951));
				SetText(rowID3, String());
			}
			SetBAM(spellBtn1, BigIcon(cont.Spell1Icon), 0, 0);
			if (!cont.Resource2.IsEmpty()) {
				SetBAM(spellBtn2, BigIcon(cont.Spell2Icon), 0, 0);
			}
			if (!cont.Resource3.IsEmpty()) {
				SetBAM(spellBtn3, BigIcon(cont.Spell3Icon), 0, 0);
			}
			// warning: can take out too many
			// (GemRB dispels CastSpellOnCondition for sequencers too)
			const int param2 = int(cont.Param2);
			OnPress(handBtn, [pc, param2](Control*) { GemRB::DispelEffect(pc, "CastSpellOnCondition", param2); });
		} else {
			SetText(rowID1, String());
			SetText(rowID2, String());
			SetText(rowID3, String());
			for (Button* b : { spellBtn1, spellBtn2, spellBtn3 }) {
				SetFlags(b, IE_GUI_BUTTON_NO_IMAGE, BitOp::SET);
				SetState(b, IE_GUI_BUTTON_DISABLED);
			}
			SetFlags(handBtn, IE_GUI_BUTTON_NO_IMAGE, BitOp::OR);
		}
	}
}

}
}
