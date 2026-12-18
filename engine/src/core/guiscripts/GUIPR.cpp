// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/GUIPR.py: the priest spellbook, with its spell info, remove and
// unmemorize windows.
#include "GUIScripts.h"
#include "GUIDefines.h"

#include "Button.h"
#include "EventMgr.h"
#include "Interface.h"
#include "Spellbook.h"
#include "Window.h"

#include <algorithm>

namespace ie::gs::GUIPR {

using namespace GUIClasses;

static constexpr int A_ANI_BLEND = 2;
static constexpr int A_ANI_PLAYONCE = 8;

static Window* PriestSpellWindow = nullptr;
static int PriestSpellLevel = 0;

static ResRef FlashResRef()
{
	// Not in GemRB: the BG2 demo has no FLASHBR, and without one the book would not refresh
	if (GameCheck::IsBG2OrEE() && GemRB::HasResource("FLASHBR", IE_BAM_CLASS_ID, true)) return "FLASHBR";
	return "FLASH";
}

static String ToString(long value)
{
	const std::string s = std::to_string(value);
	return String(s.begin(), s.end());
}

static void UpdatePriestWindow(Window* window);
static void PriestPrevLevelPress();
static void PriestNextLevelPress();
static void RefreshPriestLevel();
static void OpenPriestSpellInfoWindow(const GemRB::SpellInfo& spell);
static void OnPriestMemorizeSpell(Control* btn);
static void OpenPriestSpellUnmemorizeWindow(Control* btn);
static void OnPriestUnmemorizeSpell(Control* btn);

static void InitPriestWindow(Window* window)
{
	PriestSpellWindow = window;

	Button* button = GetControl<Button>(window, 1);
	OnPress(button, [](Control*) { PriestPrevLevelPress(); });
	SetHotKey(button, GEM_LEFT, 0, true);

	button = GetControl<Button>(window, 2);
	OnPress(button, [](Control*) { PriestNextLevelPress(); });
	SetHotKey(button, GEM_RIGHT, 0, true);

	//setup level buttons
	if (GameCheck::IsBG2OrEE()) {
		for (int i = 0; i < 7; i++) {
			button = GetControl<Button>(window, ScriptingId(55 + i));
			OnPress(button, [](Control*) { RefreshPriestLevel(); });
			SetFlags(button, IE_GUI_BUTTON_RADIOBUTTON, BitOp::OR);
		}

		for (int i = 0; i < 7; i++) {
			button = GetControl<Button>(window, ScriptingId(55 + i));
			SetVarAssoc(button, "PriestSpellLevel", i);
		}
		button = GetControl<Button>(window, ScriptingId(55 + PriestSpellLevel));
		SetState(button, IE_GUI_BUTTON_SELECTED);
	}

	// Setup memorized spells buttons
	for (int i = 0; i < 12; i++) {
		button = GetControl<Button>(window, ScriptingId(3 + i));
		SetBorder(button, 0, Color(0, 0, 0, 64), false, true);
		SetSprites(button, "SPELFRAM", 0, 0, 0, 0, 0);
		SetState(button, IE_GUI_BUTTON_LOCKED);
		SetVarAssoc(button, "Memorized", i);
		SetAnimation(button, ResRef());

		// reposition from a 4x3 grid to the bottom
		if (GameCheck::IsBG2EE()) {
			const int row = i / 4;
			const int col = i % 4;
			const int width = 54 + 8; // slot + padding
			SetPos(button, 100 + row * width * 4 + col * width, 644);
			// the bam isn't centered, so let's cheat
			SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::OR);
		}
	}

	// Setup book spells buttons
	for (int i = 0; i < GUICommon::GetGUISpellButtonCount(); i++) {
		button = GetControl<Button>(window, ScriptingId(27 + i));
		SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::OR);
		SetState(button, IE_GUI_BUTTON_LOCKED);
	}
}

static String SpellNameOf(const ResRef& ref)
{
	const auto spell = GemRB::GetSpell(ref);
	if (!spell) throw std::runtime_error("UpdatePriestWindow: spell not found");
	return GemRB::GetString(spell->SpellName);
}

