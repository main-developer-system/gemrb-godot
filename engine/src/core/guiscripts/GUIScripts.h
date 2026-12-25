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

#include "Actor.h"
#include "SaveGame.h"
#include "PCStatStruct.h"
#include "TableMgr.h"

#include <array>
#include <map>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace ie {
class MapControl;
class WorldMapControl;
}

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
void SetWindowAction(Window* win, std::function<void(Window*)> handler, Window::Action action);
// GemRB.Button_SetHotKey (a key; the keymap.2da form comes with the key bindings)
void SetHotKey(Control* ctrl, KeyboardKey key, short mods = 0, bool global = false);
void ClearHotKey(Control* ctrl, bool global = false);
void MakeDefault(Control* ctrl, bool global = false);
// GemRB.View_SetBackground with a MOS/BMP name, or none
void SetBackground(View* view, const ResRef& image);
// GControl.OnRightPress, OnShiftPress, OnMouseEnter, OnMouseLeave
void OnRightPress(Control* ctrl, std::function<void(Control*)> handler);
void OnShiftPress(Control* ctrl, std::function<void(Control*)> handler);
void OnMouseEnter(Control* ctrl, std::function<void(Control*)> handler);
void OnMouseLeave(Control* ctrl, std::function<void(Control*)> handler);
// GControl.OnChange; GTextArea.OnSelect
void OnChange(Control* ctrl, std::function<void(Control*)> handler);
void OnSelect(Control* ctrl, std::function<void(Control*)> handler);
void OnDoublePress(Control* ctrl, std::function<void(Control*)> handler);
// GemRB.Button_SetHotKey with a keymap.2da name: the key and the function it runs
void SetHotKey(Control* ctrl, const char* keymapName, bool global = false);
void MakeEscape(Control* ctrl, bool global = false);
// GemRB.Control_SetText with a bytearray (the state fonts' ISO-8859-1 glyphs)
void SetTextBytes(Control* ctrl, const std::string& bytes);
// GemRB.View_SetTooltip: a strref, or text
void SetTooltip(View* view, ieStrRef strref);
void SetTooltip(View* view, const String& text);
// GemRB.Control_SetFont
void SetFont(Control* ctrl, const ResRef& font, int which = 0);
// GemRB.Control_SetVarAssoc
void SetVarAssoc(Control* ctrl, const char* varName, Control::value_t value, Control::value_t min = Control::INVALID_VALUE, Control::value_t max = Control::INVALID_VALUE);
// GControl.Value: the value the control was bound with
Control::value_t GetValue(const Control* ctrl);
// GView.GetInsetFrame: the view's frame in its own coordinates, inset by l, r, t, b
Region GetInsetFrame(const View* view, int l = 0, int r = -1, int t = -1, int b = -1);
// GView.CreateLabel/CreateButton/CreateTextArea (CreateView + AddSubview): a control in
// the view's window, under the view
Label* CreateLabel(View* parent, ScriptingId id, const Region& frame, const ResRef& font, const String& text, unsigned char align);
Button* CreateButton(View* parent, ScriptingId id, const Region& frame);
TextArea* CreateTextArea(View* parent, ScriptingId id, const Region& frame, const ResRef& font);
// GButton methods
void SetSprites(Button* btn, const ResRef& bam, int cycle, int unpressed, int pressed, int selected, int disabled);
void SetBorder(Button* btn, int index, const Color& color, bool enabled = false, bool filled = false, const Region* rgn = nullptr);
void EnableBorder(Button* btn, int index, bool enabled);
void SetState(Button* btn, int state);
void SetPicture(Button* btn, Holder<Sprite2D> pic, const ResRef& defaultPic = ResRef());
void SetBAM(Button* btn, const ResRef& bam, int cycle, int frame, int pal = -1);
void SetAnchor(Button* btn, int x, int y);
void SetPictureClipping(Button* btn, double clipping);
void SetOverlay(Button* btn, double clipping, const Color& src, const Color& dest);
void SetAnimation(Button* btn, const ResRef& bam, int cycle = 0, int flags = 0);
// GemRB.Button_SetActionIcon: guibtact.2da row index; resolve finds the handler the
// module defines as Action<row>Pressed / Action<row>RightPressed (none when absent)
using HandlerResolver = std::function<std::function<void(Control*)>(const std::string& name)>;
void SetActionIcon(Button* btn, const HandlerResolver& resolve, int index, int function = 0);
// GemRB.Button_SetSpellIcon and Button_SetItemIcon
void SetSpellIcon(Button* btn, const ResRef& spell, int type = 0, int tooltip = 0, int function = 0);
// GemRB_Button_SetPLT: colors maps a color stat to its value (PaperDoll's stats dict)
void SetPLT(Button* btn, const ResRef& resRef, const std::map<unsigned int, int>& colors, int type = 0);
void SetItemIcon(Button* btn, const ResRef& item, int which = 0, int tooltip = 0, int function = 0, const ResRef& item2 = ResRef(), const ResRef& bam3 = ResRef());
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
std::optional<ieDword> GetVarOpt(const char* name);
void UnsetVar(const char* name);
void SetToken(const char* name, const String& value);
String GetString(ieStrRef strref, int flags = 0);
Holder<Sprite2D> GetSprite(const ResRef& name, int pal = -1, int cycle = 0, int frame = 0);
ieDword GetGameTime();
bool GamePause(int pause, int quiet);
void DisplayString(ieStrRef strref, const Color& color, int globalID = 0);
void PlaySound(const char* sound, const char* channel = nullptr);
void ExecuteString(const char* action, int slot = 0);

