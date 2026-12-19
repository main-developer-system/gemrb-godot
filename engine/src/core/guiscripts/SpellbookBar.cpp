// SPDX-FileCopyrightText: 2011 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/Spellbook.py, "routines for the actionbar spell access code": the lists of
// usable, known and temporary spells, and SetupSpellIcons / SetupModalFeats, which turn the
// action bar into a spell list. With the GUIScript.cpp calls only they make (GetSpelldata,
// GetSpelldataIndex, CheckSpecialSpell, SetupQuickSpell, PrepareSpontaneousCast, SetupQuickSlot).
#include "GUIScripts.h"
#include "CharGen.h"

#include "GameData.h"
#include "Interface.h"
#include "PCStatStruct.h"
#include "Spellbook.h"
#include "ie_stats.h"

#include <algorithm>
#include <cassert>
#include <map>
#include <stdexcept>

namespace ie::gs {

using namespace GUIClasses;

namespace GemRB {

std::vector<ResRef> GetSpelldata(int globalID, int type)
{
	Actor* actor = GetActor(globalID);
	SpellExtHeader spelldata {};
	const int count = int(actor->spellbook.GetSpellInfoSize(type));
	std::vector<ResRef> spells;
	for (int i = 0; i < count; i++) {
		actor->spellbook.GetSpellInfo(spelldata, type, i);
		spells.push_back(spelldata.spellName);
	}
	return spells;
}

int GetSpelldataIndex(int globalID, const ResRef& spell, int type)
{
	SpellExtHeader spelldata {};
	return GetActor(globalID)->spellbook.FindSpellInfo(spelldata, spell, type) - 1;
}

int CheckSpecialSpell(int globalID, const ResRef& spell)
{
	return core->gamedata->CheckSpecialSpell(spell, GetActor(globalID));
}

std::optional<int> SetupQuickSpell(int globalID, int slot, int which, int type)
{
	Actor* actor = GetActor(globalID);
	if (!actor->PCStats) {
		//no quick slots for this actor, which is not a fatal error
		return std::nullopt;
	}

	SpellExtHeader spelldata {};
	actor->spellbook.GetSpellInfo(spelldata, type, which);
	if (spelldata.spellName.IsEmpty()) {
		throw std::runtime_error("Invalid parameter! Spell not found!");
	}

	assert(slot >= 0 && slot < MAX_QSLOTS);
	actor->PCStats->QuickSpells[slot] = spelldata.spellName;
	actor->PCStats->QuickSpellBookType[slot] = static_cast<ieByte>(type);
	return int(spelldata.Target);
}

int PrepareSpontaneousCast(int globalID, const ResRef& spell, int type, int /*level*/, const ResRef& replacementSpell)
{
	Actor* actor = GetActor(globalID);
	// deplete original memorisation
	actor->spellbook.UnmemorizeSpell(spell, true, 2);
	// set spellinfo to all known spells of desired type
	std::vector<ResRef> data;
	actor->spellbook.SetCustomSpellInfo(data, ResRef(), 1 << type);
	SpellExtHeader spelldata {};
	return actor->spellbook.FindSpellInfo(spelldata, replacementSpell, 1 << type) - 1;
}

void SetupQuickSlot(int globalID, int qslotID, int actionIdx)
{
	Actor* actor = GetActor(globalID);
	if (!actor->PCStats) {
		throw std::runtime_error("SetupQuickSlot: not a creature with a custom action bar!");
	} else if (qslotID == -1) {
		actor->InitButtons(actor->GetActiveClass(), true);
	} else if (qslotID < 0 || qslotID > 11) {
		throw std::runtime_error("Quick slot ID should be between 0-11!");
	} else {
		actor->PCStats->QSlots[qslotID] = ieByte(actor->Gemrb2IWD2Qslot(ieByte(actionIdx), qslotID));
	}
}

}

namespace Spellbook {

static constexpr int EXTRASETTINGS = 0x1000;
static constexpr int STAT_EXPERTISE = EXTRASETTINGS + 3;
static constexpr int STAT_POWERATTACK = EXTRASETTINGS + 4;

std::vector<BarSpell> GetUsableMemorizedSpells(int actor, int BookType)
{
	std::vector<BarSpell> spells;
	std::vector<ResRef> spellOrder; // the first slot stays the sort position even after that copy is depleted
	for (int level = 0; level < 20; level++) { // Saradas NPC teaches you a level 14 special ...
		const int spellCount = GemRB::GetMemorizedSpellsCount(actor, BookType, level, false);
		for (int i = 0; i < spellCount; i++) {
			const GemRB::MemorizedSpell Spell0 = GemRB::GetMemorizedSpell(actor, BookType, level, i);
			const ResRef& resref = Spell0.SpellResRef;
			if (std::find(spellOrder.begin(), spellOrder.end(), resref) == spellOrder.end()) {
				spellOrder.push_back(resref);
			}
			// depleted, so skip
			if (!Spell0.Flags) continue;

			auto seen = std::find_if(spells.begin(), spells.end(), [&](const BarSpell& s) { return s.info.SpellResRef == resref; });
			if (seen != spells.end()) {
				seen->MemoCount++;
				continue;
			}
			const auto info = GemRB::GetSpell(resref);
			if (!info) continue;
			BarSpell spell;
			spell.info = *info;
			spell.info.SpellResRef = resref;
			spell.BookType = BookType; // just another sorting key
			spell.SpellIndex = GemRB::GetSpelldataIndex(actor, resref, 1 << BookType); // crucial!
			if (spell.SpellIndex == -1) {
				Log(LogLevel::Error, "GUIScript", "GetUsableMemorizedSpells: Memorized spell not found! {} of type {}", resref, 1 << BookType);
				continue;
			}
			spell.SpellIndex += 1000 << BookType;
			spell.MemoCount = 1;
			spells.push_back(spell);
		}
	}

	const auto order = [&](const BarSpell& s) {
		return std::find(spellOrder.begin(), spellOrder.end(), s.info.SpellResRef) - spellOrder.begin();
	};
	std::stable_sort(spells.begin(), spells.end(), [&](const BarSpell& a, const BarSpell& b) { return order(a) < order(b); });
	return spells;
}

std::vector<BarSpell> GetKnownSpells(int actor, int BookType)
{
	std::vector<BarSpell> knownSpells;
	for (int level = 0; level < 9; level++) {
		const int spellCount = GemRB::GetKnownSpellsCount(actor, BookType, level);
		for (int i = 0; i < spellCount; i++) {
			const ResRef resref = GemRB::GetKnownSpell(actor, BookType, level, i);
			if (std::any_of(knownSpells.begin(), knownSpells.end(), [&](const BarSpell& s) { return s.info.SpellResRef == resref; })) {
				continue;
			}
			const auto info = GemRB::GetSpell(resref);
			if (!info) throw std::runtime_error("GetKnownSpells: spell not found");
			BarSpell spell;
			spell.info = *info;
			spell.info.SpellResRef = resref;
			spell.BookType = BookType; // just another sorting key
			spell.SpellIndex = 1000 << BookType; // this gets assigned properly later
			knownSpells.push_back(spell);
		}
	}
	return knownSpells;
}

// direct access to the spellinfo struct
bool HasSpellinfoSpell(int pc, const ResRef& resRef)
{
	const std::vector<ResRef> spells = GemRB::GetSpelldata(pc);
	return std::find(spells.begin(), spells.end(), resRef) != spells.end();
}

// SpellIndex is the index of the spell in the struct, but we add a thousandfold of the spell type for later use in SpellPressed
std::vector<BarSpell> GetSpellinfoSpells(int actor, int BookType)
{
	std::vector<BarSpell> memorizedSpells;
	int i = 0;
	for (const ResRef& resref : GemRB::GetSpelldata(actor)) {
		const auto info = GemRB::GetSpell(resref);
		if (!info) throw std::runtime_error("GetSpellinfoSpells: spell not found");
		BarSpell spell;
		spell.info = *info;
		spell.info.SpellResRef = resref;
		spell.BookType = BookType; // just another sorting key
		spell.SpellIndex = i + 1000 * 255; // spoofing the type, so any table would work
		spell.MemoCount = 1;
		memorizedSpells.push_back(spell);
		i++;
	}
	return memorizedSpells;
}

// the keys spldisp.2da may name
static int SortKey(const BarSpell& spell, const std::string& key)
{
	static const std::map<std::string, int (*)(const BarSpell&)> keys = {
		{ "BookType", [](const BarSpell& s) { return s.BookType; } },
		{ "SpellIndex", [](const BarSpell& s) { return s.SpellIndex; } },
		{ "MemoCount", [](const BarSpell& s) { return s.MemoCount; } },
		{ "SpellType", [](const BarSpell& s) { return s.info.SpellType; } },
		{ "SpellName", [](const BarSpell& s) { return int(s.info.SpellName); } },
		{ "SpellDesc", [](const BarSpell& s) { return int(s.info.SpellDesc); } },
		{ "SpellExclusion", [](const BarSpell& s) { return s.info.SpellExclusion; } },
		{ "SpellDivine", [](const BarSpell& s) { return s.info.SpellDivine; } },
		{ "SpellSchool", [](const BarSpell& s) { return s.info.SpellSchool; } },
		{ "SpellSecondary", [](const BarSpell& s) { return s.info.SpellSecondary; } },
		{ "SpellLevel", [](const BarSpell& s) { return s.info.SpellLevel; } },
		{ "SpellTargetType", [](const BarSpell& s) { return s.info.SpellTargetType; } },
		{ "SpellLocation", [](const BarSpell& s) { return s.info.SpellLocation; } },
		{ "HeaderFlags", [](const BarSpell& s) { return s.info.HeaderFlags; } },
		{ "NonHostile", [](const BarSpell& s) { return int(s.info.NonHostile); } },
	};
	const auto it = keys.find(key);
	if (it == keys.end()) throw std::runtime_error("spldisp.2da: unknown sorting key " + key);
	return it->second(spell);
}

static void SortUsableSpells(std::vector<BarSpell>& spells)
{
	// sort it by using the spldisp.2da table
	const AutoTable& table = CommonTables::SpellDisplay;
	const int row = table->QueryFieldSigned<int>("USE_ROW", "ROWS");
	const std::string layout = table->GetRowName(Table2DA::index_t(row));
	const bool descending = table->QueryFieldSigned<int>("DESCENDING", "ROWS") != 0;
	std::vector<std::string> keys;
	for (const char* column : { "KEY1", "KEY2", "KEY3" }) {
		const std::string& key = table->QueryField(layout, std::string(column));
		if (key == "0" || key.empty()) break;
		keys.push_back(key);
	}
	if (keys.empty()) return;

	std::stable_sort(spells.begin(), spells.end(), [&](const BarSpell& a, const BarSpell& b) {
		for (const std::string& key : keys) {
			const int ka = SortKey(a, key);
			const int kb = SortKey(b, key);
			if (ka != kb) return descending ? ka > kb : ka < kb;
		}
		return false;
	});
}

static String FeatTooltip(const GemRB::SpellInfo& spell, int featLevel)
{
	return GemRB::GetString(spell.SpellName) + GemRB::GetString(ieStrRef(39831 + featLevel));
}

static void HandleModalFeatButton(Button* button, int actor, int modalFeat, const ResRef& spellRef)
{
	SetText(button, String());
	OnRightPress(button, nullptr);
	OnShiftPress(button, nullptr);

	const int featStat = modalFeat | EXTRASETTINGS;
	OnPress(button, [actor, featStat](Control*) {
		if (GemRB::GetPlayerStat(actor, featStat)) {
			GemRB::SetPlayerStat(actor, featStat, 0);
		} else if (featStat != STAT_EXPERTISE && featStat != STAT_POWERATTACK) {
			GemRB::SetPlayerStat(actor, featStat, 1);
			// the other two are handled below
		}
		ActionsWindow::SpellPressed();
	});

	// mark as selected if enabled
	const int featLevel = GemRB::GetPlayerStat(actor, featStat);
	SetState(button, featLevel ? IE_GUI_BUTTON_SELECTED : IE_GUI_BUTTON_UNPRESSED);
	const auto spell = GemRB::GetSpell(spellRef, true);
	if (!spell) throw std::runtime_error("HandleModalFeatButton: spell not found");
	if (featLevel > 1) {
		SetText(button, StringFromUtf8(std::to_string(featLevel)));
		SetTooltip(button, FeatTooltip(*spell, featLevel));
	} else {
		SetTooltip(button, GemRB::GetString(spell->SpellName));
	}

	// expertise and power attack have levels; 0 for disabling, 1-5 for amount
	// we need to present a subspell selection menu
	if (featStat == STAT_EXPERTISE || featStat == STAT_POWERATTACK) {
		GemRB::SetVar("ModalFeatStat", ieDword(featStat));
		OnPress(button, [](Control*) {
			ActionsWindow::SetActionLevel(UAW_MODALFEATS);
			ActionsWindow::UpdateActionsWindow();
		});
	}
}

static void SelectModalFeat(Control*)
{
	const int actor = GemRB::GameGetFirstSelectedActor();
	const int featStat = int(GemRB::GetVar("ModalFeatStat"));
	GemRB::SetPlayerStat(actor, featStat, long(GemRB::GetVar("ModalFeat")));

	ActionsWindow::SetActionLevel(UAW_STANDARD);
	ActionsWindow::UpdateActionsWindow();
}

// Sets up all the action buttons for a player character with a configurable modal feat.
// This is how expertise and power attack level can be configured.
void SetupModalFeats(Window* window, int Offset)
{
	const int actor = GemRB::GameGetFirstSelectedActor();

	// which feat are we dealing with?
	const int featStat = int(GemRB::GetVar("ModalFeatStat"));
	const AutoTable table = core->gamedata->LoadTable("mdfeats", true);
	if (!table) throw std::runtime_error("mdfeats.2da is missing");
	const auto spell = GemRB::GetSpell(ResRef(table->QueryField(Table2DA::index_t(featStat - EXTRASETTINGS), Table2DA::index_t(0))), true);
	if (!spell) throw std::runtime_error("SetupModalFeats: spell not found");

	// maximum level depends on base attack bonus, since it can't go below zero
	const auto dets = GemRB::GetCombatDetails(actor, 0);
	const int maxLevel = dets ? std::min(5, dets->ToHitStats.Base) : 0;

	// create the "spell" icon buttons
	for (int i = 0; i < GUIBT_COUNT; i++) {
		Button* button = GetControl<Button>(window, ScriptingId(i + Offset));
		OnRightPress(button, nullptr);
		OnShiftPress(button, nullptr);
		SetText(button, String());
		SetVarAssoc(button, "ModalFeat", Control::value_t(i));

		// 1 button to disable plus 5 levels
		if (i > maxLevel) {
			SetState(button, IE_GUI_BUTTON_DISABLED);
			SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::SET);
			continue;
		}

		SetSpellIcon(button, spell->SpellResRef, 1);
		SetFlags(button, IE_GUI_BUTTON_PICTURE | IE_GUI_BUTTON_ALIGN_BOTTOM | IE_GUI_BUTTON_ALIGN_RIGHT, BitOp::SET);
		GUICommon::SetButtonAnchor(button);
		// power attack: off / 1-5
		SetTooltip(button, FeatTooltip(*spell, i));
		OnPress(button, SelectModalFeat);
		if (i > 0) SetText(button, StringFromUtf8(std::to_string(i)));
		if (i > 0 && GemRB::GetPlayerStat(actor, featStat) == i) {
			SetState(button, IE_GUI_BUTTON_SELECTED);
		} else {
			SetState(button, IE_GUI_BUTTON_UNPRESSED);
		}
	}
}

// Sets up all the (12) action buttons for a player character with different spell or innate icons.
// It also sets up the scroll buttons left and right if needed.
// If Start is supplied, it will skip the first few items (used when scrolling through the list)
// BookType is a spellbook type bitfield (1-mage, 2-priest, 4-innate and others in iwd2)
// Offset is a control ID offset here for iwd2 purposes
void SetupSpellIcons(Window* window, int BookType, int Start, int Offset)
{
	const int actor = GemRB::GameGetFirstSelectedActor();
	const int actionLevel = int(GemRB::GetVar("ActionLevel"));

	// prepare for iwd2 modal feats like expertise
	std::vector<std::pair<ResRef, int>> modalFeats;
	if (GameCheck::IsIWD2() && actionLevel == UAW_INNATES) {
		const AutoTable table = core->gamedata->LoadTable("mdfeats", true);
		if (!table) throw std::runtime_error("mdfeats.2da is missing");
		for (Table2DA::index_t idx = 0; idx < table->GetRowCount(); idx++) {
			const std::string& spellName = table->QueryField(idx, std::string("SPELL"));
			if (spellName != "*") modalFeats.emplace_back(ResRef(spellName), int(idx));
		}
	}

	// bardsongs weren't saved in iwd1, so learn them now if needed
	if (GameCheck::IsIWD1() && BookType == (1 << IE_SPELL_TYPE_SONG) && HasSpell(actor, IE_SPELL_TYPE_SONG, 0, "SPIN151") == -1) {
		const int level = GemRB::GetPlayerStat(actor, IE_LEVEL);
		GUICommon::AddClassAbilities(actor, "clabbard", level, level);
	}

	const std::string classRowName = GUICommon::GetClassRowName(actor);
	const bool extraActionButton = !(GameCheck::IsIWD2() || GameCheck::IsPST()) && classRowName == "CLERIC_THIEF" && actionLevel == UAW_INNATES;

	std::vector<BarSpell> spells;
	if (actionLevel == UAW_2DASPELLS) {
		// we're dealing with a temporary spellbook
		spells = GetSpellinfoSpells(actor, BookType);
	} else if (BookType == -1) {
		// Nahal's reckless dweomer can use any known spell
		spells = GetKnownSpells(actor, IE_SPELL_TYPE_WIZARD);
	} else {
		// construct the spellbook of usable (not depleted) memorized spells
		// the getters expect the BookType as: 0 priest, 1 mage, 2 innate
		for (int i = 0; i < 16; i++) {
			if (!(BookType & (1 << i))) continue;
			const std::vector<BarSpell> usable = GetUsableMemorizedSpells(actor, i);
			spells.insert(spells.end(), usable.begin(), usable.end());
		}
		if (spells.empty() && !extraActionButton) {
			Log(LogLevel::Message, "GUIScript", "No usable spells or unknown BookType passed to SetupSpellIcons: {}! Bailing out!", BookType);
			ActionsWindow::SetActionLevel(UAW_STANDARD);
			ActionsWindow::UpdateActionsWindow();
			return;
		}
	}

	if (BookType == -1) {
		// reset Type, so we can choose the surge spell instead of just getting a redraw of the action bar
		GemRB::SetVar("Type", 3);
	} else {
		SortUsableSpells(spells);
	}

	// start creating the controls
	// TODO: ASCOL, ROWS
	const int spellCount = int(spells.size());
	const int More = spellCount > 12 || Start > 0 ? 1 : 0;

	// scroll left button
	if (More) {
		Button* button = GetControl<Button>(window, ScriptingId(Offset));
		SetText(button, String());
		if (Start) {
			ActionsWindow::SetActionIconWorkaround(button, ACT_LEFT, 0);
			SetState(button, IE_GUI_BUTTON_UNPRESSED);
			SetHotKey(button, GEM_LEFT, 0, true);
		} else {
			SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::SET);
			SetState(button, IE_GUI_BUTTON_DISABLED);
		}
	}

