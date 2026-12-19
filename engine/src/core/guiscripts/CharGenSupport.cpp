// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// Shared by the character creation scripts: the GemRB.* bindings and GUIClasses.py methods
// only they use, and their helpers from GUICommon.py, Spellbook.py, CommonWindow.py and
// BGCommon.py.
#include "CharGen.h"

#include "Actor.h"
#include "Animation.h"
#include "Game.h"
#include "GameData.h"
#include "Interface.h"
#include "Inventory.h"
#include "Log.h"
#include "Map.h"
#include "SClassID.h"
#include "ScrollBar.h"
#include "Spellbook.h"
#include "TextArea.h"
#include "VFS.h"
#include "WindowManager.h"
#include "ie_stats.h"
#include "script/GSUtils.h"

#include <algorithm>
#include <format>
#include <stdexcept>
#include <strings.h>

namespace ie::gs {

using namespace GUIClasses;

AutoTable Cell::Load(const std::string& name, bool silent)
{
	AutoTable table = core->gamedata->LoadTable(ResRef(name), silent);
	if (!table && !silent) throw std::runtime_error("LoadTable: can't find " + name + ".2da");
	return table;
}

WindowRef& WindowRef::operator=(const Window* win)
{
	const ViewScriptingRef* ref = win ? win->GetScriptingRef() : nullptr;
	id = ref ? ref->Id : 0;
	pack = ref ? ref->ScriptingGroup() : ScriptingGroup_t();
	return *this;
}

Window* WindowRef::Get() const
{
	if (pack.IsEmpty()) return nullptr;
	Window* win = GetWindow(id, pack);
	return win && win->IsVisible() ? win : nullptr;
}

void WindowRef::Close() const
{
	if (Window* win = Get()) win->Close();
}

String ToText(long value)
{
	const std::string s = std::to_string(value);
	return String(s.begin(), s.end());
}

namespace GUIClasses {

void SetText(Control* ctrl, const std::string& cell)
{
	if (const auto number = Cell::Number(cell)) {
		SetText(ctrl, ieStrRef(*number));
	} else {
		SetText(ctrl, StringFromUtf8(cell));
	}
}

// GemRB_TextArea_Append
void Append(TextArea* ta, const String& text)
{
	if (!ta) throw std::runtime_error("Append: no TextArea");
	ta->AppendText(text);
}

// GemRB_CreateView with IE_GUI_SCROLLBAR, and GUIClasses.CreateScrollbarARGs
static ScrollBar* NewScrollBar(const Region& frame, const ResRef& wanted)
{
	std::array<int, ScrollBar::IMAGE_COUNT> frames { 0, 1, 2, 3, 4, 5 };
	if (GameCheck::IsBG2OrEE()) {
		frames = { 0, 1, 2, 3, 5, 4 };
	} else if (GameCheck::IsBG1()) {
		frames = { 0, 1, 2, 3, 6, 7 };
	}

	ResRef bam = wanted;
	if (bam.IsEmpty()) {
		static const std::map<std::string, const char*> DefaultScrollbars {
			{ "bg1", "GUIWSBR" }, { "bg2", "GUISCRCW" }, { "bgee", "GUISCRCW" }, { "bg2ee", "GUISCRCW" },
			{ "iwd", "GUISBR" }, { "how", "GUISBR" }, { "iwd2", "GBTNSCRL" }, { "pst", "CGSCRL1" }, { "demo", "scrlbar1" }
		};
		const auto it = DefaultScrollbars.find(core->config.GameType);
		bam = it == DefaultScrollbars.end() ? "scrlbar1" : it->second;
	}

	auto af = core->gamedata->GetFactoryResourceAs<const AnimationFactory>(bam, IE_BAM_CLASS_ID, true);
	if (!af) throw std::runtime_error(std::format("{} BAM not found!", bam.c_str()));
	Holder<Sprite2D> images[ScrollBar::IMAGE_COUNT];
	for (int i = 0; i < ScrollBar::IMAGE_COUNT; i++) {
		images[i] = af->GetFrameWithoutCycle(AnimationFactory::index_t(frames[i]));
	}

	return new ScrollBar(frame, images);
}

ScrollBar* CreateScrollBar(Window* win, ScriptingId id, const Region& frame, const ResRef& bam)
{
	if (!win) throw std::runtime_error("CreateScrollBar: no window");
	ScrollBar* sb = NewScrollBar(frame, bam);
	win->AddSubviewInFrontOfView(sb, nullptr);
	RegisterScriptableControl(sb, id);
	return sb;
}

void SetScrollVarAssoc(Control* sb, const char* varName, int val, int min, int max)
{
	SetVarAssoc(sb, varName, Control::value_t(val), Control::value_t(std::max(0, min)), Control::value_t(std::max(0, max)));
}

void DeleteControl(Window* win, ScriptingId id)
{
	Control* ctrl = GetControl(win, id);
	if (!ctrl) return;
	ctrl->RemoveFromSuperview();
	delete ctrl;
}

// GWindow.AliasControls / GetControlAlias: aliases scoped by the window's id
void AliasControls(Window* win, const std::map<std::string, ScriptingId>& map)
{
	const ScriptingId winID = win->GetScriptingRef()->Id;
	for (const auto& [alias, cid] : map) {
		if (Control* control = GetControl(win, cid)) {
			AddAlias(control, alias.c_str(), winID, true);
		} else {
			Log(LogLevel::Message, "GUIScript", "no control with id={}", cid);
		}
	}
}

Control* GetControlAlias(const Window* win, const std::string& alias)
{
	return GemRB::GetView<Control>(alias.c_str(), win->GetScriptingRef()->Id);
}

void SetOptions(TextArea* ta, const std::vector<String>& options)
{
	if (!ta) throw std::runtime_error("SetOptions: no TextArea");
	std::vector<SelectOption> list;
	for (size_t i = 0; i < options.size(); i++) {
		list.emplace_back(int(i), options[i]);
	}
	ta->SetSelectOptions(list, false);
}

static bool EndsWithNoCase(std::string_view s, std::string_view end)
{
	return s.length() >= end.length() && strncasecmp(s.data() + s.length() - end.length(), end.data(), end.length()) == 0;
}

// GemRB_TextArea_ListResources with Interface::GetResourceDirectory and ExtractPaths
std::vector<String> ListResources(TextArea* ta, int type, int flags)
{
	if (!ta) throw std::runtime_error("ListResources: no TextArea");
	const auto& config = core->config;
	std::string folder;
	std::string suffix; // of the name without its extension
	std::vector<std::string> extensions;
	bool dirs = false;
	switch (type) {
		case DIRECTORY_CHR_PORTRAITS:
			folder = config.GamePortraitsPath;
			extensions = { ".bmp", ".png" };
			suffix = "S";
			if (flags & 1) suffix = "M";
			if (flags & 2) suffix = "L";
			break;
		case DIRECTORY_CHR_SOUNDS:
			folder = config.GameSoundsPath;
			if (core->HasFeature(GFFlags::SOUNDFOLDERS)) {
				dirs = true;
			} else {
				extensions = { ".wav" };
				suffix = "A";
			}
			break;
		case DIRECTORY_CHR_EXPORTS:
			folder = config.GameCharactersPath;
			extensions = { ".chr" };
			break;
		case DIRECTORY_CHR_SCRIPTS:
			folder = config.GameScriptsPath;
			extensions = { ".bs", ".bcs" };
			break;
		default:
			throw std::runtime_error("ListResources: unknown resource directory type");
	}

	std::vector<String> strings;
	// the entries from both the game's folder and the user's
	std::vector<std::string> bases { config.GamePath };
	if (config.SavePath != config.GamePath) bases.push_back(config.SavePath);
	for (const std::string& base : bases) {
		DirectoryIterator dirIt(PathJoin(base, folder));
		for (; dirIt; ++dirIt) {
			const path_t& name = dirIt.GetName();
			if (name[0] == '.' || dirIt.IsDirectory() != dirs) continue;
			if (dirs) {
				strings.push_back(StringFromUtf8(name));
				continue;
			}
			if (std::none_of(extensions.begin(), extensions.end(), [&](const std::string& ext) { return EndsWithNoCase(name, ext); })) continue;
			std::string stem = name.substr(0, name.find_last_of('.'));
			if (!EndsWithNoCase(stem, suffix)) continue;
			if (type == DIRECTORY_CHR_SOUNDS) {
				if (stem.empty()) continue;
				stem.pop_back();
			}
			strings.push_back(StringFromUtf8(stem));
		}
	}

	std::sort(strings.begin(), strings.end());
	SetOptions(ta, strings);
	return strings;
}

}

// ---- Main.py ----
namespace Main {

void Init()
{
	// create a global scrollbar for the ScrollView to clone from
	if (GemRB::GetView<ScrollBar>("SBGLOB", 0)) return;
	ScrollBar* sb = NewScrollBar(Region(), ResRef());
	sb->AssignScriptingRef(0, "SBGLOB");
}

}

namespace GemRB {

static ie::Game* TheGame()
{
	ie::Game* game = core->GetGame();
	if (!game) throw std::runtime_error("No game loaded!");
	return game;
}

// GemRB_CreatePlayer
int CreatePlayer(const ResRef& creature, int PlayerSlot, bool import, int versionOverride)
{
	const int Slot = PlayerSlot & 0x7fff;
	ie::Game* game = TheGame();

	// overwriting original slot?
	if (PlayerSlot & 0x8000) {
		PlayerSlot = game->FindPlayer(Slot);
		if (PlayerSlot >= 0) {
			if (Map* map = game->GetCurrentArea()) {
				map->RemoveActor(game->GetPC(PlayerSlot, false));
			}
			game->DelPC(PlayerSlot, true);
		}
	} else if (game->FindPlayer(PlayerSlot) >= 0) {
		throw std::runtime_error("Slot is already filled!");
	}

	// just destroyed the previous actor, not going to create one
	if (creature.IsEmpty()) return 0;
	PlayerSlot = core->gamedata->LoadCreature(creature, Slot, import, CREVersion(versionOverride));
	if (PlayerSlot < 0) throw std::runtime_error("File not found!");
	return PlayerSlot;
}

String GetToken(const char* name)
{
	return core->GetToken(ieVariable(name));
}

void SetPlayerName(int globalID, const String& name, unsigned char which)
{
	Actor* actor = GetActor(globalID);
	actor->SetName(name, which);
	actor->SetMCFlag(MC_EXPORTABLE, BitOp::OR);
}

// GemRB_FillPlayerInfo
void FillPlayerInfo(int globalID, const ResRef& largePortrait, const ResRef& smallPortrait)
{
	Actor* actor = GetActor(globalID);
	actor->SetPortrait(largePortrait, 1);
	actor->SetPortrait(smallPortrait, 2);

	// set up animation ID
	switch (actor->UpdateAnimationID(false)) {
		case -1: throw std::runtime_error("avprefix table contains no entries.");
		case -2: throw std::runtime_error("Couldn't load avprefix table.");
		case -3: throw std::runtime_error("Couldn't load an avprefix subtable.");
		default: break;
	}

	actor->SetOver(false);
	actor->InitButtons(actor->GetActiveClass(), true); // force re-init of actor's action bar

	// what about multiplayer?
	if (globalID == 1 && core->HasFeature(GFFlags::HAS_DPLAYER)) {
		actor->SetScript("DPLAYER3", SCR_DEFAULT, false);
	}
}

ResRef GetPlayerPortraitRef(int partyID, int which)
{
	const Actor* actor = TheGame()->FindPC(partyID);
	if (!actor) throw std::runtime_error("GetPlayerPortrait: no such character");
	return which ? actor->SmallPortrait : actor->LargePortrait;
}

void SetPlayerSound(int globalID, const String& sound)
{
	GetActor(globalID)->SetSoundFolder(sound);
}

void SetPlayerString(int globalID, int slot, ieStrRef ref)
{
	GetActor(globalID)->StrRefs[Verbal(slot)] = ref;
}

ieStrRef CreateString(ieStrRef ref, const String& text)
{
	return core->UpdateString(ref, text);
}

int SaveCharacter(int globalID, const std::string& name)
{
	return core->WriteCharacter(name, GetActor(globalID));
}

void GameSetReputation(int reputation)
{
	TheGame()->SetReputation(ieDword(reputation));
}

bool GameSetExpansion(int value)
{
	ie::Game* game = TheGame();
	if (ieDword(value) <= game->Expansion) return false;
	game->SetExpansion(ieDword(value));
	return true;
}

void SetMemorizableSpellsCount(int globalID, int value, int type, int level)
{
	// the bonus increased value (with wisdom too) is handled by the core
	GetActor(globalID)->spellbook.SetMemorizableSpellsCount(value, ieSpellType(type), level, false);
}

String GetPlayerSound(int globalID, bool full)
{
	return GetActor(globalID)->GetSoundFolder(full, ResRef());
}

void SetPlayerScript(int globalID, const ResRef& script)
{
	// the class script is the custom slot for player scripts
	GetActor(globalID)->SetScript(script, SCR_CLASS, true);
}

void LeaveParty(int globalID, int initDialog)
{
	Actor* actor = GetActor(globalID);
	if (initDialog) {
		if (initDialog == 2) GameScript::SetLeavePartyDialogFile(actor, nullptr);
		if (actor->GetBase(IE_HITPOINTS) > 0) {
			actor->Stop();
			actor->AddAction("Dialogue([PC])");
		}
	}
	core->GetGame()->LeaveParty(actor, false);
}

void RemoveEffects(int globalID, const ResRef& spell)
{
	GetActor(globalID)->fxqueue.RemoveAllEffects(spell);
}

void ChargeSpells(int globalID)
{
	GetActor(globalID)->spellbook.ChargeAllSpells();
}

// GemRB_CreateItem
void CreateItem(int globalID, const ResRef& itemRef, int SlotID, int Charge0, int Charge1, int Charge2)
{
	Actor* actor = GetActor(globalID);
	if (SlotID == -1) {
		// This is already a slot ID we need later
		SlotID = actor->inventory.FindCandidateSlot(SLOT_INVENTORY, 0);
	} else {
		SlotID = core->QuerySlot(SlotID);
	}

	if (SlotID == -1) {
		// Create item on ground
		if (Map* map = actor->GetCurrentArea()) {
			CREItem* item = new CREItem();
			if (!CreateItemCore(item, itemRef, Charge0, Charge1, Charge2)) {
				delete item;
			} else {
				map->AddItemToLocation(actor->Pos, item);
			}
		}
	} else {
		// Note: this forcefully gets rid of any item currently
		// in the slot without properly unequipping it
		actor->inventory.SetSlotItemRes(itemRef, SlotID, Charge0, Charge1, Charge2);
		actor->inventory.EquipItem(SlotID);
		// EquipItem already called RefreshEffects
		actor->ReinitQuickSlots();
	}
}

}

// ---- GameCheck.py ----
namespace GameCheck {

bool IsBG1OrEE()
{
	return IsBG1() || IsBGEE();
}

bool UsesBG2GUI()
{
	return IsBG2OrEE() || IsBGEE() || IsBG2Demo();
}

// HasBGT and HasTutu: the marker files those mods leave
bool IsBGT(const char* mode)
{
	const bool converted = GemRB::HasResource("ar7200", IE_ARE_CLASS_ID, true) || GemRB::HasResource("fw0125", IE_ARE_CLASS_ID, true);
	if (!converted) return false;
	const std::string_view m = mode;
	const ieDword playMode = m == "bg1" ? 0 : (m == "soa" ? 1 : 2);
	return GemRB::GetVarOpt("PlayMode") == playMode;
}

bool HasCA()
{
	return GemRB::HasResource("tclute01", IE_ITM_CLASS_ID, true);
}

}

// ---- GUICommon.py ----
namespace GUICommon {

std::string GetClassRowNameByIndex(int index)
{
	CommonTables::Load();
	if (index < 0) return "";
	return CommonTables::Classes->GetRowName(Table2DA::index_t(index));
}

// GUICommon.Gain
static void Gain(int infostr, const std::string& ability)
{
	GemRB::SetToken("SPECIALABILITYNAME", GemRB::GetString(ieStrRef(std::strtol(ability.c_str(), nullptr, 10))));
	GemRB::DisplayString(ieStrRef(infostr), Color(255, 255, 255, 255)); // FIXME: what color should this really be
}

static void AddClassAbility(int pc, std::string ab)
{
	if (ab.empty() || ab == "****") return;

	// seems all SPINs act like GA_*
	if (ab.starts_with("SPIN")) {
		ab = "GA_" + ab;
	}

	// apply spell (AP_) or gain spell (GA_)
	if (ab.starts_with("AP_")) {
		GemRB::ApplySpell(pc, ResRef(ab.substr(3)));
	} else if (ab.starts_with("GA_")) {
		const ResRef spell(ab.substr(3));
		if (!GemRB::GetSpell(spell, true)) {
			// GemRB stops the whole script here, which leaves the player stuck on the last
			// step when the data lacks a class spell
			Log(LogLevel::Error, "AddClassAbilities", "Class spell {} is missing from the game data", spell);
			return;
		}
		Spellbook::LearnSpell(pc, spell, IE_SPELL_TYPE_INNATE, 0, 1, LS_MEMO);
	} else if (ab.starts_with("FS_")) {
		Gain(26320, ab.substr(3));
	} else if (ab.starts_with("FA_")) {
		Gain(10514, ab.substr(3));
	} else {
		Log(LogLevel::Error, "AddClassAbilities", "Unknown class ability (type): {}", ab);
	}
}

// Adds class/kit abilities
void AddClassAbilities(int pc, const std::string& table, int Level, int LevelDiff, int align)
{
	AutoTable TmpTable = Cell::Load(table);

	// gotta stay positive
	if (Level - LevelDiff < 0) return;

	int iMin = 0;
	int iMax = int(TmpTable->GetRowCount());
	if (align != -1) {
		// we're doing alignment additions: alignment is expected to be the row required
		iMin = align;
		iMax = align + 1;
	}

	// make sure we don't go out too far
	const int jMin = Level - LevelDiff;
	const int jMax = std::min(Level, int(TmpTable->GetColumnCount()));

	for (int i = iMin; i < iMax; i++) {
		// apply each spell from each new class
		for (int j = jMin; j < jMax; j++) {
			AddClassAbility(pc, Cell::Str(TmpTable, i, j));
		}
	}
}

// chargen version of AddClassAbilities
void ResolveClassAbilities(int pc, const std::string& ClassName)
{
	// apply class/kit abilities
	const auto IsMulti = IsMultiClassed(pc, true);
	const std::array<int, 3> Levels { GemRB::GetPlayerStat(pc, IE_LEVEL), GemRB::GetPlayerStat(pc, IE_LEVEL2), GemRB::GetPlayerStat(pc, IE_LEVEL3) };
	const int KitIndex = GetKitIndex(pc);
	auto add = [pc](const std::string& ABTable, int level) {
		if (ABTable != "*" && GemRB::HasResource(ResRef(ABTable), IE_2DA_CLASS_ID, true)) {
			AddClassAbilities(pc, ABTable, level, level);
		}
	};
	if (IsMulti[0] > 1) {
		// get the class abilites for each class
		for (int i = 0; i < IsMulti[0]; i++) {
			add(Cell::Str(CommonTables::ClassSkills, GetClassRowNameByClass(IsMulti[i + 1]), "ABILITIES"), Levels[i]);
		}
	} else if (KitIndex) {
		add(Cell::Str(CommonTables::KitList, std::to_string(KitIndex), "ABILITIES"), Levels[0]);
	} else {
		add(Cell::Str(CommonTables::ClassSkills, ClassName, "ABILITIES"), Levels[0]);
	}
}

void AddDefaultVoiceSet(TextArea* VoiceList, const std::vector<String>& Voices)
{
	if (!GameCheck::IsBG1() && !GameCheck::IsBG2OrEE()) return;
	std::vector<String> Options { u"default" };
	Options.insert(Options.end(), Voices.begin(), Voices.end());
	SetOptions(VoiceList, Options);
}

std::string OverrideDefaultVoiceSet(int Gender, const std::string& CharSound)
{
	// handle "default" gendered voice
	if (CharSound != "default" || GemRB::HasResource("defaulta", IE_WAV_CLASS_ID)) return CharSound;
	if (Gender != 1 && Gender != 2) return "";
	if (GameCheck::IsBG1()) return Gender == 1 ? "mainm" : "mainf";
	if (GameCheck::IsBG2OrEE()) return Gender == 1 ? "male005" : "female4";
	return CharSound;
}

}

// ---- BGCommon.py ----
namespace BGCommon {

void SetReputation()
{
	const int MyChar = int(GemRB::GetVar("Slot"));

	// If Rep > 0 then MyChar is an imported character with a saved reputation,
	// in which case the reputation shouldn't be overwritten (bg1, but not bg2).
	int Rep = GemRB::GetPlayerStat(MyChar, IE_REPUTATION);
	if (Rep <= 0 || !GameCheck::IsBG1()) {
		// use the alignment to apply starting reputation
		const long Alignment = GemRB::GetPlayerStat(MyChar, IE_ALIGNMENT);
		const auto row = CommonTables::Aligns->FindTableValue(3, Alignment);
		Rep = int(Cell::Int(Cell::Load("repstart"), row, 0)) * 10;
		GemRB::SetPlayerStat(MyChar, IE_REPUTATION, Rep);
	}

	// set the party rep if this is the main char
	if (MyChar == 1) {
		GemRB::GameSetReputation(Rep);
	}
}

}

// ---- CommonWindow.py ----
namespace CommonWindow {

void AddScrollbarProxy(Window* win, ScrollBar* sbar, const View* leftctl)
{
	static ScriptingId proxyID = 5000; // GUISTORE's copy counts from 1000
	Region frame = GetFrame(sbar);
	const Region ctlFrame = GetFrame(leftctl);
	frame.w = frame.x - ctlFrame.x;
	frame.x = ctlFrame.x;

	View* scrollview = new View(frame);
	scrollview->AssignScriptingRef(proxyID++, "VIEW");
	win->AddSubviewInFrontOfView(scrollview, GetControl(win, 99)); // just something behind all the buttons and labels
	scrollview->SetEventProxy(sbar);
}

}

// ---- Spellbook.py ----
namespace Spellbook {

String GetKnownSpellsDescription(int actor, int BookType)
{
	std::vector<BarSpell> spells = GetKnownSpells(actor, BookType);
	// reverse spells order grouped by SpellLevel
	std::reverse(spells.begin(), spells.end());
	std::stable_sort(spells.begin(), spells.end(), [](const BarSpell& a, const BarSpell& b) { return a.info.SpellLevel < b.info.SpellLevel; });
	String info;
	for (const BarSpell& spell : spells) {
		info += GemRB::GetString(spell.info.SpellName) + u"\n";
	}
	return info;
}

static bool IsHidden(const AutoTable& HideSpellTable, const std::string& name)
{
	return HideSpellTable && Cell::Int(HideSpellTable, name, "IS_HIDDEN") != 0;
}

static int AlignmentUsability(long Alignment)
{
	const auto v = CommonTables::Aligns->FindTableValue(3, Alignment);
	return int(Cell::Int(CommonTables::Aligns, v, 5));
}

std::vector<LearnableSpell> GetMageSpells(int Kit, int Alignment, int Level)
{
	std::vector<LearnableSpell> MageSpells;
	if (GameCheck::IsIWD2()) {
		RunPending("Spellbook", "GetIWD2Spells");
		return MageSpells;
	}
	const int Usability = Kit | AlignmentUsability(Alignment);

	// bg2 didn't use spells.2da for this, even missing 8th and 9th level columns
	// and then bgee added a table to unhardcode it instead of just fixing the data
	AutoTable HideSpellTable = Cell::Load("hidespl", true);
	long SpellCount = Cell::Int(Cell::Load("spells"), "MAGE", std::to_string(Level));
	if (HideSpellTable) {
		SpellCount = 99; // max for a two-char string
	}
	for (long i = 0; i < SpellCount; i++) {
		const std::string SpellName = std::format("SPWI{}{:02}", Level, i + 1);
		if (IsHidden(HideSpellTable, SpellName)) continue;
		const auto ms = GemRB::GetSpell(ResRef(SpellName), true);
		if (!ms) continue;

		int SpellType = 1;
		if (Usability & ms->SpellExclusion) {
			SpellType = 0;
		} else if (Kit & (1 << (ms->SpellSchool + 5))) { // of matching specialist school
			SpellType = 2;
		} else if (Kit == 0x8000 && (0x4000 & ms->SpellExclusion)) {
			// Wild mage spells are of normal schools, so we have to find them
			// separately. Generalists can learn any spell but the wild ones, so
			// we check if the mage is wild and if a generalist wouldn't be able
			// to learn the spell.
			SpellType = 2;
		}
		MageSpells.push_back({ ResRef(SpellName), SpellType });
	}
	return MageSpells;
}

std::vector<LearnableSpell> GetKnownPriestSpells(int pc, int level, int bookType)
{
	// GetKnownSpellsLevel, each spell once
	std::vector<LearnableSpell> out;
	const int count = GemRB::GetKnownSpellsCount(pc, bookType, level);
	for (int i = 0; i < count; i++) {
		const ResRef ref = GemRB::GetKnownSpell(pc, bookType, level, i);
		if (std::none_of(out.begin(), out.end(), [&](const LearnableSpell& s) { return s.ref == ref; })) {
			out.push_back({ ref, 0 });
		}
	}
	return out;
}

std::vector<ResRef> GetLearnablePriestSpells(int Class, int Alignment, int Level)
{
	std::vector<ResRef> Learnable;
	// usability is the bitset we look for
	const int Usability = AlignmentUsability(Alignment);

	AutoTable HideSpellTable = Cell::Load("hidespl", true); // see comment in GetMageSpells
	long SpellCount = Cell::Int(Cell::Load("spells"), "PRIEST", std::to_string(Level));
	if (HideSpellTable) {
		SpellCount = 99; // max for a two-char string
	}
	for (long i = 0; i < SpellCount; i++) {
		const std::string SpellName = std::format("SPPR{}{:02}", Level, i + 1);
		if (IsHidden(HideSpellTable, SpellName)) continue;
		const auto ms = GemRB::GetSpell(ResRef(SpellName), true);
		if (!ms) continue;
		if (Class & ms->SpellDivine) continue;
		if (Usability & ms->SpellExclusion) continue;
		Learnable.emplace_back(SpellName);
	}
	return Learnable;
}

// there is no separate druid spell table in the originals
// however Tweaks Anthology adds it for all other games and EE does the same
// so we can't just change the value in the tables and be done with it
std::string GetPriestSpellTable(const std::string& tablename)
{
	if (GameCheck::IsIWD2()) return tablename; // no need for this folly
	if (tablename == "MXSPLDRU" && !GemRB::HasResource(ResRef(tablename), IE_2DA_CLASS_ID)) {
		return "MXSPLPRS";
	}
	return tablename;
}

// sets up spell slots for all spell levels available to passed character level
// returns total count of slots set
int SetupSpellLevels(int pc, const std::string& TableName, int Type, int Level)
{
	// don't die on a missing reference
	const std::string tmp = GetPriestSpellTable(TableName);
	if (tmp != TableName) return SetupSpellLevels(pc, tmp, Type, Level);

	AutoTable Table = Cell::Load(TableName);
	int count = 0;
	for (int i = 0; i < int(Table->GetColumnCount()); i++) {
		// do a string lookup since some tables don't have entries for all levels
		int value = int(Cell::Int(Table, std::to_string(Level), std::to_string(i + 1)));
		// specialist mages get an extra spell if they already know that level
		// same for sorcerer kits in the ees
		// FIXME: get a general routine to find specialists
		const bool school = GemRB::GetVar("MAGESCHOOL") != 0 || IsSorcererKit(pc);
		if (Type == IE_SPELL_TYPE_WIZARD && school && value > 0) {
			value += 1;
		}
		GemRB::SetMemorizableSpellsCount(pc, value, Type, i);
		count += value;
	}
	return count;
}

// Learns all the priest spells through the given spell level.
// Mask distinguishes clerical and druidic spells.
void LearnPriestSpells(int pc, int level, int mask)
{
	// make sure we don't have too high a level
	level = std::min(7, level);

	// go through each level
	const int alignment = GemRB::GetPlayerStat(pc, IE_ALIGNMENT);
	for (int i = 0; i < level; i++) {
		for (const ResRef& spell : GetLearnablePriestSpells(mask, alignment, i + 1)) {
			// if the spell isn't learned, learn it
			if (HasSpell(pc, IE_SPELL_TYPE_PRIEST, i, spell) < 0) {
				GemRB::LearnSpell(pc, spell);
			}
		}
	}
}

// Removes all known spells of a given type between two spell levels.
// If noslots is true, all memorization counts are set to 0.
// Kit is used to identify the priest spell mask of the spells to be removed;
// this is only used when removing spells in a dualclass.
int RemoveKnownSpells(int pc, int spelltype, int level1, int level2, bool noslots, int kit)
{
	// choose the correct limit based upon class type
	int limit;
	int originalkit = 0;
	if (spelltype == IE_SPELL_TYPE_WIZARD || GameCheck::IsIWD2()) {
		limit = 9;
	} else if (spelltype == IE_SPELL_TYPE_PRIEST) {
		limit = 7;

		// make sure that we get the original kit, if we have one
		if (kit) {
			const int kitIndex = GUICommon::GetKitIndex(pc);
			const int cls = kitIndex ? int(Cell::Int(CommonTables::KitList, kitIndex, 7)) : GemRB::GetPlayerStat(pc, IE_CLASS);
			const std::string name = GUICommon::GetClassRowNameByClass(cls);

			// this is is specifically for dual-classes and will not work to remove only one
			// spell type from a ranger/cleric multi-class
			const std::string druidTable = Cell::Str(CommonTables::ClassSkills, name, "DRUIDSPELL");
			const std::string clericTable = Cell::Str(CommonTables::ClassSkills, name, "CLERICSPELL");
			if (druidTable != "*") {
				originalkit = GetClassFlag(druidTable);
			} else if (clericTable != "*") {
				originalkit = GetClassFlag(clericTable);
			}
			// originalkit now holds the druid/cleric spell class mask

			// don't know how this would happen, but better to be safe
			if (originalkit == kit) originalkit = 0;
		}
	} else if (spelltype == IE_SPELL_TYPE_INNATE) {
		limit = 1;
	} else { // can't do anything if an improper spell type is sent
		return 0;
	}
	if (GameCheck::IsIWD2()) kit = 0; // just skip the dualclass logic

	// make sure we're within parameters
	if (level1 < 1 || level2 > limit || level1 > level2) return 0;

	// remove all spells for each level
	for (int level = level1 - 1; level < level2; level++) {
		// we need the count because we remove each spell in reverse order
		const int count = GemRB::GetKnownSpellsCount(pc, spelltype, level);
		for (int spell = count - 1; spell >= 0; spell--) {
			// see if we need to check for kit
			if (spelltype == IE_SPELL_TYPE_PRIEST && kit) {
				const auto ref = GemRB::GetSpell(GemRB::GetKnownSpell(pc, spelltype, level, spell), true);
				// we have to look at the originalkit as well specifically for ranger/cleric dual-classes
				// we wouldn't want to remove all cleric spells and druid spells if we lost our cleric class
				// only the cleric ones
				if (ref && ((kit & ref->SpellDivine) || (originalkit && !(originalkit & ref->SpellDivine)))) continue;
			}
			GemRB::RemoveSpell(pc, spelltype, level, spell);
		}

		// remove memorization counts if desired
		if (noslots) {
			GemRB::SetMemorizableSpellsCount(pc, 0, spelltype, level);
		}
	}
	return 1;
}

// learning/memorization wrapper for when you want to give more than 1 instance
// learn a spell if we don't know it yet, otherwise just increase the memo count
void LearnSpell(int pc, const ResRef& spellref, int booktype, int level, int count, int flags)
{
	int SpellIndex = HasSpell(pc, booktype, level, spellref);
	if (SpellIndex < 0) {
		const int ret = GemRB::LearnSpell(pc, spellref, flags, booktype);
		SpellIndex = HasSpell(pc, booktype, level, spellref);
		// the core answers LSR_INVALID for a level 0 spell it has just learned (the demo's
		// thief snare, SPCL412); GemRB stops there, so only a spell not in the book counts
		if (ret != LSR_OK && ret != LSR_KNOWN && SpellIndex < 0) {
			throw std::runtime_error(std::format("Failed ({}) learning spell: {}", ret, spellref.c_str()));
		}
		count -= 1;
	}

	if (count <= 0) return;
	if (SpellIndex == -1) {
		// should never happen
		throw std::runtime_error(std::format("LearnSpell: Severe spellbook problems: {}", spellref.c_str()));
	}
	for (int j = 0; j < count; j++) {
		GemRB::MemorizeSpell(pc, booktype, level, SpellIndex, flags & LS_MEMO);
	}
}

int GetClassFlag(const std::string& tableName)
{
	if (tableName == "MXSPLPRS" || tableName == "MXSPLPAL") return 0x4000;
	if (tableName == "MXSPLDRU" || tableName == "MXSPLRAN" || tableName == "MXSPLSHM") return 0x8000;
	return 0;
}

// bg2 had splsrckn, iwd2 also splbrdkn, ees added splshmkn, but all the others lacked the tables
// we provide a shared splwizkn.2da and splbrdkn.2da
std::string GetSpellLearningTable(const std::string& tableName)
{
	if (tableName == "MXSPLSOR" || tableName == "MXSPLSRC") return "SPLSRCKN";
	if (tableName == "MXSPLBRD") return "SPLBRDKN";
	if (tableName == "MXSPLSHM") return "SPLSHMKN";
	// ... which is also important for mages during chargen and then never again
	if (tableName == "MXSPLWIZ") return "SPLWIZKN";
	if (tableName != "MXSPLCLR" && tableName != "MXSPLDRD" && tableName != "MXSPLDRU" && tableName != "MXSPLPRS") {
		Log(LogLevel::Message, "GUIScript", "GetSpellLearningTable: unhandled spell learning type encountered, falling back to memo table: {}", tableName);
	}
	return tableName;
}

bool IsSorcererKit(int pc)
{
	if (!GameCheck::IsAnyEE()) return false;
	return GUICommon::GetClassRowName(pc) == "SORCERER" && GUICommon::GetKitIndex(pc);
}

}

}