// the actor calls take a party slot (1-based) or, above 1000, a global id; an actor that is
// not there throws, as the Python binding raises
Actor* GetActor(int globalID);
int GetPartySize();
int GetPlayerStat(int globalID, unsigned int stat, bool base = false);
// GemRB.GetPlayerStat answers "?" for IE_HITPOINTS when the hit points are hidden
bool HasVisibleHP(int globalID);
int GetPlayerLevel(int globalID, int classis);
String GetPlayerName(int globalID, int which = 0);
std::string GetPlayerStates(int globalID);
// GemRB.GetPlayerPortrait(pc, which)["Sprite"]
Holder<Sprite2D> GetPlayerPortrait(int partyID, int which = 0);
ActionButtonRow GetPlayerActionRow(int globalID);
struct PCStatsInfo {
	std::array<ResRef, MAX_QSLOTS> QuickSpells;
	std::array<int, MAX_QSLOTS> QuickSpellsBookType {};
	std::array<int, MAX_QUICKITEMSLOT> QuickItemSlots {};
	std::array<int, MAX_QUICKITEMSLOT> QuickItemHeaders {};
	std::array<int, MAX_QUICKWEAPONSLOT> QuickWeaponSlots {};
	std::array<int, MAX_QUICKWEAPONSLOT> QuickWeaponHeaders {};
	// the record sheet's part
	ieStrRef BestKilledName = ieStrRef::INVALID;
	ieDword BestKilledXP = 0;
	ieDword AwayTime = 0;
	ieDword JoinDate = 0;
	ieDword KillsChapterXP = 0;
	ieDword KillsChapterCount = 0;
	ieDword KillsTotalXP = 0;
	ieDword KillsTotalCount = 0;
	ieStrRef FavouriteSpell = ieStrRef(-1);
	ieStrRef FavouriteWeapon = ieStrRef(-1);
};
// GemRB_GetCombatDetails: an empty result (Python's empty dict) is std::nullopt
struct CombatDetails {
	int Slot = 0, Flags = 0, Enchantment = 0, Range = 0, Proficiency = 0;
	int DamageBonus = 0, Speed = 0, CriticalBonus = 0, Style = 0, APR = 0;
	int CriticalMultiplier = 0, CriticalRange = 0, ProfDmgBon = 0, LauncherDmgBon = 0, WeaponStrBonus = 0;
	int HitHeaderNumDice = 0, HitHeaderDiceSides = 0, HitHeaderDiceBonus = 0;
	struct { int Total = 0, Natural = 0, Armor = 0, Shield = 0, Deflection = 0, Generic = 0, Dexterity = 0, Wisdom = 0; } AC;
	struct { int Total = 0, Base = 0, Armor = 0, Shield = 0, Proficiency = 0, Generic = 0, Ability = 0, Weapon = 0; } ToHitStats;
};
std::optional<CombatDetails> GetCombatDetails(int globalID, int leftorright);
bool IsDualWielding(int globalID);
// GemRB_GetPlayerScript: none for an empty slot
std::optional<ResRef> GetPlayerScript(int globalID, int index = -1);
int GetMemorizableSpellsCount(int globalID, int spellType, int level, bool bonus = true);
ieStrRef GetPlayerString(int globalID, unsigned int index);
std::optional<PCStatsInfo> GetPCStats(int partyID);
struct InventoryInfo {
	std::optional<int> MagicSlot;
	int FistSlot = 0;
	int WeaponSlot = 0;
	int UsedSlot = 0;
	bool HasEquippedAbilities = false;
};
InventoryInfo GetInventoryInfo(int globalID);
struct SlotItem {
	ResRef ItemResRef;
	std::array<int, 3> Usages {};
	ieDword Flags = 0;
	int Header = -1;
	int Slot = 0;
	int LauncherSlot = 0;
};
std::optional<SlotItem> GetSlotItem(int globalID, int idx, bool translated = false);
// GemRB_GetSlotType: one inventory slot's type (GemRBItems.cpp)
struct SlotTypeInfo {
	int Slot = 0;
	int Type = 0;
	int ID = 0;
	ieStrRef Tip = ieStrRef::INVALID;
	int Flags = 0;
	ResRef ResRef;
	int Effects = 0;
};
int GetSlotTypeCount();
SlotTypeInfo GetSlotType(int idx, int partyID = 0);
struct ContainerInfo {
	int Type = 0;
	int ItemCount = 0;
};
ContainerInfo GetContainer(int partyID, bool autoselect = false);
struct ContainerItem {
	ResRef ItemResRef;
	std::array<int, 3> Usages {};
	ieDword Flags = 0;
	ieStrRef ItemName = ieStrRef::INVALID;
	ieStrRef ItemDesc = ieStrRef::INVALID;
};
std::optional<ContainerItem> GetContainerItem(int globalID, int index);
struct ItemInfo {
	ieStrRef ItemName = ieStrRef::INVALID, ItemNameIdentified = ieStrRef::INVALID;
	ieStrRef ItemDesc = ieStrRef::INVALID, ItemDescIdentified = ieStrRef::INVALID;
	ResRef ItemIcon, DescIcon, BrokenItem, Dialog, Spell;
	int MaxStackAmount = 0;
	ieStrRef DialogName = ieStrRef::INVALID;
	int Price = 0;
	int Type = 0;
	std::string AnimationType;
	int Exclusion = 0;
	int LoreToID = 0;
	int Enchantment = 0;
	int MaxCharge = 0;
	ieDword UsabilityBitmask = 0;
	ieDword KitUsability = 0;
	std::vector<ieStrRef> Tooltips;
	std::vector<int> Locations;
	int Function = 0;
};
std::optional<ItemInfo> GetItem(const ResRef& resref);
void DragItem(int globalID, int slot, const ResRef& icon, int count = 0, int type = 0);
// the ASI_ result, -1 when nothing is dragged (Python None)
int DropDraggedItem(int globalID, int slot);
bool IsDraggingItem();
int CanUseItemType(int slotType, const ResRef& item, int globalID = 0, bool equipped = false);
int GetEquippedAmmunition(int globalID);
int GetMaxEncumbrance(int globalID);
int GameGetPartyGold();
void LeaveContainer();
void ChangeContainerItem(int globalID, int slot, int action);
bool EvaluateString(const char* string, bool quiet = false);
void SetGlobal(const char* variable, const char* context, int value);
bool ChangeItemFlag(int globalID, int slot, int flags, BitOp mode);
bool HasSpecialSpell(int globalID, int specialtype, int useup);
int HasSpecialItem(int globalID, int itemtype, int useup);
void SetupQuickItemSlot(int globalID, int qslotID, int slot, int headerIndex = 0, bool translation = true);
int LearnSpell(int globalID, const ResRef& spell, int flags = 0, int booktype = -1, int level = -1);
bool RemoveItem(int globalID, int slot, int count = 0);
void PlayDefaultSound(int index, const char* channel = nullptr);
// the store calls (GemRBItems.cpp)
struct StoreInfo {
	int StoreType = 0;
	ieStrRef StoreName = ieStrRef::INVALID;
	int StoreDrinkCount = 0, StoreCureCount = 0, StoreItemCount = 0, StoreCapacity = 0, StoreOwner = 0;
	std::array<std::optional<int>, 4> StoreRoomPrices {}; // None for rooms the store lacks
	std::array<std::optional<int>, 7> StoreButtons {};
	int StoreFlags = 0;
	ResRef TavernRumour, TempleRumour;
	int IDPrice = 0, Lore = 0, Depreciation = 0, SellMarkup = 0, BuyMarkup = 0, StealFailure = 0;
};
struct StoreItem {
	ResRef ItemResRef;
	std::array<int, 3> Usages {};
	ieDword Flags = 0;
	int Purchased = 0;
	int Amount = 0; // -1 for an infinite supply
	ieStrRef ItemName = ieStrRef::INVALID, ItemDesc = ieStrRef::INVALID;
	int Price = 0;
};
struct StoreDrink {
	ieStrRef DrinkName = ieStrRef::INVALID;
	int Price = 0;
	int Strength = 0;
};
struct StoreCure {
	ResRef CureResRef;
	int Price = 0;
	ieStrRef Description = ieStrRef::INVALID;
};
struct SpellInfo {
	int SpellType = 0;
	ieStrRef SpellName = ieStrRef::INVALID, SpellDesc = ieStrRef::INVALID;
	ResRef SpellbookIcon;
	int SpellExclusion = 0, SpellDivine = 0, SpellSchool = 0, SpellSecondary = 0, SpellLevel = 0;
	ResRef Completion;
	int SpellTargetType = 0, SpellLocation = 0, HeaderFlags = 0;
	bool NonHostile = false;
	ResRef SpellResRef;
};
void EnterStore(const ResRef& storeRef);
void LeaveStore();
void LoadRighthandStore(const ResRef& storeRef);
void CloseRighthandStore();
std::optional<StoreInfo> GetStore(bool rh = false);
int IsValidStoreItem(int globalID, int slot, int type = 0);
int FindStoreItem(const ResRef& resref);
void SetPurchasedAmount(int slot, int amount, int type = 0);
int ChangeStoreItem(int globalID, int slot, int action);
std::optional<StoreItem> GetStoreItem(int index, bool rh = false);
std::optional<StoreDrink> GetStoreDrink(int index);
std::optional<StoreCure> GetStoreCure(int index);
ieStrRef GetRumour(int percent, const ResRef& rumourRef);
void StealFailed();
std::vector<int> GetSlots(int globalID, int slotType, int flag = 1);
std::optional<SpellInfo> GetSpell(const ResRef& resref, bool silent = false);
int HasFeat(int globalID, int feat);
void ApplySpell(int globalID, const ResRef& spell, int casterID = 0);
int Roll(int dice, int size, int add);
int IncreaseReputation(int donation);
int GetAbilityBonus(int stat, int column, int value, int ex = 0);
int GameGetReputation();
void GameSetPartyGold(int gold, bool add = false);
void SetPlayerStat(int globalID, unsigned int stat, long value, bool pcf = true);
bool ValidTarget(int globalID, int flags);
ResRef GetAvatarsValue(int globalID, int col);
std::optional<int> GetCombatDetailsStyle(int globalID, int leftorright);
int GetEquippedQuickSlot(int globalID, bool noTrans = false);
void SetEquippedQuickSlot(int globalID, int slot, int ability);
int GetModalState(int globalID);
void SetModalState(int globalID, int state, const ResRef& spell = ResRef());
size_t GetSpelldataCount(int globalID, int type = 2047);
void SpellCast(int globalID, int type, unsigned int spell, const char* resRef = nullptr);
void UseItem(int globalID, int slot, int header, int forcetarget = -1);
void ClearActions(int globalID);
int GetSelectedSize();
std::vector<ieDword> GetSelectedActors();
int GameGetFirstSelectedActor();
int GameGetFirstSelectedPC();
int GameGetSelectedPCSingle();
bool GameIsPCSelected(int partyID);
void GameSelectPC(int partyID, bool select, unsigned int flags = 0);
bool GameSelectPCSingle(int index);
void ActOnPC(int partyID);
void GameControlLocateActor(int globalID);
void GameControlSetTargetMode(int mode, int types = GA_SELECT | GA_NO_DEAD | GA_NO_HIDDEN | GA_NO_UNSCHEDULED);
int GameControlGetTargetMode();
bool GameControlSetScreenFlags(unsigned int flags, BitOp op);
int GameGetFormation(int which = -1);
void GameSetFormation(int formation, int which = -1);
bool RunRestScripts();
struct RestInfo {
	bool Error = false;
	ieStrRef ErrorMsg = ieStrRef::INVALID;
	bool Cutscene = false;
};
RestInfo RestParty(int flags, int dream, int hp);
void SetTimedEvent(std::function<void()> handler, int rounds, bool keep = false);
}