	// disable all spells if fx_disable_spellcasting was run with the same type
	// but only if there are any spells of that type to disable
	const int disabledSpellcasting = GemRB::GetPlayerStat(actor, IE_CASTING);

	// spellType will have IE_SPL_ITEM (...) not IE_SPELL_TYPE_PRIEST (...)!
	// IE_CASTING order is: item, cleric, mage, innate, class, song
	// bg2 spellType order: special, mage, priest, psionic, innate, song
	static constexpr int spellSections[] = { 1, 4, 2, 1, 8, 1 };

	// create the spell icon buttons
	const int buttonCount = GUIBT_COUNT - More * 2;
	for (int i = 0; i < buttonCount; i++) {
		Button* button = GetControl<Button>(window, ScriptingId(i + Offset + More));
		if (!button) throw std::runtime_error("SetupSpellIcons: missing action button");
		OnRightPress(button, nullptr);

		// yuck, handle offloaded cleric/thief icon
		// original did picking, we do turning, since it is used less often
		int extraOffset = 0;
		if (i + Start == 0 && extraActionButton) {
			ActionsWindow::SetActionIconWorkaround(button, ACT_TURN, 1);
			OnPress(button, [](Control*) { ActionsWindow::RunHandler("ActionTurnPressed"); });
			SetState(button, GemRB::GetModalState(actor) == MS_TURNUNDEAD ? IE_GUI_BUTTON_SELECTED : IE_GUI_BUTTON_ENABLED);
			SetText(button, String());
			continue;
		} else if (extraActionButton) {
			// don't skip the first spell
			extraOffset = -1;
		}

		const int spellIdx = i + Start + extraOffset;
		if (spellIdx >= spellCount) {
			SetState(button, IE_GUI_BUTTON_DISABLED);
			SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::SET);
			SetText(button, String());
			continue;
		}