static void UpdatePriestWindow(Window* window)
{
	const int pc = GemRB::GameGetSelectedPCSingle();
	const int spelltype = IE_SPELL_TYPE_PRIEST;
	const int level = PriestSpellLevel;
	const int max_mem_cnt = GemRB::GetMemorizableSpellsCount(pc, spelltype, level);

	GUICommon::AdjustWindowVisibility(window, pc, GUICommon::CantUseSpellbookWindow(pc, true));

	Control* label = GetControl(window, 0x10000032);
	// bg2 uses a shorthand form
	if (GameCheck::IsBG2OrEE()) {
		GemRB::SetToken("SPELLLEVEL", ToString(level + 1));
		SetText(label, ieStrRef(10345));
	} else {
		GemRB::SetToken("LEVEL", ToString(level + 1));
		SetText(label, ieStrRef(12137));
	}

	label = GetControl(window, 0x10000035);
	SetText(label, GemRB::GetPlayerName(pc, 0));

	const bool Sorcerer = Spellbook::HasSorcererBook(pc);
	const int mem_cnt = GemRB::GetMemorizedSpellsCount(pc, spelltype, level, false);
	for (int i = 0; i < 12; i++) {
		Button* button = GetControl<Button>(window, ScriptingId(3 + i));
		SetFlags(button, IE_GUI_VIEW_INVISIBLE | IE_GUI_VIEW_DISABLED, Sorcerer ? BitOp::OR : BitOp::NAND);
		if (Sorcerer) {
			continue;
		}

		if (i < mem_cnt) {
			const GemRB::MemorizedSpell ms = GemRB::GetMemorizedSpell(pc, spelltype, level, i);
			SetSpellIcon(button, ms.SpellResRef, 0);
			if (!GameCheck::IsBG2EE()) {
				SetFlags(button, IE_GUI_BUTTON_PICTURE, BitOp::SET);
			}
			if (ms.Flags) {
				OnPress(button, [](Control* b) { OpenPriestSpellUnmemorizeWindow(b); });
			} else {
				OnPress(button, [](Control* b) { OnPriestUnmemorizeSpell(b); });
			}
			const auto spell = GemRB::GetSpell(ms.SpellResRef);
			if (!spell) throw std::runtime_error("UpdatePriestWindow: spell not found");
			OnRightPress(button, [spell = *spell](Control*) { OpenPriestSpellInfoWindow(spell); });
			SetTooltip(button, spell->SpellName);
			EnableBorder(button, 0, ms.Flags == 0);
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

	const int known_cnt = GemRB::GetKnownSpellsCount(pc, spelltype, level);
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
		SetSpellIcon(button, ks, 0);
		if (!GameCheck::IsBG2EE()) {
			SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::NAND);
		}
		OnPress(button, [](Control* b) { OnPriestMemorizeSpell(b); });
		const auto spell = GemRB::GetSpell(ks);
		if (!spell) throw std::runtime_error("UpdatePriestWindow: spell not found");
		OnRightPress(button, [spell = *spell](Control*) { OpenPriestSpellInfoWindow(spell); });
		SetTooltip(button, spell->SpellName);
		SetVarAssoc(button, "Memorized", knownSpells[size_t(i)].second);
	}

	if (known_cnt == 0) {
		i = -1;
	} else {
		i = known_cnt - 1;
	}
	for (i = i + 1; i < btncount; i++) {
		Button* button = GetControl<Button>(window, ScriptingId(27 + i));
		SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::OR);
		SetFlags(button, IE_GUI_BUTTON_PICTURE, BitOp::NAND);
		OnPress(button, nullptr);
		OnRightPress(button, nullptr);
		SetTooltip(button, String());
		EnableBorder(button, 0, false);
	}

	window->Focus();
}

static GUICommonWindows::TopWinLoader& Loader(bool toggle)
{
	static GUICommonWindows::TopWinLoader toggleLoader = GUICommonWindows::CreateTopWinLoader(2, "GUIPR", GUICommonWindows::ToggleWindow, InitPriestWindow, UpdatePriestWindow, true);
	static GUICommonWindows::TopWinLoader openLoader = GUICommonWindows::CreateTopWinLoader(2, "GUIPR", GUICommonWindows::OpenWindowOnce, InitPriestWindow, UpdatePriestWindow, true);
	return toggle ? toggleLoader : openLoader;
}

Window* TogglePriestWindow(Control* btn) { return Loader(true)(btn); }
Window* OpenPriestWindow(Control* btn) { return Loader(false)(btn); }

