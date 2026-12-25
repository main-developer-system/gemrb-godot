// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/GUIDefines.py: the GUI constants the scripts use, by their Python names.
// Values that are engine enums elsewhere keep the Python value here (they are the same bits).
#ifndef GEMRB_GUIDEFINES_H
#define GEMRB_GUIDEFINES_H

// the engine defines some of these as macros, with the same values: those come from here
#include "Button.h"
#include "Font.h"
#include "Game.h"
#include "PCStatStruct.h"

namespace ie::gs {

// view flags
constexpr unsigned int IE_GUI_VIEW_RESIZE_NONE = 0;
constexpr unsigned int IE_GUI_VIEW_RESIZE_TOP = 1 << 0;
constexpr unsigned int IE_GUI_VIEW_RESIZE_BOTTOM = 1 << 1;
constexpr unsigned int IE_GUI_VIEW_RESIZE_VERTICAL = IE_GUI_VIEW_RESIZE_TOP | IE_GUI_VIEW_RESIZE_BOTTOM;
constexpr unsigned int IE_GUI_VIEW_RESIZE_LEFT = 1 << 3;
constexpr unsigned int IE_GUI_VIEW_RESIZE_RIGHT = 1 << 4;
constexpr unsigned int IE_GUI_VIEW_RESIZE_HORIZONTAL = IE_GUI_VIEW_RESIZE_LEFT | IE_GUI_VIEW_RESIZE_RIGHT;
constexpr unsigned int IE_GUI_VIEW_RESIZE_ALL = IE_GUI_VIEW_RESIZE_VERTICAL | IE_GUI_VIEW_RESIZE_HORIZONTAL;
constexpr unsigned int IE_GUI_VIEW_RESIZE_WIDTH = 1 << 27;
constexpr unsigned int IE_GUI_VIEW_RESIZE_HEIGHT = 1 << 26;

constexpr unsigned int IE_GUI_VIEW_INVISIBLE = 1u << 30;
constexpr unsigned int IE_GUI_VIEW_DISABLED = 1 << 29;
constexpr unsigned int IE_GUI_VIEW_IGNORE_EVENTS = 1 << 28;

// button flags

// textarea flags
constexpr unsigned int IE_GUI_TEXTAREA_AUTOSCROLL = 1;
constexpr unsigned int IE_GUI_TEXTAREA_HISTORY = 2;
constexpr unsigned int IE_GUI_TEXTAREA_EDITABLE = 4;

constexpr int TA_COLOR_NORMAL = 0;
constexpr int TA_COLOR_INITIALS = 1;
constexpr int TA_COLOR_BACKGROUND = 2;
constexpr int TA_COLOR_OPTIONS = 3;
constexpr int TA_COLOR_HOVER = 4;
constexpr int TA_COLOR_SELECTED = 5;

// window flags and positions
constexpr unsigned int WF_DRAGGABLE = 0x01;
constexpr unsigned int WF_BORDERLESS = 0x02;
constexpr unsigned int WF_DESTROY_ON_CLOSE = 0x04;
constexpr unsigned int WF_ALPHA_CHANNEL = 0x08;

constexpr int WINDOW_TOP = 0x01;
constexpr int WINDOW_BOTTOM = 0x02;
constexpr int WINDOW_VCENTER = 0x03;
constexpr int WINDOW_LEFT = 0x04;
constexpr int WINDOW_RIGHT = 0x08;
constexpr int WINDOW_HCENTER = 0xC;
constexpr int WINDOW_CENTER = 0xF;

// game screen flags (Game::ControlStatus)
constexpr unsigned int GS_PARTYAI = 1;
constexpr unsigned int GS_SMALLDIALOG = 0;
constexpr unsigned int GS_MEDIUMDIALOG = 2;
constexpr unsigned int GS_LARGEDIALOG = 6;
constexpr unsigned int GS_DIALOGMASK = 6;
constexpr unsigned int GS_DIALOG = 8;
constexpr unsigned int GS_HIDEGUI = 16;
constexpr unsigned int GS_OPTIONPANE = 32;
constexpr unsigned int GS_PORTRAITPANE = 64;

// GemRB.GetSystemVariable
constexpr int SV_BPP = 0;
constexpr int SV_WIDTH = 1;
constexpr int SV_HEIGHT = 2;

// button flags (more)
constexpr unsigned int IE_GUI_BUTTON_ALIGN_ANCHOR = 0x00001000;

// button states
constexpr int IE_GUI_BUTTON_ENABLED = 0;
constexpr int IE_GUI_BUTTON_UNPRESSED = 0;
constexpr int IE_GUI_BUTTON_PRESSED = 1;
constexpr int IE_GUI_BUTTON_SELECTED = 2;
constexpr int IE_GUI_BUTTON_DISABLED = 3;
constexpr int IE_GUI_BUTTON_LOCKED = 4;
constexpr int IE_GUI_BUTTON_FAKEDISABLED = 5;
constexpr int IE_GUI_BUTTON_FAKEPRESSED = 6;

// font alignment

// animation flags
constexpr int A_ANI_GAMEANIM = 4; // stops when game is paused

// GameControl screen flags
constexpr unsigned int SF_CENTERONACTOR = 0;

// GameControl target modes
constexpr int TARGET_MODE_NONE = 0;
constexpr int TARGET_MODE_TALK = 1;
constexpr int TARGET_MODE_ATTACK = 2;
constexpr int TARGET_MODE_CAST = 3;
constexpr int TARGET_MODE_DEFEND = 4;
constexpr int TARGET_MODE_PICK = 5;

// Game::SelectActor flags

// UpdateActionsWindow action levels
constexpr int UAW_STANDARD = 0;
constexpr int UAW_EQUIPMENT = 1;
constexpr int UAW_SPELLS = 2;
constexpr int UAW_INNATES = 3;
constexpr int UAW_QWEAPONS = 4;
constexpr int UAW_ALLMAGE = 5;
constexpr int UAW_SKILLS = 6;
constexpr int UAW_QSPELLS = 7;
constexpr int UAW_QSHAPES = 8;
constexpr int UAW_QSONGS = 9;
constexpr int UAW_BOOK = 10;
constexpr int UAW_2DASPELLS = 11;
constexpr int UAW_SPELLS_DIRECT = 12;
constexpr int UAW_QITEMS = 13;
constexpr int UAW_BG2SUMMONS = 14;
constexpr int UAW_WEAPONSETS = 15;
constexpr int UAW_CONFIGUREBAR = 16;
constexpr int UAW_MODALFEATS = 17;

// ie_action.py
constexpr int ACT_CLEAR = 34;
constexpr int ACT_RESTORE = 35;

// ie_modal.py
constexpr int MS_NONE = 0;
constexpr int MS_BATTLESONG = 1;
constexpr int MS_DETECTTRAPS = 2;
constexpr int MS_STEALTH = 3;
constexpr int MS_TURNUNDEAD = 4;
constexpr int MS_DANCE = 5;

// ie_stats.py
constexpr int CONTROLLED = 5;

// GUIDefines.py: GemRB.GetItem's "Function" bits
constexpr int ITM_F_DRINK = 1;
constexpr int ITM_F_READ = 2;
constexpr int ITM_F_CONTAINER = 4;
constexpr int ITM_F_ABILITIES = 8;

// GUIDefines.py: GUIEnhancements bits
constexpr int GE_CONTAINERS = 1;
constexpr int GE_TRY_IDENTIFY_ON_TRANSFER = 2;
constexpr int GE_ALWAYS_OPEN_CONTAINER_ITEMS = 4;
constexpr int GE_UNFOCUS_STOPS_SCROLLING = 8;
constexpr int GE_MARK_SCROLLS = 16;
constexpr int GE_PERSISTENT_IDENTIFICATION = 32;
constexpr int GE_SNAP_PORTWIN = 64;
constexpr int GE_DIM_SPOKEN_CHOICES = 128;

// ie_slots.py
constexpr int TYPE_OFFHAND = 6; //offhand (shield/weapon)

constexpr int SHOP_SELL = 2;
constexpr int SHOP_FULL = 0x10000; // StoreActionFlags::CAPACITY

// ie_spells.py: LearnSpell results
constexpr int LSR_OK = 0;
constexpr int LSR_KNOWN = 1; //already knows
constexpr int LSR_INVALID = 2; //invalid resref
constexpr int LSR_FAILED = 3; //failed stat roll
constexpr int LSR_STAT = 4; //insufficient stat (can't learn the spell due to low stat)
constexpr int LSR_LEVEL = 5; //insufficient level (low mage, etc level)
constexpr int LSR_FULL = 6; //can't learn more spells of this level (due to level)

// ie_spells.py
constexpr int SP_IDENTIFY = 1; // any spell that cannot be cast from the menu
// ie_sounds.py
constexpr int DEF_IDENTIFY = 30;

}


#endif