		const BarSpell& spell = spells[spellIdx];
		const int spellType = spell.info.SpellType > 4 ? 1 : spellSections[spell.info.SpellType];
		SetVarAssoc(button, "Spell", Control::value_t(BookType == -1 ? spell.SpellIndex + spellIdx : spell.SpellIndex));

		// disable spells that should be cast from the inventory or can't be cast while silenced or ...
		// see splspec.2da for all the reasons; silence is handled elsewhere
		const int special = GemRB::CheckSpecialSpell(actor, spell.info.SpellResRef);
		const bool specialSpell = (special & SpecialSpell::Identify) || ((special & SpecialSpell::Surge) && actionLevel == UAW_ALLMAGE);

		bool disabled = disabledSpellcasting & spellType;
		if (disabledSpellcasting == 16) { // class ("magical" spell in ee)
			disabled = !(spell.info.HeaderFlags & 0x4000); // SF_HLA
		}
		if (specialSpell || disabled) {
			SetState(button, IE_GUI_BUTTON_DISABLED);
			EnableBorder(button, 1, false);
		} else {
			SetState(button, IE_GUI_BUTTON_UNPRESSED);
			OnPress(button, [](Control*) { ActionsWindow::SpellPressed(); });
			OnRightPress(button, [](Control*) { ActionsWindow::SpellRightPressed(); });
			OnShiftPress(button, [](Control*) { ActionsWindow::SpellShiftPressed(); });
		}

