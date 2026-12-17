// SPDX-FileCopyrightText: 2024 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/ActionsWindow.py - functions to set up the main action bar (see UpdateActionsWindow)
//
// Ported: the standard, group, empty and summon bars, every button they set up (weapons,
// quick spells, quick items, modal actions) and the handlers those buttons run. The second
// level bars that list spells, equipment or item abilities come with Spellbook.py and the
// item calls (GemRB.GetItem, GetSlots): until then they report themselves as not ported and
// the bar returns to the standard one.
#include "GUIScripts.h"

#include "Interface.h"
#include "Spellbook.h"
#include "ie_stats.h"

#include <map>
#include <stdexcept>
#include <string>

namespace ie::gs::ActionsWindow {

using namespace GUIClasses;

static Window* CurrentWindow = nullptr;
static const int ActionBarControlOffset = 0; // 6 in iwd2, where portrait and action window were merged
static bool fistDrawn = true;
static int level = UAW_STANDARD;
static int TopIndex = 0;

static void SetupControls(Window* win, int pc, int actionOffset);
static std::function<void(Control*)> Handler(const std::string& name);

static Button* Btn(int i)
{
	return GetControl<Button>(CurrentWindow, ScriptingId(i + ActionBarControlOffset));
}

static void SetIcon(Button* btn, int action, int function = 0)
{
	SetActionIcon(btn, Handler, action, function);
}

void SetActionLevel(int lvl)
{
	GemRB::SetVar("ActionLevel", ieDword(lvl));
	if (lvl == UAW_STANDARD) {
		GemRB::SetVar("SettingButtons", 0);
	}
}

// The following four functions are currently unused in pst
void EmptyControls()
{
	if (GameCheck::IsPST()) return;
	const int selected = GemRB::GetSelectedSize();
	if (selected == 1) {
		const int pc = GemRB::GameGetFirstSelectedActor();
		// init spell list
		GemRB::SpellCast(pc, -1, 0);
	}

	SetActionLevel(UAW_STANDARD);
	if (!CurrentWindow) return; // current case in our game demo (on right-click)
	for (int i = 0; i < GUIBT_COUNT; i++) {
		SetVisible(Btn(i), false);
	}
}

static void GroupControls();

static void SelectFormation(Control* btn)
{
	GemRB::GameSetFormation(int(GetValue(btn)));
}

static void SelectFormationPreset(int origBtnIdx)
{
	// Choose the default formation.
	GemRB::GameSetFormation(int(GemRB::GetVar("Value")), origBtnIdx); // save
	GemRB::GameSetFormation(origBtnIdx); // set
	GroupControls();
}

static void SetupFormation(Control* origBtn)
{
	// Opens the formation selection section.
	const int origValue = int(GetValue(origBtn));
	for (int i = 0; i < GUIBT_COUNT; i++) {
		Button* button = Btn(i);
		SetFlags(button, IE_GUI_BUTTON_NORMAL, BitOp::SET);
		SetSprites(button, "GUIBTBUT", 0, 0, 1, 2, 3);
		SetBAM(button, ResRef(std::format("FORM{:x}", i)), 0, 0, -1);
		SetVarAssoc(button, "Value", Control::value_t(i));
		OnPress(button, [origValue](Control*) { SelectFormationPreset(origValue); });
		SetState(button, IE_GUI_BUTTON_UNPRESSED);
	}
}

static void GroupControls()
{
	// Sections that control group actions.
	SetActionLevel(UAW_STANDARD);
	Button* button = Btn(0);
	if (GameCheck::IsBG2OrEE()) {
		SetIcon(button, ACT_TALK, 1);
	} else {
		SetIcon(button, ACT_DEFEND, 1);
	}
	SetState(button, IE_GUI_BUTTON_UNPRESSED);
	button = Btn(1);
	SetIcon(button, ACT_ATTACK, 2);
	SetState(button, IE_GUI_BUTTON_UNPRESSED);
	button = Btn(2);
	SetIcon(button, ACT_STOP, 3);
	SetState(button, IE_GUI_BUTTON_UNPRESSED);
	SetIcon(Btn(3), -1, 4);
	SetIcon(Btn(4), -1, 5);
	SetIcon(Btn(5), -1, 6);
	SetIcon(Btn(6), -1, 7);

	const int formation = GemRB::GameGetFormation(); // formation index
	GemRB::SetVar("Formation", ieDword(formation));
	for (int i = 0; i < 5; i++) {
		button = Btn(7 + i);
		const int idx = GemRB::GameGetFormation(i);
		SetFlags(button, IE_GUI_BUTTON_RADIOBUTTON | IE_GUI_BUTTON_NORMAL, BitOp::SET);
		// kill the previous sprites or they show through
		const bool offsetSelected = GameCheck::IsBG1() || GameCheck::IsIWD1() || GameCheck::IsIWD2();
		SetSprites(button, "GUIBTBUT", 0, 0, 1, offsetSelected ? 24 : 2, 3);
		SetBAM(button, ResRef(std::format("FORM{:x}", idx)), 0, 0, -1);
		SetVarAssoc(button, "Formation", Control::value_t(i));
		OnPress(button, SelectFormation);
		OnRightPress(button, SetupFormation);
		SetTooltip(button, ieStrRef(4935));
		// 0x90 = F1 key
		SetHotKey(button, KeyboardKey(7 + i + 0x90), 0, true);
	}

	// work around radiobutton preselection issue
	for (int i = 0; i < 5; i++) {
		SetState(Btn(7 + i), i == formation ? IE_GUI_BUTTON_SELECTED : IE_GUI_BUTTON_ENABLED);
	}
}

void OpenActionsWindowControls(Window* win)
{
	Clock::CreateClockButton(GetControl<Button>(win, 62));
	AddAlias(win, "ACTWIN"); // needs to happen before the first update or it will be a noop
	UpdateActionsWindow();
}

static int UnshiftBookType(int bookType)
{
	// bin(bookType)[::-1].index("1"): the lowest set bit
	for (int i = 0; i < 32; i++) {
		if (bookType & (1 << i)) return i;
	}
	throw std::runtime_error("UnshiftBookType: no book type");
}

static void StartBarConfiguration()
{
	if (!GameCheck::IsIWD2()) return; // oops
	SetActionLevel(UAW_CONFIGUREBAR);
	UpdateActionsWindow();
}

// iwd2's action bar customization (SetupButtonChoices and the bars it leads to)
static void SaveActionButton(int actionIdx)
{
	(void) actionIdx;
	RunPending("ActionsWindow", "SaveActionButton");
}

void UpdateActionsWindow()
{
	// Redraws the actions section of the window.

	// don't do anything if the GameControl is temporarily unavailable
	if (!core->GetGameControl()) return;

	Window* portraitWin = GemRB::GetView<Window>("PORTWIN");
	Window* actionsWindow = GemRB::GetView<Window>("ACTWIN");

	if (!GameCheck::IsIWD2()) {
		CurrentWindow = actionsWindow;
		Clock::UpdateClock();
	} else {
		CurrentWindow = portraitWin;
	}

	if (GameCheck::IsPST()) return;
	if (!CurrentWindow) return;

	const int selected = GemRB::GetSelectedSize();

	// setting up the disabled button overlay (using the second border slot)
	for (int i = 0; i < GUIBT_COUNT; i++) {
		Button* button = Btn(i);
		if (GameCheck::IsBG1()) {
			// no need for a disabled overlay, but a selection one is needed
			const Region inset = GetInsetFrame(button, 6, 6, 4, 4);
			SetBorder(button, 0, Color(0, 254, 0, 255), false, false, &inset);
		} else {
			SetBorder(button, 1, Color(50, 30, 10, 120), false, true);
		}

		if (GameCheck::IsBG2EE()) {
			// for some reason NUMBER doesn't display
			SetFont(button, "NUMBER2");
		} else {
			SetFont(button, "NUMBER");
		}
		SetText(button, String());
		SetTooltip(button, String());
		SetDisabled(button, false);
	}

	if (selected == 0) {
		EmptyControls();
		return;
	}
	if (selected > 1) {
		GroupControls();
		return;
	}

	// we are sure there is only one actor selected
	const int pc = GemRB::GameGetFirstSelectedActor();

	// all but bg2 summons all use the group actionbar!
	// bg2 has a different common format and exceptions for illusions/clones
	level = int(GemRB::GetVar("ActionLevel"));
	if (GemRB::GetPlayerStat(pc, IE_EA) >= CONTROLLED) {
		if (GameCheck::IsBG2OrEE()) {
			if (level == UAW_STANDARD && GemRB::GetPlayerStat(pc, IE_SEX) != 7) {
				level = UAW_BG2SUMMONS;
			}
		} else {
			GroupControls();
			return;
		}
	}

	TopIndex = int(GemRB::GetVar("TopIndex"));
	switch (level) {
		case UAW_STANDARD:
			// this is based on class
			// cleric/thief wants 13 icons, so we push the extra under innates (original did picking, we do turning)
			SetupControls(CurrentWindow, pc, ActionBarControlOffset);
			break;
		case UAW_BG2SUMMONS: {
			SetupControls(CurrentWindow, pc, ActionBarControlOffset);
			// use group attack icon and disable second weapon slot
			SetIcon(Btn(1), ACT_ATTACK, 2);
			SetIcon(Btn(2), -1, 0);
			// the games showed quick spells, but these actors don't have the data for it
			// we just disable the slots instead
			Button* button = Btn(3);
			SetIcon(button, ACT_QSPELL1, 4);
			SetDisabled(button, true);
			button = Btn(4);
			SetIcon(button, ACT_QSPELL2, 5);
			SetDisabled(button, true);
			button = Btn(5);
			SetIcon(button, ACT_QSPELL3, 6);
			SetDisabled(button, true);
			break;
		}
		case UAW_EQUIPMENT: // CurrentWindow.SetupEquipmentIcons(globals(), pc, TopIndex, ActionBarControlOffset)
			RunPending("ActionsWindow", "SetupEquipmentIcons");
			SetActionLevel(UAW_STANDARD);
			SetupControls(CurrentWindow, pc, ActionBarControlOffset);
			break;
		case UAW_QWEAPONS:
		case UAW_QITEMS: // SetupItemAbilities(pc, GemRB.GetVar("Slot"), level)
			RunPending("ActionsWindow", "SetupItemAbilities");
			SetActionLevel(UAW_STANDARD);
			SetupControls(CurrentWindow, pc, ActionBarControlOffset);
			break;
		case UAW_SPELLS:
		case UAW_SPELLS_DIRECT:
		case UAW_INNATES:
		case UAW_ALLMAGE:
		case UAW_QSPELLS:
		case UAW_QSHAPES:
		case UAW_QSONGS:
		case UAW_BOOK:
		case UAW_2DASPELLS:
		case UAW_MODALFEATS: // Spellbook.SetupSpellIcons / SetupModalFeats
			RunPending("Spellbook", "SetupSpellIcons");
			SetActionLevel(UAW_STANDARD);
			SetupControls(CurrentWindow, pc, ActionBarControlOffset);
			break;
		case UAW_SKILLS:
		case UAW_WEAPONSETS:
		case UAW_CONFIGUREBAR: // iwd2 only
			RunPending("ActionsWindow", "SetupSkillSelection");
			SetActionLevel(UAW_STANDARD);
			SetupControls(CurrentWindow, pc, ActionBarControlOffset);
			break;
		default:
			Log(LogLevel::Message, "GUIScript", "Invalid action level: {}", level);
			SetActionLevel(UAW_STANDARD);
			UpdateActionsWindow();
			break;
	}
}

// ---- the button handlers (guibtact.2da Action<row>Pressed / RightPressed) ----

static void ActionQWeaponPressed(int which)
{
	// Selects the given quickslot weapon if possible.
	const int pc = GemRB::GameGetFirstSelectedActor();
	const int qs = GemRB::GetEquippedQuickSlot(pc, true);

	// 38 is the magic slot
	if ((qs == which || qs == 38) && GemRB::GameControlGetTargetMode() != TARGET_MODE_ATTACK) {
		GemRB::GameControlSetTargetMode(TARGET_MODE_ATTACK, GA_NO_DEAD | GA_NO_SELF | GA_NO_HIDDEN);
	} else {
		GemRB::GameControlSetTargetMode(TARGET_MODE_NONE);
		GemRB::SetEquippedQuickSlot(pc, which, -1);
	}

	SetupControls(CurrentWindow, pc, ActionBarControlOffset);
	UpdateActionsWindow();
}

static void ActionQWeaponRightPressedDirect(int action)
{
	// Selects the used ability of the quick weapon.
	GemRB::SetVar("Slot", ieDword(action));
	SetActionLevel(UAW_QWEAPONS);
	UpdateActionsWindow();
}

static void ActionQSpellPressed(int which)
{
	const int pc = GemRB::GameGetFirstSelectedActor();
	GemRB::SpellCast(pc, -2, unsigned(which));
	UpdateActionsWindow();
}

static void ActionQSpellRightPressed(int which)
{
	if (GameCheck::IsIWD2()) {
		StartBarConfiguration();
		return;
	}
	GemRB::SetVar("QSpell", ieDword(which));
	GemRB::SetVar("TopIndex", 0);
	SetActionLevel(UAW_QSPELLS);
	UpdateActionsWindow();
}

static void ModalPressed(int action, int state, const char* sound, const char* channel = nullptr)
{
	if (GemRB::GetVar("SettingButtons")) {
		SaveActionButton(action);
		return;
	}
	const int pc = GemRB::GameGetFirstSelectedActor();
	GemRB::SetModalState(pc, state);
	if (sound) GemRB::PlaySound(sound, channel);
	SetActionLevel(UAW_STANDARD);
	UpdateActionsWindow();
}

static void ActionQItemPressed(int action, int idx)
{
	// Uses the given quick item.
	if (GemRB::GetVar("SettingButtons")) {
		SaveActionButton(ACT_IWDQITEM + idx);
		return;
	}
	const int pc = GemRB::GameGetFirstSelectedActor();
	// quick slot
	GemRB::UseItem(pc, -2, action, -1);
}

static void ActionQItemRightPressed(int which)
{
	// Selects the used ability of the quick item.
	// iwd2 did not allow for ability selection, but we can be better
	if (GemRB::GetVar("SettingButtons") || !GameCheck::IsIWD2()) {
		if (GameCheck::IsIWD2()) {
			which = 15 + which - 19; // the 15 is from slottype.2da, the first inventory quickslot
		}
		GemRB::SetVar("Slot", ieDword(which));
		SetActionLevel(UAW_QITEMS);
		UpdateActionsWindow();
	} else {
		StartBarConfiguration();
	}
}

static void OpenSecondLevel(int action, int lvl)
{
	if (GemRB::GetVar("SettingButtons")) {
		SaveActionButton(action);
		return;
	}
	GemRB::SetVar("QSpell", 0); // GemRB.SetVar("QSpell", None)
	GemRB::SetVar("TopIndex", 0);
	SetActionLevel(lvl);
	UpdateActionsWindow();
}

static const std::map<std::string, std::function<void()>>& Handlers()
{
	static const std::map<std::string, std::function<void()>> handlers = [] {
		std::map<std::string, std::function<void()>> h;
		// GenerateButtonActions: the numbered quick weapon and quick spell handlers
		for (int i = 0; i < 4; i++) {
			h["ActionQWeapon" + std::to_string(i + 1) + "Pressed"] = [i] { ActionQWeaponPressed(i); };
			h["ActionQWeapon" + std::to_string(i + 1) + "RightPressed"] = [i] {
				if (GameCheck::IsIWD2()) {
					// display weapon set choice instead
					SetActionLevel(UAW_WEAPONSETS);
					UpdateActionsWindow();
				} else {
					ActionQWeaponRightPressedDirect(i + 10);
				}
			};
		}
		for (int i = 0; i < 9; i++) {
			const std::string n = std::to_string(i + 1);
			h["ActionQSpell" + n + "Pressed"] = [i] { ActionQSpellPressed(i); };
			h["ActionQSpell" + n + "RightPressed"] = [i] { ActionQSpellRightPressed(i); };
			h["ActionQSpec" + n + "Pressed"] = [i] { ActionQSpellPressed(i); };
			h["ActionQSpec" + n + "RightPressed"] = [i] {
				if (GameCheck::IsIWD2()) {
					StartBarConfiguration();
					return;
				}
				GemRB::SetVar("QSpell", ieDword(i));
				GemRB::SetVar("TopIndex", 0);
				SetActionLevel(UAW_INNATES);
				UpdateActionsWindow();
			};
			h["ActionQShape" + n + "Pressed"] = [i] { ActionQSpellPressed(i); };
			h["ActionQShape" + n + "RightPressed"] = [i] {
				GemRB::SetVar("QSpell", ieDword(i));
				GemRB::SetVar("TopIndex", 0);
				SetActionLevel(UAW_QSHAPES);
				UpdateActionsWindow();
			};
		}
		const int qitemActions[5] = { ACT_QSLOT1, ACT_QSLOT2, ACT_QSLOT3, ACT_QSLOT4, ACT_QSLOT5 };
		for (int i = 0; i < 5; i++) {
			const std::string n = std::to_string(i + 1);
			const int action = qitemActions[i];
			h["ActionQItem" + n + "Pressed"] = [action, i] { ActionQItemPressed(action, i); };
			h["ActionQItem" + n + "RightPressed"] = [i] { ActionQItemRightPressed(19 + i); };
		}
		h["ActionStopPressed"] = [] {
			for (ieDword id : GemRB::GetSelectedActors()) {
				GemRB::ClearActions(int(id));
			}
		};
		h["ActionTalkPressed"] = [] { GemRB::GameControlSetTargetMode(TARGET_MODE_TALK, GA_NO_DEAD | GA_NO_ENEMY | GA_NO_HIDDEN); };
		h["ActionAttackPressed"] = [] { GemRB::GameControlSetTargetMode(TARGET_MODE_ATTACK, GA_NO_DEAD | GA_NO_SELF | GA_NO_HIDDEN); };
		h["ActionDefendPressed"] = [] { GemRB::GameControlSetTargetMode(TARGET_MODE_DEFEND, GA_NO_SELF | GA_NO_ENEMY | GA_NO_HIDDEN); };
		h["ActionThievingPressed"] = [] {
			if (GemRB::GetVar("SettingButtons")) {
				SaveActionButton(ACT_THIEVING);
				return;
			}
			GemRB::GameControlSetTargetMode(TARGET_MODE_PICK, GA_NO_DEAD | GA_NO_SELF | GA_NO_ENEMY | GA_NO_HIDDEN);
		};
		const auto skillsRight = [] {
			if (int(GemRB::GetVar("ActionLevel")) != UAW_SKILLS) StartBarConfiguration();
		};
		h["ActionThievingRightPressed"] = skillsRight;
		h["ActionSearchRightPressed"] = skillsRight;
		h["ActionStealthRightPressed"] = skillsRight;
		h["ActionTamingRightPressed"] = skillsRight;
		h["ActionWildernessRightPressed"] = skillsRight;
		h["ActionBardSongPressed"] = [] { ModalPressed(ACT_BARDSONG, MS_BATTLESONG, "act_01"); };
		h["ActionSearchPressed"] = [] { ModalPressed(ACT_SEARCH, MS_DETECTTRAPS, nullptr); };
		h["ActionStealthPressed"] = [] { ModalPressed(ACT_STEALTH, MS_STEALTH, "act_07", "HITS"); };
		h["ActionTurnPressed"] = [] {
			const int pc = GemRB::GameGetFirstSelectedActor();
			GemRB::SetModalState(pc, MS_TURNUNDEAD);
			GemRB::PlaySound("act_06");
			SetActionLevel(UAW_STANDARD);
			UpdateActionsWindow();
		};
		h["ActionDancePressed"] = [] {
			const int pc = GemRB::GameGetFirstSelectedActor();
			GemRB::SetModalState(pc, MS_DANCE);
			SetActionLevel(UAW_STANDARD);
			UpdateActionsWindow();
		};
		h["ActionTamingPressed"] = [] {
			if (GemRB::GetVar("SettingButtons")) {
				SaveActionButton(ACT_TAMING);
				return;
			}
			const int pc = GemRB::GameGetFirstSelectedActor();
			GemRB::SpellCast(pc, -3, 0, "spin108");
			SetActionLevel(UAW_STANDARD);
			UpdateActionsWindow();
		};
		h["ActionUseItemPressed"] = [] {
			if (GemRB::GetVar("SettingButtons")) {
				SaveActionButton(ACT_USE);
				return;
			}
			GemRB::SetVar("TopIndex", 0);
			SetActionLevel(UAW_EQUIPMENT);
			UpdateActionsWindow();
		};
		h["ActionUseItemRightPressed"] = StartBarConfiguration;
		h["ActionCastPressed"] = [] { OpenSecondLevel(ACT_CAST, UAW_SPELLS); };
		h["ActionCastRightPressed"] = [] {
			if (GemRB::GetVar("SettingButtons")) {
				SetActionLevel(UAW_SPELLS);
				UpdateActionsWindow();
				return;
			}
			StartBarConfiguration();
		};
		h["ActionInnatePressed"] = [] { OpenSecondLevel(ACT_INNATE, UAW_INNATES); };
		h["ActionInnateRightPressed"] = [] {
			if (int(GemRB::GetVar("ActionLevel")) == UAW_STANDARD) {
				StartBarConfiguration();
				return;
			}
			GemRB::SetVar("QSpell", 0);
			GemRB::SetVar("TopIndex", 0);
			SetActionLevel(UAW_INNATES);
			UpdateActionsWindow();
		};
		h["ActionBardSongRightPressed"] = [] {
			// the song list comes with Spellbook.GetKnownSpells
			StartBarConfiguration();
		};
		// no check needed because the button wouldn't be drawn if illegal
		h["ActionLeftPressed"] = [] {
			int top = int(GemRB::GetVar("TopIndex"));
			top = top > 10 ? top - 10 : 0;
			GemRB::SetVar("TopIndex", ieDword(top));
			UpdateActionsWindow();
		};
		h["ActionRightPressed"] = [] { RunPending("ActionsWindow", "ActionRightPressed"); }; // counts the spell lists
		return h;
	}();
	return handlers;
}

// the module's globals(): a handler by name, or none
static std::function<void(Control*)> Handler(const std::string& name)
{
	const auto& handlers = Handlers();
	auto it = handlers.find(name);
	if (it == handlers.end()) return nullptr;
	const std::function<void()>& fn = it->second;
	return [fn](Control*) { fn(); };
}

bool RunHandler(const std::string& name)
{
	const auto& handlers = Handlers();
	auto it = handlers.find(name);
	if (it == handlers.end()) return false;
	it->second();
	return true;
}

// ---- SetupControls and the buttons ----

static void SetItemText(Button* btn, int charges, int oneIsNone)
{
	if (!btn) return;
	GUICommon::SetButtonAnchor(btn);
	if (oneIsNone == -1) {
		SetText(btn, StringFromUtf8(std::to_string(charges).c_str()));
	} else if (charges && (charges > 1 || !oneIsNone)) {
		SetText(btn, StringFromUtf8(std::to_string(charges).c_str()));
	} else {
		SetText(btn, String());
	}
}

static int SetWeaponButton(Button* btn, int action, int pc, const std::optional<GemRB::PCStatsInfo>& pcStats, const GemRB::InventoryInfo& invInfo)
{
	const int fistSlot = invInfo.FistSlot;
	const int weaponSlot = invInfo.WeaponSlot;
	const int usedSlot = invInfo.UsedSlot;

	SetBAM(btn, "stonweap", 0, 0);
	int state = IE_GUI_BUTTON_UNPRESSED;
	int weaponNumber = action - ACT_WEAPON1;
	int slot;
	if (!invInfo.MagicSlot) {
		slot = pcStats ? pcStats->QuickWeaponSlots[weaponNumber] : weaponSlot + weaponNumber;
	} else {
		slot = *invInfo.MagicSlot;
		weaponNumber = 0; // avoid oob-ing QuickWeaponHeaders
	}

	if (slot == 0xffff) return state;

	const auto item = GemRB::GetSlotItem(pc, slot, true);
	if (!item) return state;

	// no slot translation required
	ResRef item2ResRef;
	const int launcherSlot = item->LauncherSlot;
	if (launcherSlot && launcherSlot != fistSlot) {
		// launcher/projectile in this slot
		if (const auto item2 = GemRB::GetSlotItem(pc, launcherSlot, true)) {
			item2ResRef = item2->ItemResRef;
		}
	}

	if (slot == fistSlot) {
		if (fistDrawn) {
			fistDrawn = false;
		} else {
			// empty weapon slot, already drawn
			return state;
		}
	}

	// F-keys start at 1 and there's one button before the weapons
	SetItemIcon(btn, item->ItemResRef, 4, (item->Flags & IE_INV_ITEM_IDENTIFIED) ? 2 : 1, weaponNumber + 1 + 1, item2ResRef);
	if (pcStats) {
		const int header = pcStats->QuickWeaponHeaders[weaponNumber];
		SetItemText(btn, header >= 0 && header < 3 ? item->Usages[header] : 0, true);
	} else {
		SetItemText(btn, 0, true);
	}

	if (usedSlot == slot) {
		EnableBorder(btn, 0, true);
		state = GemRB::GameControlGetTargetMode() == TARGET_MODE_ATTACK ? IE_GUI_BUTTON_SELECTED : IE_GUI_BUTTON_FAKEDISABLED;
	} else {
		EnableBorder(btn, 0, false);
	}
	return state;
}

static bool CanUseActionButton(int pc, int btnType)
{
	int capability = -1;
	if (GameCheck::IsIWD2()) {
		if (btnType == ACT_STEALTH) {
			// iwd2 will automatically use the GetSkill checks for trained skills
			capability = GemRB::GetPlayerStat(pc, IE_STEALTH) + GemRB::GetPlayerStat(pc, IE_HIDEINSHADOWS);
		} else if (btnType == ACT_THIEVING) {
			capability = GemRB::GetPlayerStat(pc, IE_LOCKPICKING) + GemRB::GetPlayerStat(pc, IE_PICKPOCKET);
		} else if (btnType == ACT_SEARCH) {
			capability = 1; // everyone can try to search
		} else {
			Log(LogLevel::Message, "GUIScript", "Unknown action (button) type: {}", btnType);
		}
	} else {
		// use levels instead, so inactive dualclasses work as expected
		if (btnType == ACT_STEALTH) {
			capability = GemRB::GetPlayerLevel(pc, ISTHIEF) + GemRB::GetPlayerLevel(pc, ISMONK) + GemRB::GetPlayerLevel(pc, ISRANGER);
		} else if (btnType == ACT_THIEVING) {
			capability = GemRB::GetPlayerLevel(pc, ISTHIEF) + GemRB::GetPlayerLevel(pc, ISBARD);
		} else if (btnType == ACT_SEARCH) {
			capability = GemRB::GetPlayerLevel(pc, ISTHIEF) + GemRB::GetPlayerLevel(pc, ISSHAMAN);
		} else {
			Log(LogLevel::Message, "GUIScript", "Unknown action (button) type: {}", btnType);
		}
	}
	return capability > 0;
}

static bool HasAnyActiveCasterLevel(int pc)
{
	int levels = GemRB::GetPlayerLevel(pc, ISMAGE) + GemRB::GetPlayerLevel(pc, ISSORCERER) + GemRB::GetPlayerLevel(pc, ISBARD);
	levels += GemRB::GetPlayerLevel(pc, ISCLERIC) + GemRB::GetPlayerLevel(pc, ISDRUID) + GemRB::GetPlayerLevel(pc, ISSHAMAN);
	// first spells at level: 9 (bg1), 6 (iwd), 4 (iwd2)
	// lowest works here, since we also check for spell presence
	// — either you have spells from the class or the other one provides them
	levels += int(GemRB::GetPlayerLevel(pc, ISPALADIN) >= 4);
	// first spells at level: 8 (bg1), 6 (iwd), 4 (iwd2)
	// we could look it up in the tables instead
	levels += int(GemRB::GetPlayerLevel(pc, ISRANGER) >= 4);
	return levels > 0;
}

static int SetupActionButton(int pc, int action, Button* btn, int i, const std::optional<GemRB::PCStatsInfo>& pcStats, const GemRB::InventoryInfo& invInfo)
{
	int state = IE_GUI_BUTTON_UNPRESSED;
	const int modalState = GemRB::GetModalState(pc);

	const auto SetQSpellBtn = [&](int tmp) {
		if (!pcStats) return IE_GUI_BUTTON_DISABLED;
		const ResRef& poi = pcStats->QuickSpells[tmp];
		if (poi.IsEmpty()) {
			// unset quick spell slot, just waiting to be used
			return IE_GUI_BUTTON_LOCKED;
		}
		SetSpellIcon(btn, poi, 1, 1, i + 1);
		// Spellbook.HasSpellinfoSpell and the memorization count come with Spellbook.py
		RunPending("Spellbook", "HasSpellinfoSpell");
		EnableBorder(btn, 1, false);
		return IE_GUI_BUTTON_UNPRESSED;
	};

	const auto SetQSlotBtn = [&](int tmp, int act) {
		SetBAM(btn, "stonitem", 0, 0);
		if (!pcStats) return IE_GUI_BUTTON_DISABLED;
		const int slot = pcStats->QuickItemSlots[tmp];
		if (slot != 0xffff) {
			// no slot translation required
			const auto item = GemRB::GetSlotItem(pc, slot, true);
			if (item) {
				// MISC3H (horn of blasting) is not displayed when it is out of usages
				const int header = pcStats->QuickItemHeaders[tmp];
				const int usages = header >= 0 && header < 3 ? item->Usages[header] : 0;
				// SetItemIcon parameter needs header + 6 to display extended header icons
				SetItemIcon(btn, item->ItemResRef, header + 6, (item->Flags & IE_INV_ITEM_IDENTIFIED) ? 2 : 1, i + 1);
				SetItemText(btn, usages, false);
			} else if (act == ACT_IWDQITEM) {
				return IE_GUI_BUTTON_DISABLED;
			}
		} else if (act == ACT_IWDQITEM) {
			return IE_GUI_BUTTON_DISABLED;
		}
		return IE_GUI_BUTTON_UNPRESSED;
	};

	SetItemText(btn, 0, false);

	// big main switch
	if (action == ACT_INNATE) {
		const int spellType = GameCheck::IsIWD2() ? ((1 << IE_IWD2_SPELL_INNATE) | (1 << IE_IWD2_SPELL_SHAPE)) : (1 << IE_SPELL_TYPE_INNATE);
		const bool extraTurning = !(GameCheck::IsIWD2() || GameCheck::IsPST()) && GUICommon::GetClassRowName(pc) == "CLERIC_THIEF";
		if (GemRB::GetSpelldataCount(pc, spellType) == 0 && !extraTurning) {
			state = IE_GUI_BUTTON_DISABLED;
		}
	} else if (action == ACT_CAST) {
		// luckily the castable spells in IWD2 are all bits below INNATE, so we can do this trick
		const int spellType = GameCheck::IsIWD2() ? ((1 << IE_IWD2_SPELL_INNATE) - 1) : ((1 << IE_SPELL_TYPE_INNATE) - 1);
		// returns true if there are ANY spells to cast
		if (GemRB::GetSpelldataCount(pc, spellType) == 0 || !HasAnyActiveCasterLevel(pc)) {
			state = IE_GUI_BUTTON_DISABLED;
		}
	} else if (action >= ACT_BARD && action <= ACT_DOMAIN) {
		int spellType;
		if (GameCheck::IsIWD2()) {
			spellType = 1 << (action - ACT_BARD);
		} else {
			// only cleric or wizard switch exists in the bg engine
			spellType = action == ACT_WIZARD ? (1 << IE_SPELL_TYPE_WIZARD) : (1 << IE_SPELL_TYPE_PRIEST);
		}
		// returns true if there is ANY spell
		if (GemRB::GetSpelldataCount(pc, spellType) == 0) state = IE_GUI_BUTTON_DISABLED;
	} else if (action == ACT_WILDSHAPE || action == ACT_SHAPE) {
		const int spellType = GameCheck::IsIWD2() ? (1 << IE_IWD2_SPELL_SHAPE) : 0; // no separate shapes in old spellbook
		// returns true if there is ANY shape
		if (GemRB::GetSpelldataCount(pc, spellType) == 0) state = IE_GUI_BUTTON_DISABLED;
	} else if (action == ACT_NONE) {
		OnRightPress(btn, [](Control*) { StartBarConfiguration(); }); // EmptiedButtonRightPress
		state = IE_GUI_BUTTON_FAKEDISABLED;
	} else if (action == ACT_USE) {
		// returns true if there is ANY equipment with a usable header
		if (!invInfo.HasEquippedAbilities) state = IE_GUI_BUTTON_DISABLED;
	} else if (action == ACT_BARDSONG) {
		if (!GemRB::GetPlayerLevel(pc, ISBARD)) {
			state = IE_GUI_BUTTON_DISABLED;
		} else if (modalState == MS_BATTLESONG) {
			state = IE_GUI_BUTTON_SELECTED;
		}
	} else if (action == ACT_TURN) {
		if (GemRB::GetPlayerStat(pc, IE_TURNUNDEADLEVEL) < 1) {
			state = IE_GUI_BUTTON_DISABLED;
		} else if (modalState == MS_TURNUNDEAD) {
			state = IE_GUI_BUTTON_SELECTED;
		}
	} else if (action == ACT_STEALTH) {
		if (!CanUseActionButton(pc, action)) {
			state = IE_GUI_BUTTON_DISABLED;
		} else if (modalState == MS_STEALTH) {
			state = IE_GUI_BUTTON_SELECTED;
		}
	} else if (action == ACT_SEARCH) {
		// in IWD2 everyone can try to search, in bg2 only thieves get the icon
		if (!CanUseActionButton(pc, action)) {
			state = IE_GUI_BUTTON_DISABLED;
		} else if (modalState == MS_DETECTTRAPS) {
			state = IE_GUI_BUTTON_SELECTED;
		}
	} else if (action == ACT_THIEVING) {
		if (!CanUseActionButton(pc, action)) state = IE_GUI_BUTTON_DISABLED;
	} else if (action == ACT_DANCE) {
		if (modalState == MS_DANCE) state = IE_GUI_BUTTON_SELECTED;
	} else if (action == ACT_TAMING) {
		if (GemRB::GetPlayerStat(pc, IE_ANIMALS) <= 0) state = IE_GUI_BUTTON_DISABLED;
	} else if (action >= ACT_WEAPON1 && action <= ACT_WEAPON4) {
		state = SetWeaponButton(btn, action, pc, pcStats, invInfo);
	} else if (action == ACT_OFFHAND) { // only used in iwd2
		RunPending("ActionsWindow", "SetOffHandButton");
	} else if (action >= ACT_IWDQSPELL && action <= ACT_IWDQSPELL + 9) {
		SetBAM(btn, "stonspel", 0, 0);
		state = SetQSpellBtn(action - ACT_IWDQSPELL);
	} else if (action >= ACT_IWDQSONG && action <= ACT_IWDQSONG + 9) {
		SetBAM(btn, "stonsong", 0, 0);
		state = SetQSpellBtn(action - ACT_IWDQSONG);
	} else if (action >= ACT_IWDQSPEC && action <= ACT_IWDQSPEC + 9) {
		SetBAM(btn, "stonspec", 0, 0);
		state = SetQSpellBtn(action - ACT_IWDQSPEC);
	} else if (action >= ACT_QSPELL1 && action <= ACT_QSPELL3) {
		SetBAM(btn, "stonspel", 0, 0);
		state = SetQSpellBtn(action - ACT_QSPELL1);
	} else if (action >= ACT_IWDQITEM && action <= ACT_IWDQITEM + 9) {
		state = SetQSlotBtn(action - ACT_IWDQITEM, action);
	} else if (action == ACT_QSLOT1) {
		state = SetQSlotBtn(0, action);
	} else if (action == ACT_QSLOT2) {
		state = SetQSlotBtn(1, action);
	} else if (action == ACT_QSLOT3) {
		state = SetQSlotBtn(2, action);
	} else if (action == ACT_QSLOT4) {
		state = SetQSlotBtn(3, action);
	} else if (action == ACT_QSLOT5) {
		state = SetQSlotBtn(4, action);
	}
	return state;
}

static void SetupControls(Window* win, int pc, int actionOffset)
{
	const ActionButtonRow actionRow = GemRB::GetPlayerActionRow(pc);
	const auto pcStats = GemRB::GetPCStats(pc); // will be None for summons, familiars!
	const GemRB::InventoryInfo invInfo = GemRB::GetInventoryInfo(pc);
	fistDrawn = true;

	for (int i = 0; i < GUIBT_COUNT; i++) {
		Button* btn = GetControl<Button>(win, ScriptingId(i + actionOffset));
		if (!btn) throw std::runtime_error("Missing action buttons!");

		int action = actionRow[i];
		const int action2 = action == ACT_NONE ? -1 : action;

		SetFlags(btn, IE_GUI_BUTTON_NO_IMAGE | IE_GUI_BUTTON_ALIGN_BOTTOM | IE_GUI_BUTTON_ALIGN_RIGHT, BitOp::SET);
		SetIcon(btn, action2, i + 1);

		int state = SetupActionButton(pc, action, btn, i, pcStats, invInfo);

		const int disabledButton = GemRB::GetPlayerStat(pc, IE_DISABLEDBUTTON);
		const bool disablableAction = (action <= ACT_SKILLS) || (action >= ACT_QSPELL1 && action <= ACT_QSPELL3);
		// two entries don't match between the effect param and the constants
		// param          our values
		// 10 bardsong    ACT_QSLOT4=10  ACT_BARDSONG=20
		// 14 find traps  ACT_DEFEND=14  ACT_SEARCH=22
		if ((disabledButton & (1 << 10)) && action == 20) {
			action = 10;
		} else if ((disabledButton & (1 << 14)) && action == 22) {
			action = 14;
		}
		if (action < 0 || (disablableAction && (disabledButton & (1 << action)))) {
			state = IE_GUI_BUTTON_DISABLED;
		}
		// also check for when just spellcasting is disabled, without buttons
		const int disabledCasting = GemRB::GetPlayerStat(pc, IE_CASTING);
		if (action >= ACT_QSPELL1 && action <= ACT_QSPELL3 && pcStats && (disabledCasting & 4)) { // mage spells
			// look up what type of a quick spell this is
			int bookType = pcStats->QuickSpellsBookType[action - ACT_QSPELL1];
			if (bookType > 0) bookType = UnshiftBookType(bookType);
			if (bookType == IE_SPELL_TYPE_WIZARD) state = IE_GUI_BUTTON_DISABLED;
		}

		if (GameCheck::IsBG1() && state == IE_GUI_BUTTON_DISABLED) {
			// sigh, the disabled frames in guibtbut are all pressed and fully saturated
			SetState(btn, IE_GUI_BUTTON_UNPRESSED);
			SetDisabled(btn, true);
		} else {
			SetState(btn, state);
			SetDisabled(btn, false);
		}

		// you have to set this overlay up
		// this state check looks bizarre, but without it most buttons get misrendered
		// but let various quick spells handle this themselves
		if (action < ACT_IWDQSPELL && !(action >= ACT_QSPELL1 && action <= ACT_QSPELL3)) {
			EnableBorder(btn, 1, state == IE_GUI_BUTTON_DISABLED);
		}
	}

	// EE loot row toggle button
	if (Button* button = GetControl<Button>(CurrentWindow, 63)) {
		OnPress(button, [](Control*) { RunPending("GemRB", "ConsolidateLoot"); });
	}
}

}