// GameCheck.py
namespace GameCheck {
bool IsPST();
bool IsIWD1();
bool IsIWD2();
bool IsIWD();
bool IsBG1();
bool IsBG2();
bool IsBG2OrEE();
bool IsBG2EE();
bool IsHOW();
bool HasTOB();
bool IsTOB();
bool IsBG2Demo();
bool IsBGEE();
bool IsPSTEE();
bool IsAnyEE();
bool IsGemRBDemo();
bool HasHOW();
bool HasMod(const char* folder);
bool HasWideScreenMod();
}

// the ported modules, in GUIScripts/ order
namespace GUICommon {
String GetActorClassTitle(int actor);
void DisplayAC(int pc, Window* window, ScriptingId labelID);
bool CanDualClass(int actor);
bool IsWarrior(int actor);
String SetCurrentDateTokens(const GemRB::PCStatsInfo& stat, bool plural = false);
ScriptingGroup_t GetWindowPack();
void SelectAllOnPress();
void LocationPressed();
void SetGamedaysAndHourToken();
String SetFullDateTokens(int days, int hours, bool anded);
void SetButtonAnchor(Button* btn, int x = 4, int y = 4);
void UpdateMageSchool(int pc);
// classes.2da/clastext.2da row names; "" for a class with no row
std::string GetClassRowName(int globalID);
std::string GetRaceRowName(int actor, int race = -1);
std::string GetClassRowNameByClass(int classID);
int HasMultiClassBits(int actor);
struct DualInfo {
	int status = 0; // 0 single, 1 old class is a kit, 3 new class is a kit, 2 otherwise
	std::string first;
	std::string second;
	std::string kitName;
	int kitIndex = 0;
};
DualInfo IsDualClassedDetailed(int actor, bool verbose = true);
bool IsDualClassed(int actor);
bool IsDualSwap(int actor);
// [count, class ids...]
std::array<int, 4> IsMultiClassed(int actor, bool verbose);
bool IsNamelessOne(int actor);
std::string NamelessOneClass(int actor);
int GetKitIndex(int actor);
std::string GetKitRowName(int pc, bool extraCheck = true, int idx = -1);
}