		if (!spell.info.SpellResRef.IsEmpty()) {
			if (!GameCheck::IsIWD2()) { // who else doesn't need it?
				SetSprites(button, "guibtbut", 0, 0, 1, 2, 3);
			}
			SetSpellIcon(button, spell.info.SpellResRef, 1);
			SetFlags(button, IE_GUI_BUTTON_PICTURE | IE_GUI_BUTTON_ALIGN_BOTTOM | IE_GUI_BUTTON_ALIGN_RIGHT, BitOp::SET);
			SetTooltip(button, spell.info.SpellName);
			GUICommon::SetButtonAnchor(button);

			if (spell.MemoCount > 0 && BookType != -1) {
				SetText(button, StringFromUtf8(std::to_string(spell.MemoCount)));
			} else {
				SetText(button, String());
			}
		}

		// handle iwd2 modal feats, presented as spells
		for (const auto& [feat, idx] : modalFeats) {
			if (feat == spell.info.SpellResRef) HandleModalFeatButton(button, actor, idx, feat);
		}
	}

	// scroll right button
	if (More) {
		Button* button = GetControl<Button>(window, ScriptingId(Offset + buttonCount + 1));
		ActionsWindow::SetActionIconWorkaround(button, ACT_RIGHT, buttonCount);
		SetText(button, String());
		SetHotKey(button, GEM_RIGHT, 0, true);
		if (spellCount - Start > 10) {
			SetState(button, IE_GUI_BUTTON_UNPRESSED);
		} else {
			SetState(button, IE_GUI_BUTTON_DISABLED);
			SetFlags(button, IE_GUI_BUTTON_NO_IMAGE, BitOp::SET);
		}
	}
}

}

}