static void PriestPrevLevelPress()
{
	if (PriestSpellLevel > 0) {
		PriestSpellLevel = PriestSpellLevel - 1;
		GemRB::SetVar("PriestSpellLevel", ieDword(PriestSpellLevel));
		RefreshPriestLevel();
	}
}

static void PriestNextLevelPress()
{
	if (PriestSpellLevel < 6) {
		PriestSpellLevel = PriestSpellLevel + 1;
		GemRB::SetVar("PriestSpellLevel", ieDword(PriestSpellLevel));
		RefreshPriestLevel();
	}
}

static void RefreshPriestLevel()
{
	PriestSpellLevel = int(GemRB::GetVar("PriestSpellLevel"));
	Button* button = GetControl<Button>(PriestSpellWindow, ScriptingId(55 + PriestSpellLevel));
	if (button) {
		SetState(button, IE_GUI_BUTTON_SELECTED);
	}
	UpdatePriestWindow(PriestSpellWindow);
}

static void OpenPriestSpellInfoWindow(const GemRB::SpellInfo& spell)
{
	Window* window = GemRB::LoadWindow(3, "GUIPR");

	//back
	Button* button = GetControl<Button>(window, 5);
	SetText(button, ieStrRef(15416));
	OnPress(button, [window](Control*) { window->Close(); });

	Control* label;
	if (GameCheck::IsBG2OrEE()) {
		label = GetControl(window, 0x0fffffff);
	} else {
		label = GetControl(window, 0x10000000);
	}
	SetText(label, spell.SpellName);

	button = GetControl<Button>(window, 2);
	SetSpellIcon(button, spell.SpellResRef, 1);

	Control* text = GetControl(window, 3);
	SetText(text, spell.SpellDesc);

	window->SetEventProxy(text);
	window->DisplayModal(Window::ModalShadow::Gray);
}

static void OnPriestMemorizeSpell(Control* btn)
{
	const int pc = GemRB::GameGetSelectedPCSingle();
	const int level = PriestSpellLevel;
	const int spelltype = IE_SPELL_TYPE_PRIEST;
	Window* window = btn->GetWindow();

	auto Complete = [pc, level, window](Control*) {
		const int mem_cnt = GemRB::GetMemorizedSpellsCount(pc, spelltype, level, false);
		Button* AnimBtn = GetControl<Button>(window, ScriptingId(mem_cnt + 2));
		SetAnimation(AnimBtn, FlashResRef(), 0, A_ANI_PLAYONCE | A_ANI_BLEND);
		SetAction(AnimBtn, [window](Control*) { UpdatePriestWindow(window); }, Button::Action::EndReached);
		UpdatePriestWindow(window);
	};

	const int index = int(GetValue(btn));
	if (GemRB::MemorizeSpell(pc, spelltype, level, index)) {
		GemRB::PlaySound("GAM_24");
		SetAnimation(static_cast<Button*>(btn), FlashResRef(), 0, A_ANI_PLAYONCE | A_ANI_BLEND);
		SetAction(btn, Complete, Button::Action::EndReached);
	}
}

// OpenPriestSpellRemoveWindow is unused in GemRB (nothing opens it), so it is not ported

static void OpenPriestSpellUnmemorizeWindow(Control* btn)
{
	Window* window = GemRB::LoadWindow(5, "GUIPR");

	// "Are you sure you want to ....?"
	SetText(GetControl(window, 3), ieStrRef(11824));

	// Remove
	Button* button = GetControl<Button>(window, 0);
	SetText(button, ieStrRef(17507));
	button->SetValue(GetValue(btn));
	OnPress(button, [window](Control* b) {
		OnPriestUnmemorizeSpell(b);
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

static void OnPriestUnmemorizeSpell(Control* btn)
{
	const int pc = GemRB::GameGetSelectedPCSingle();
	const int level = PriestSpellLevel;
	const int spelltype = IE_SPELL_TYPE_PRIEST;

	const int index = int(GetValue(btn));
	if (GemRB::UnmemorizeSpell(pc, spelltype, level, index)) {
		GemRB::PlaySound("GAM_44");
		Button* button = GetControl<Button>(PriestSpellWindow, ScriptingId(index + 3));
		SetAnimation(button, FlashResRef(), 0, A_ANI_PLAYONCE | A_ANI_BLEND);
		SetAction(button, [](Control*) { UpdatePriestWindow(PriestSpellWindow); }, Button::Action::EndReached);
	}
}

}