// CommonTables.py
namespace CommonTables {
void Load();
extern AutoTable StrMod, StrModEx;
extern AutoTable Classes, KitList, ClassSkills, Races, NextLevel;
extern AutoTable Pdolls, SpellDisplay, Aligns, ItemType;
extern AutoTable WeapProfs, CharProfs, RaceData, ClassText;
extern AutoTable Ability;
}

namespace LUCommon {
int GetNextLevelExp(int level, const std::string& className);
bool CanLevelUp(int actor);
}

namespace Clock {
void CreateClockButton(Button* btn);
void UpdateClock();
}

namespace ActionsWindow {
void OpenActionsWindowControls(Window* win);
void UpdateActionsWindow();
void SetActionLevel(int level);
void EmptyControls();
// runs the handler of that name, as the module globals() would; false if there is none
bool RunHandler(const std::string& name);
// the spell bar's buttons (Spellbook.SetupSpellIcons)
void SetActionIconWorkaround(Button* btn, int action, int function);
void SpellPressed();
void SpellRightPressed();
void SpellShiftPressed();
}

namespace PortraitWindow {
Window* OpenPortraitWindow(int needcontrols = 0, int pos = WINDOW_RIGHT | WINDOW_VCENTER);
void UpdatePortraitWindow();
void SnapPortraitWindow(bool snap);
}

