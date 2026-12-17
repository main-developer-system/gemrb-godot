// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB's GUI scripts, ported from Python (gemrb/GUIScripts) to C++. Each Python module is a
// namespace of the same name and each function keeps its name, so a GUIScripts/X.py function
// is found as gs::X::Function here. The GemRB.* calls they make (plugins/GUIScript/GUIScript.cpp)
// are in the gs::GemRB namespace, the GUIClasses.py methods in gs::GUIClasses, GUIDefines.py
// in GUIDefines.h and GameCheck.py in gs::GameCheck.
//
// GemRB's core reaches these through Interface::GetGUIScriptEngine()->RunFunction(module,
// function), as it reaches the Python ones; GUIScriptEngine.cpp holds the table. A function
// not ported yet is reported once by name when it is called.
#ifndef GEMRB_GUISCRIPTS_H
#define GEMRB_GUISCRIPTS_H

#include "GUIDefines.h"

#include "Button.h"
#include "Control.h"
#include "GUIScriptInterface.h"
#include "Label.h"
#include "ScriptEngine.h"
#include "TextArea.h"
#include "Window.h"

#include <functional>
#include <string>

namespace ie::gs {

using Parameter = ScriptEngine::Parameter;
using FunctionParameters = ScriptEngine::FunctionParameters;

// a call into a module not ported yet: reported once by name, then nothing happens
Parameter RunPending(const char* module, const char* function);

// GUIClasses.py: the methods the Python view objects carry, on the C++ views
namespace GUIClasses {
Region GetFrame(const View* view);
void SetFrame(View* view, const Region& frame);
void SetPos(View* view, int x, int y);
void SetSize(View* view, int w, int h);
Size GetSize(const View* view);
void SetVisible(View* view, bool visible);
bool IsVisible(const View* view);
void SetDisabled(View* view, bool disable);
// GemRB.View_SetFlags (a Button keeps its Disabled state through a SET)
bool SetFlags(View* view, unsigned int flags, BitOp op = BitOp::SET);
bool SetResizeFlags(View* view, unsigned int flags, BitOp op = BitOp::SET);
void AddAlias(View* view, const char* alias, ScriptingId id = 0, bool overwrite = false);
void Focus(View* view);
void Close(Window* win);
void ScrollTo(View* view, int x, int y);
Control* GetControl(const Window* win, ScriptingId id);
template<class T>
T* GetControl(const Window* win, ScriptingId id) { return dynamic_cast<T*>(GetControl(win, id)); }
// GemRB.Control_SetText: a strref, or text
void SetText(Control* ctrl, ieStrRef strref);
void SetText(Control* ctrl, const String& text);
// GemRB.Control_SetColor
void SetColor(Control* ctrl, const Color& color, int colorType = TA_COLOR_NORMAL);
// GemRB.Control_SetAction and the On* wrappers
void SetAction(Control* ctrl, std::function<void(Control*)> handler, Control::Action type, EventButton button = 0, Event::EventMods mod = 0, short count = 0);
void OnPress(Control* ctrl, std::function<void(Control*)> handler);
// GemRB.Button_SetHotKey (a key; the keymap.2da form comes with the key bindings)
void SetHotKey(Control* ctrl, KeyboardKey key, short mods = 0, bool global = false);
void ClearHotKey(Control* ctrl, bool global = false);
void MakeDefault(Control* ctrl, bool global = false);
// GemRB.View_SetBackground with a MOS/BMP name, or none
void SetBackground(View* view, const ResRef& image);
}

// GemRB.*: the engine calls of plugins/GUIScript/GUIScript.cpp the ported modules make
namespace GemRB {
Window* LoadWindow(ScriptingId id, const ScriptingGroup_t& pack, Window::WindowPosition pos = Window::PosCentered);
// GemRB.GetView: by alias (the lowest id when none is given)
View* GetView(const char* alias, ScriptingId id = 0);
template<class T>
T* GetView(const char* alias, ScriptingId id = 0) { return dynamic_cast<T*>(GetView(alias, id)); }
bool HasResource(const ResRef& name, uint16_t type, bool silent = false);
int GetSystemVariable(int var);
bool GameSetScreenFlags(unsigned int flags, BitOp op);
ieDword GetGUIFlags();
void GameSetPartySize(int size);
void GameSetProtagonistMode(int mode);
// GemRB.GetSprite(name, -1, 0, 0, 1): the size of a BAM frame or an image
Size GetSpriteSize(const ResRef& name);
void SetVar(const char* name, ieDword value);
ieDword GetVar(const char* name);
}

// GameCheck.py
namespace GameCheck {
bool IsPST();
bool IsIWD1();
bool IsBG1();
bool IsBG2();
bool IsBG2OrEE();
bool IsAnyEE();
bool IsGemRBDemo();
bool HasHOW();
bool HasMod(const char* folder);
bool HasWideScreenMod();
}

// the ported modules, in GUIScripts/ order
namespace GUICommon {
ScriptingGroup_t GetWindowPack();
}

namespace CommonWindow {
void SetGameGUIHidden(bool hide);
bool IsGameGUIHidden();
}

namespace MessageWindow {
void OnLoad();
void ToggleMenuWindow();
ResRef MWinBG(int size, const char* pack = nullptr);
void ToggleWindowMinimize(Window* win, int GSFlag = 0);
void ToggleActionbarClock(bool show);
void SetMWSize(int size, ieDword GSFlags);
void UpdateControlStatus(bool init = false);
}

namespace GUIWORLD {
Window* OpenDialogButton(ScriptingId id);
void DialogStarted();
void DialogEnded();
void CloseContinueWindow();
void NextDialogState();
void OpenEndMessageWindow();
void OpenContinueMessageWindow();
}

namespace Game {
// GUIScripts/<game>/Game.py: BG2's
void EnterGame();
}

}

#endif
