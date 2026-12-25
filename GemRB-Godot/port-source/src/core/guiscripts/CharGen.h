// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// What GemRB's character creation scripts share: the table reads they make through
// GTable.GetValue, the level-up modules (LUCommon, LUSkillsSelection, LUProfsSelection,
// LUSpellSelection), the spellbook and paper doll helpers, and the bindings only they call.
#ifndef GEMRB_CHARGEN_H
#define GEMRB_CHARGEN_H

#include "GUIScripts.h"

#include <array>
#include <cstdlib>
#include <map>
#include <memory>

namespace ie {
class ScrollBar;
}

namespace ie::gs {

// Table.GetValue(row, col, type), by the type asked for
namespace Cell {
// rows and columns go by index or by name, as in GetValue
inline Table2DA::index_t Arg(int i) { return Table2DA::index_t(i); }
inline Table2DA::index_t Arg(Table2DA::index_t i) { return i; }
inline std::string_view Arg(const char* s) { return s; }
inline std::string_view Arg(const std::string& s) { return s; }
// no type given: a number when the cell is one, else text
inline std::optional<long> Number(const std::string& cell)
{
	long val;
	if (!valid_signednumber(cell.c_str(), val)) return std::nullopt;
	return val;
}
template<class R, class C>
long Int(const AutoTable& t, const R& row, const C& col) // GTV_INT
{
	return std::strtol(t->QueryField(Arg(row), Arg(col)).c_str(), nullptr, 0);
}
template<class R, class C>
std::string Str(const AutoTable& t, const R& row, const C& col) // GTV_STR
{
	return t->QueryField(Arg(row), Arg(col));
}
template<class R, class C>
String Ref(const AutoTable& t, const R& row, const C& col) // GTV_REF
{
	return GemRB::GetString(ieStrRef(Int(t, row, col)));
}
// whether Python would take the untyped cell as true
template<class R, class C>
bool True(const AutoTable& t, const R& row, const C& col)
{
	const std::string cell = t->QueryField(Arg(row), Arg(col));
	const auto number = Number(cell);
	return number ? *number != 0 : !cell.empty();
}
AutoTable Load(const std::string& name, bool silent = false);
}

// a window kept between callbacks, as the Python view objects are: it is null once closed
class WindowRef {
	ScriptingId id = 0;
	ScriptingGroup_t pack;

public:
	WindowRef& operator=(const Window* win);
	Window* Get() const;
	explicit operator bool() const { return Get() != nullptr; }
	void Close() const;
};

String ToText(long value); // str(int)

namespace GUIClasses {
// SetText with an untyped cell: a strref, or the text itself
void SetText(Control* ctrl, const std::string& cell);
void Append(TextArea* ta, const String& text);
// GWindow.CreateScrollBar; no BAM means the game's usual one
ScrollBar* CreateScrollBar(Window* win, ScriptingId id, const Region& frame, const ResRef& bam = ResRef());
// GScrollBar.SetVarAssoc
void SetScrollVarAssoc(Control* sb, const char* varName, int val, int min, int max);
inline void SetScrollVarAssoc(Control* sb, const char* varName, int val) { SetScrollVarAssoc(sb, varName, val, 0, val); }
void DeleteControl(Window* win, ScriptingId id);
void AliasControls(Window* win, const std::map<std::string, ScriptingId>& map);
Control* GetControlAlias(const Window* win, const std::string& alias);
template<class T>
T* GetControlAlias(const Window* win, const std::string& alias) { return dynamic_cast<T*>(GetControlAlias(win, alias)); }
// GWindow.ReplaceSubview(id, IE_GUI_TEXTAREA, font)
TextArea* ReplaceWithTextArea(Window* win, ScriptingId id, const ResRef& font);
// GTextArea.ListResources and SetOptions
std::vector<String> ListResources(TextArea* ta, int type, int flags = 0);
void SetOptions(TextArea* ta, const std::vector<String>& options);
}

namespace GemRB {
int CreatePlayer(const ResRef& creature, int playerSlot, bool import = false, int versionOverride = 0);
String GetToken(const char* name);
void SetPlayerName(int globalID, const String& name, unsigned char which = 0);
void FillPlayerInfo(int globalID, const ResRef& largePortrait, const ResRef& smallPortrait);
ResRef GetPlayerPortraitRef(int partyID, int which);
void SetPlayerSound(int globalID, const String& sound);
String GetPlayerSound(int globalID, bool full = false);
void SetPlayerScript(int globalID, const ResRef& script);
void LeaveParty(int globalID, int initDialog = 0);
void SetPlayerString(int globalID, int slot, ieStrRef ref);
ieStrRef CreateString(ieStrRef ref, const String& text);
int SaveCharacter(int globalID, const std::string& name);
void GameSetReputation(int reputation);
bool GameSetExpansion(int value);
void SetMemorizableSpellsCount(int globalID, int value, int type, int level);
void ChargeSpells(int globalID);
void RemoveEffects(int globalID, const ResRef& spell);
void CreateItem(int globalID, const ResRef& item, int slot, int charge0, int charge1, int charge2);
}

namespace Main { // Main.py: what GemRB runs once the game type is known
void Init();
}

namespace GameCheck {
bool IsBG1OrEE();
bool UsesBG2GUI();
bool IsBGT(const char* mode);
bool HasCA();
}

namespace GUICommon {
std::string GetClassRowNameByIndex(int index);
void ResolveClassAbilities(int pc, const std::string& className);
void AddClassAbilities(int pc, const std::string& table, int level = 1, int levelDiff = 1, int align = -1);
void RemoveClassAbilities(int pc, const std::string& table, int level);
void AddDefaultVoiceSet(TextArea* voiceList, const std::vector<String>& voices);
std::string OverrideDefaultVoiceSet(int gender, const std::string& sound);
}

namespace BGCommon {
void SetReputation();
}

namespace CommonWindow {
void AddScrollbarProxy(Window* win, ScrollBar* sbar, const View* leftctl);
}

namespace Spellbook {
// what GetMageSpells answers: 0 not learnable, 1 learnable, 2 of the specialist's school
struct LearnableSpell {
	ResRef ref;
	int type;
};
String GetKnownSpellsDescription(int actor, int bookType);
std::vector<LearnableSpell> GetMageSpells(int kit, int alignment, int level);
std::vector<LearnableSpell> GetKnownPriestSpells(int pc, int level, int bookType);
std::vector<ResRef> GetLearnablePriestSpells(int classFlag, int alignment, int level);
std::string GetPriestSpellTable(const std::string& table);
int SetupSpellLevels(int pc, const std::string& table, int type, int level);
void LearnPriestSpells(int pc, int level, int mask);
int RemoveKnownSpells(int pc, int type, int level1 = 1, int level2 = 1, bool noslots = false, int kit = 0);
void LearnSpell(int pc, const ResRef& spell, int bookType, int level, int count, int flags = 0);
int GetClassFlag(const std::string& table);
std::string GetSpellLearningTable(const std::string& table);
bool IsSorcererKit(int pc);
int HasSorcererBook(const std::string& className);
}

namespace LUCommon {
using Levels = std::vector<int>; // empty: the actor's own (Python None)
int GetNextLevelFromExp(double xp, int classID);
Levels GetNextLevels(int actor, const std::vector<int>& classes);
Levels GetLevelDiff(int actor, const Levels& level);
void SetupSavingThrows(int pc, const Levels& level = {});
void SetupThaco(int pc, const Levels& level = {});
void SetupLore(int pc, const Levels& levelDiff = {});
void SetupHP(int pc, const Levels& level = {}, const Levels& levelDiff = {});
}

namespace LUSkillsSelection {
enum { LUSKILLS_TYPE_LEVELUP = 1, LUSKILLS_TYPE_CHARGEN = 2, LUSKILLS_TYPE_DUALCLASS = 4 };
void SetupSkillsWindow(int pc, int type, Window* window, std::function<void()> callback, std::vector<int> level1 = { 0, 0, 0 }, std::vector<int> level2 = { 1, 1, 1 }, int classid = 0, bool scroll = true);
void SkillsSave(int pc);
void SkillsNullify(int pc = 0);
}

namespace LUProfsSelection {
enum { LUPROFS_TYPE_LEVELUP = 1, LUPROFS_TYPE_DUALCLASS = 2, LUPROFS_TYPE_CHARGEN = 4 };
void SetupProfsWindow(int pc, int type, Window* window, std::function<void()> callback, const std::vector<int>& level1 = { 0, 0, 0 }, const std::vector<int>& level2 = { 1, 1, 1 }, int classid = 0, bool scroll = true, int profTableOffset = 8);
void ProfsSave(int pc, int type = LUPROFS_TYPE_LEVELUP);
void ProfsNullify();
}

namespace LUSpellSelection {
void OpenSpellsWindow(int actor, std::string table, int level, int diff, int kit = 0, bool gen = false, bool recommend = true);
}

namespace PaperDoll {
using ColorStats = std::map<unsigned int, int>;
ColorStats ColorStatsFromPortrait(const std::string& portrait);
ColorStats ColorStatsFromPC(int pc);
ResRef GetActorPaperDoll(int pc);
void SaveStats(const ColorStats& stats, int pc);
Window* SelectColorForPC(unsigned int stat, int pc, const std::string& pack);
// the stats are shared with the window's callbacks, as the Python dict is
Window* OpenPaperDollWindow(int pc, const std::string& pack, std::shared_ptr<ColorStats> stats);
}

namespace GUIREC {
String GetStatOverview(int pc, std::array<int, 3> levelDiff = { 0, 0, 0 });
void UpdateActorDescription(Window* window);
}

namespace PortraitWindow {
constexpr int FRAME_PC_SELECTED = 0;
constexpr int FRAME_PC_TARGET = 1;
std::vector<Button*> GetPortraitButtons(Window* window, int extraSlots = 0);
}

namespace PartyReform {
void OpenReformPartyWindow();
}

namespace LevelUp {
void OpenLevelUpWindow();
}

namespace DualClass {
void DualClassWindow();
}

namespace GUIPortraitCommon {
void OnLoad(bool portraitModification = false);
}

namespace CharGenCommon {
void PositionCharGenWin(Window* window, int yOffset = 0, int xOffset = 0);
void DisplayOverview(int step);
void CloseCharGenWindow();
}

// the OnLoad of each script the steps name with SetNextScript
const std::map<std::string, std::function<void()>>& CharGenScripts();

}

#endif