namespace InventoryCommon {
void OnDropItemToPC(int pc);
}

namespace GemRB {
void RevealArea(int x, int y, int radius, int value);
void SetMapnote(int x, int y, ieWord color, String text);
void CreateMovement(const ResRef& area, const std::string& entrance, int direction = 0);
std::string GetGameString(int index);
struct DestinationArea {
	ResRef Target, Destination;
	std::string Entrance;
	int Direction = 0;
	int Distance = 0;
};
std::optional<DestinationArea> GetDestinationArea(const WorldMapControl* wmc, bool eval = false);
void Scroll(View* view, int x, int y, bool relative = true);
}

namespace GUIClasses {
MapControl* ReplaceWithMapControl(Window* win, ScriptingId id, Control* label);
WorldMapControl* ReplaceWithWorldMapControl(Window* win, ScriptingId id, const ResRef& font, const ResRef& anim, const Color* normal, const Color* selected, const Color* notvisited);
}

namespace GemRB {
struct JournalEntry {
	ieStrRef Text;
	ieDword GameTime;
	int Section;
	int Chapter;
};
int GetJournalSize(int chapter, int section = -1);
std::optional<JournalEntry> GetJournalEntry(int chapter, int index, int section = -1);
void SetJournalEntry(const String& text, int section = -1, ieDword chapter = ieDword(-1), ieStrRef feedback = ieStrRef::INVALID);
void SetJournalEntry(ieStrRef strref, int section = -1, ieDword chapter = ieDword(-1), ieStrRef feedback = ieStrRef::INVALID);
ieDword GetGameVar(const char* variable);
}

