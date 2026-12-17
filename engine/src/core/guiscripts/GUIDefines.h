// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/GUIDefines.py: the GUI constants the scripts use, by their Python names.
// Values that are engine enums elsewhere keep the Python value here (they are the same bits).
#ifndef GEMRB_GUIDEFINES_H
#define GEMRB_GUIDEFINES_H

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
constexpr unsigned int IE_GUI_BUTTON_NORMAL = 0x00000004;
constexpr unsigned int IE_GUI_BUTTON_NO_IMAGE = 0x00000001;
constexpr unsigned int IE_GUI_BUTTON_PICTURE = 0x00000002;
constexpr unsigned int IE_GUI_BUTTON_SOUND = 0x00000004;
constexpr unsigned int IE_GUI_BUTTON_CAPS = 0x00000008;
constexpr unsigned int IE_GUI_BUTTON_CHECKBOX = 0x00000010;
constexpr unsigned int IE_GUI_BUTTON_RADIOBUTTON = 0x00000020;
constexpr unsigned int IE_GUI_BUTTON_NO_TOOLTIP = 0x00800000;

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

}

#endif