namespace GUIJRNL { // bg2's GUIJRNL.py
Window* ToggleJournalWindow(Control* btn);
Window* OpenJournalWindow(Control* btn);
}

namespace GUIMA {
Window* ToggleMapWindow(Control* btn);
Window* OpenMapWindow(Control* btn);
void OpenTravelWindow(std::optional<int> travel);
void ShowMap();
WorldMapControl* GetWorldMapControl();
}

namespace GUIMACommon {
void MoveToNewArea();
}

namespace Spellbook {
int HasSpell(int actor, int spellType, int level, const ResRef& ref);
int HasSorcererBook(int pc);
// Spellbook.GetMemorizedSpells: GetSpell's dict plus the counts
struct MemoSpell {
	GemRB::SpellInfo info;
	int KnownCount = 0, MemoCount = 0, SpellIndex = 0;
};
std::vector<MemoSpell> GetMemorizedSpells(int actor, int BookType, int level);
// the action bar's spell lists (SpellbookBar.cpp): GetSpell's dict plus the sorting keys
struct BarSpell {
	GemRB::SpellInfo info;
	int BookType = 0, SpellIndex = 0, MemoCount = 0;
};
std::vector<BarSpell> GetUsableMemorizedSpells(int actor, int BookType);
std::vector<BarSpell> GetKnownSpells(int actor, int BookType);
std::vector<BarSpell> GetSpellinfoSpells(int actor, int BookType);
bool HasSpellinfoSpell(int pc, const ResRef& resRef);
void SetupSpellIcons(Window* window, int BookType, int Start = 0, int Offset = 0);
void SetupModalFeats(Window* window, int Offset = 0);
}

namespace GemRB {
std::vector<ResRef> GetSpelldata(int globalID, int type = 2047);
int GetSpelldataIndex(int globalID, const ResRef& spell, int type);
int CheckSpecialSpell(int globalID, const ResRef& spell);
// the spell's target type, or none for an actor without quick slots
std::optional<int> SetupQuickSpell(int globalID, int slot, int which, int type);
int PrepareSpontaneousCast(int globalID, const ResRef& spell, int type, int level, const ResRef& replacementSpell);
void SetupQuickSlot(int globalID, int qslotID, int actionIdx);
}

namespace GemRB {
struct MemorizedSpell {
	ResRef SpellResRef;
	int Flags = 0;
};
struct EffectInfo {
	ieDword Param1 = 0, Param2 = 0;
	ResRef Resource1, Resource2, Resource3;
	ResRef Spell1Icon, Spell2Icon, Spell3Icon;
};
ResRef GetKnownSpell(int globalID, int spellType, int level, int index);
int GetKnownSpellsCount(int globalID, int spellType, int level = -1);
MemorizedSpell GetMemorizedSpell(int globalID, int spellType, int level, int index);
int GetMemorizedSpellsCount(int globalID, int spellType, int level, bool castable);
bool MemorizeSpell(int globalID, int spellType, int level, int index, bool enabled = false);
bool UnmemorizeSpell(int globalID, int spellType, int level, int index, uint8_t onlyDepleted = 0);
bool RemoveSpell(int globalID, const ResRef& spellRef);
bool RemoveSpell(int globalID, int spellType, int level, int index);
void ApplyEffect(int globalID, const char* opcodeName, int param1, int param2, const ResRef& resref1 = ResRef(), const ResRef& resref2 = ResRef(), const ResRef& resref3 = ResRef(), const ResRef& source = ResRef(), ieWord timing = FX_DURATION_INSTANT_PERMANENT_AFTER_BONUSES);
int CountEffects(int globalID, const char* opcodeName, int param1, int param2, const ResRef& resref = ResRef(), const ResRef& sourceRef = ResRef());
void DispelEffect(int globalID, const char* effectName, int param2);
std::vector<EffectInfo> GetEffects(int globalID, const char* opcodeName);
ResRef GetSpellCastOn(int globalID);
}

namespace GUICommon {
bool CantUseSpellbookWindow(int pc, bool priest = false);
int GetGUISpellButtonCount();
void AdjustWindowVisibility(Window* window, int pc, bool additionalCheck);
}

namespace GUIMG {
void OpenMageSpellInfoWindow(const GemRB::SpellInfo& spell, const std::string& kind, int currentIndex = -1);
Window* ToggleSpellWindow(Control* btn);
Window* ToggleMageWindow(Control* btn);
Window* OpenMageWindow(Control* btn);
Window* ToggleSorcererWindow(Control* btn);
Window* OpenSorcererWindow(Control* btn);
void OpenSequencerWindow();
}

namespace GUIPR {
Window* TogglePriestWindow(Control* btn);
Window* OpenPriestWindow(Control* btn);
}

namespace GemRB {
// GUISAVE.cpp and GUILOAD.cpp: the saved-game bindings
Holder<Sprite2D> GetGamePreview();
std::vector<Holder<ie::SaveGame>> GetSaveGames();
int SaveGame(const Holder<ie::SaveGame>& save, const String& folder, int Version, Holder<Sprite2D> areaPic);
int SaveGame(int slot, int Version, Holder<Sprite2D> areaPic);
void DeleteSaveGame(const Holder<ie::SaveGame>& game);
bool CanSave();
void LoadGame(const Holder<ie::SaveGame>& save, int VersionOverride);
void EnterGame();
void QuitGame();
void HardEndPL();
}

namespace GUICommon {
void SetSaveDir();
}

namespace GUIOPTControls {
ieStrRef STR_OPT_CANCEL();
}

namespace GUILOAD {
void OnLoad();
void QuickLoadPressed();
}

namespace GUISAVE {
void OpenSaveWindow();
void QuickSavePressed();
}

namespace GUIOPTExtra {
void AddGemRBOptionsButton(Window* window, const Region& frame, int xOff, int yOff, const ResRef& sprite, int cycle = 0);
}

namespace GemRB {
// Start.cpp: the start screen's bindings
inline constexpr const char16_t* Version = u"0.9.5-git"; // VERSION_GEMRB of the GemRB this ports
void SetMasterScript(const ResRef& script, const ResRef& worldmap1, const ResRef& worldmap2 = ResRef());
void LoadMusicPL(const char* playlist, bool hardEnd = false);
// GemRB.Quit
void Quit();
}

namespace Start { // bg2's Start.py
void OnLoad();
}
namespace Start2 {
void OnLoad();
}
namespace StartOpt {
void OnLoad();
}
namespace LoadScreen {
void StartLoadScreen();
}
namespace QuitGame { // bg2's QuitGame.py
void OnLoad();
}
namespace DemoEnd {
void OnLoad();
}
namespace TextScreen {
void StartTextScreen();
}

namespace GUIOPT {
void OpenQuitMsgWindow();
void OpenVideoOptionsWindow();
void OpenAudioOptionsWindow();
void OpenGameplayOptionsWindow();
Window* ToggleOptionsWindow(Control* btn);
Window* OpenOptionsWindow(Control* btn);
}

namespace GUIRECCommon {
void OpenCustomizeWindow();
void OpenExportWindow();
void OpenBiographyWindow();
}

namespace GUIREC {
Window* ToggleRecordsWindow(Control* btn);
Window* OpenRecordsWindow(Control* btn);
}

namespace GUIContainer { // Container.py
void OpenContainerWindow();
void CloseContainerWindow();
}

namespace GUISTORE {
void OpenStoreWindow();
void CloseStoreWindow();
}

namespace GUIINV {
Window* OpenInventoryWindow(Control* btn);
Window* ToggleInventoryWindow(Control* btn);
}

namespace MenuWindow {
void SetupMenuWindowControls(Window* win, bool gears = false);
void UpdateMenuWindowControls();
void AIPress(int toggle = 1);
Button* InitOptionButton(Window* win, const char* index, bool hotKey = true);
void RestPress();
void OnLockViewPress();
}

namespace GUICommonWindows {
void PortraitButtonOnPress(Control* btn);
void PortraitButtonOnShiftPress(Control* btn);
void OpenInventoryWindowClick(Control* btn);
void SelectionChanged();
void CloseTopWindow();
bool HasSelectionChangeHandler();
void SetSelectionChangeHandler(std::function<void()> handler);
void RunSelectionChangeHandler();
void TopWindowClosed(Window* window);
using WindowLoaderFn = std::function<Window*(ScriptingId, const ScriptingGroup_t&, int)>;
using TopWinLoader = std::function<Window*(Control* btn)>;
Window* OpenWindowOnce(ScriptingId id, const ScriptingGroup_t& pack, int pos = WINDOW_CENTER);
Window* ToggleWindow(ScriptingId id, const ScriptingGroup_t& pack, int pos = WINDOW_CENTER);
// pos -1: DefaultWinPos
TopWinLoader CreateTopWinLoader(ScriptingId id, const char* pack, WindowLoaderFn loader, std::function<void(Window*)> initer = nullptr,
				 std::function<void(Window*)> selectionHandler = nullptr, bool pause = false, int pos = -1);
}

namespace CommonWindow {
void SetGameGUIHidden(bool hide);
bool IsGameGUIHidden();
void ToggleGUIHidden();
void PortraitPanePress();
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
void DeathWindow();
}

namespace Game {
// GUIScripts/<game>/Game.py: BG2's
void EnterGame();
void GameExpansion();
}

namespace GUIMOVIE {
void OnLoad();
}
namespace GUISONGS {
void OnLoad();
}

}

#endif
