// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB GUIScripts/GUIMA.py and GUIMACommon.py: the area map, map notes and the world map,
// with the GemRB calls only they use (RevealArea, SetMapnote, CreateMovement, GetGameString,
// WorldMap_GetDestinationArea, Scrollable_Scroll) and GView.ReplaceSubview for the map controls.
#include "GUIScripts.h"
#include "GUIDefines.h"

#include "Button.h"
#include "DisplayMessage.h"
#include "Game.h"
#include "GameData.h"
#include "Interface.h"
#include "Label.h"
#include "Log.h"
#include "Map.h"
#include "MapControl.h"
#include "TextArea.h"
#include "Window.h"
#include "ViewInterfaces.h"
#include "WorldMap.h"
#include "WorldMapControl.h"

namespace ie::gs {

using namespace GUIClasses;

// GUIDefines.py
constexpr Control::value_t IE_GUI_MAP_VIEW_NOTES = 1;
constexpr Control::value_t IE_GUI_MAP_REVEAL_MAP = 3;
constexpr int STR_AREANAME = 1;
static constexpr Color ColorWhite { 255, 255, 255, 255 };
static constexpr Color ColorWhitish { 215, 215, 215, 255 };

static String ToString(int value)
{
	const std::string s = std::to_string(value);
	return String(s.begin(), s.end());
}

static ie::Game* GameOrThrow()
{
	ie::Game* game = core->GetGame();
	if (!game) throw std::runtime_error("No game loaded!");
	return game;
}

static Map* MapOrThrow()
{
	Map* map = GameOrThrow()->GetCurrentArea();
	if (!map) throw std::runtime_error("No current area!");
	return map;
}

namespace GemRB {

// GemRB_RevealArea
void RevealArea(int x, int y, int radius, int Value)
{
	MapOrThrow()->ExploreMapChunk(SearchmapPoint(Point(x, y)), radius, Value);
}

// GemRB_SetMapnote
void SetMapnote(int x, int y, ieWord color, String text)
{
	Map* map = MapOrThrow();
	const Point point(x, y);
	if (text.length() > 0) {
		std::array<ieDword, 5> garbage {};
		map->AddMapNote(point, MapNote(std::move(text), color, false, garbage));
	} else {
		map->RemoveMapNote(point);
	}
}

// GemRB_CreateMovement
void CreateMovement(const ResRef& area, const std::string& entrance, int direction)
{
	int everyone;
	if (core->HasFeature(GFFlags::TEAM_MOVEMENT)) {
		everyone = CT_WHOLE;
	} else {
		everyone = CT_GO_CLOSER;
	}
	MapOrThrow()->MoveToNewArea(area, ieVariable(entrance), (unsigned int) direction, everyone, nullptr);
}

// GemRB_GetGameString
std::string GetGameString(int Index)
{
	switch (Index & 0xf0) {
		case 0: //game strings
			const ie::Game* game = core->GetGame();
			if (!game) {
				return "";
			}
			switch (Index & 15) {
				case 0: // STR_LOADMOS
					return game->LoadMos.c_str();
				case 1: // STR_AREANAME
					return game->CurrentArea.c_str();
				case 2: // STR_TEXTSCREEN
					return game->TextScreen.c_str();
			}
	}
	throw std::runtime_error("GetGameString: bad index");
}

// GemRB_WorldMap_GetDestinationArea
std::optional<DestinationArea> GetDestinationArea(const WorldMapControl* wmc, bool eval)
{
	if (!wmc) throw std::runtime_error("GetDestinationArea: no world map control");
	//no area was pointed on
	if (!wmc->Area) {
		return std::nullopt;
	}
	WorldMap* wm = core->GetWorldMap();
	//the area the user clicked on
	DestinationArea dict;
	dict.Target = wmc->Area->AreaName;
	dict.Destination = wmc->Area->AreaName;

	if (wmc->Area->AreaName == core->GetGame()->CurrentArea) {
		dict.Distance = -1;
		return dict;
	}

	bool encounter;
	int distance;
	WMPAreaLink* wal = wm->GetEncounterLink(wmc->Area->AreaName, encounter);
	if (!wal) {
		dict.Distance = -1;
		return dict;
	}
	dict.Entrance = wal->DestEntryPoint.c_str();
	dict.Direction = int(wal->DirectionFlags);
	distance = wm->GetDistance(wmc->Area->AreaName);

	if (!eval) {
		dict.Distance = distance;
		return dict;
	}

	wm->ClearEncounterArea();

	// evaluate the area the user will fall on in a random encounter
	if (!encounter) {
		dict.Distance = distance;
		return dict;
	}

	if (wal->EncounterChance >= 100) {
		wal->EncounterChance -= 100;
	}

	// bounty encounter
	const WMPAreaEntry* linkdest = wm->GetEntry(wal->AreaIndex);
	ResRef tmpresref = linkdest->AreaResRef;
	if (core->GetGame()->RandomEncounter(tmpresref)) {
		displaymsg->DisplayConstantString(HCStrings::Ambush, GUIColors::XPCHANGE);
		dict.Destination = tmpresref;
		dict.Entrance = "";
		distance = wm->GetDistance(linkdest->AreaResRef) - (wal->DistanceScale * 4 / 2);
		wm->SetEncounterArea(tmpresref, wal);
	} else {
		// regular random encounter, find a valid encounter area
		int i = RAND(0, 4);

		for (int j = 0; j < 5; j++) {
			ResRef& area = wal->EncounterAreaResRef[(i + j) % 5];

			if (!area.IsEmpty() && area != core->GetGame()->CurrentArea) {
				displaymsg->DisplayConstantString(HCStrings::Ambush, GUIColors::XPCHANGE);
				dict.Destination = area;
				//drop player in the middle of the map
				dict.Entrance = "";
				dict.Direction = ADIRF_CENTER;
				//only count half the distance of the final link
				distance = wm->GetDistance(linkdest->AreaResRef) - (wal->DistanceScale * 4 / 2);
				wm->SetEncounterArea(area, wal);
				break;
			}
		}
	}

	dict.Distance = distance;
	return dict;
}

// GemRB_Scrollable_Scroll
void Scroll(View* view, int x, int y, bool relative)
{
	ie::Scrollable* scroller = dynamic_cast<ie::Scrollable*>(view);
	if (!scroller) throw std::runtime_error("Scroll: not scrollable");
	if (relative) {
		scroller->ScrollDelta(Point(x, y));
	} else {
		scroller->ScrollTo(Point(x, y));
	}
}

}

namespace GUIClasses {

// GWindow.ReplaceSubview: the old control goes, the new one takes its id and frame
template<class T>
static T* ReplaceSubview(Window* win, ScriptingId id, T* created)
{
	Control* old = GetControl(win, id);
	if (!old) throw std::runtime_error("ReplaceSubview: no control");
	const ScriptingId newID = old->GetScriptingRef()->Id & 0x00000000ffffffff;
	old->RemoveFromSuperview();
	delete old;
	RegisterScriptableControl(created, newID);
	const ViewScriptingRef* ref = created->GetScriptingRef();
	win->AddSubviewInFrontOfView(created, nullptr);
	RegisterScriptableControl(created, newID);
	if (ref) created->RemoveScriptingRef(ref);
	return created;
}

// GWindow.ReplaceSubview(id, IE_GUI_TEXTAREA, font)
TextArea* ReplaceWithTextArea(Window* win, ScriptingId id, const ResRef& font)
{
	const Control* old = GetControl(win, id);
	if (!old) throw std::runtime_error("ReplaceSubview: no control");
	return ReplaceSubview(win, id, new TextArea(old->Frame(), core->GetFont(font)));
}

// GemRB_CreateView with IE_GUI_MAP
MapControl* ReplaceWithMapControl(Window* win, ScriptingId id, Control* label)
{
	Region frame = GetFrame(GetControl(win, id));
	auto flags = core->gamedata->GetFactoryResourceAs<const AnimationFactory>("FLAG1", IE_BAM_CLASS_ID);
	MapControl* map = new MapControl(frame, std::move(flags));
	map->LinkedLabel = label;
	return ReplaceSubview(win, id, map);
}

// GemRB_CreateView with IE_GUI_WORLDMAP
WorldMapControl* ReplaceWithWorldMapControl(Window* win, ScriptingId id, const ResRef& fontname, const ResRef& anim, const Color* normal, const Color* selected, const Color* notvisited)
{
	Region frame = GetFrame(GetControl(win, id));
	auto font = core->GetFont(fontname);
	WorldMapControl* wmap;
	if (normal) {
		wmap = new WorldMapControl(frame, std::move(font), *normal, *selected, *notvisited);
	} else {
		wmap = new WorldMapControl(frame, std::move(font));
	}

	auto bam = core->gamedata->GetFactoryResourceAs<AnimationFactory>(anim, IE_BAM_CLASS_ID);
	if (bam) {
		wmap->areaIndicator = bam->GetFrame(0, 0);
	}
	return ReplaceSubview(win, id, wmap);
}

}

namespace GUIMA {

static Window* MapWindow = nullptr;
static WorldMapControl* WorldMapControl_ = nullptr;
static Control* NoteLabel = nullptr;

static Window* OpenMapWindowImpl();
static void OpenTravelWindowImpl(std::optional<int> Travel);
static void AddNoteWindow();
static void ChangeTooltip();

static void RevealMap()
{
	const int PosX = int(GemRB::GetVar("MapControlX"));
	const int PosY = int(GemRB::GetVar("MapControlY"));

	GemRB::RevealArea(PosX, PosY, 30, 1);
	GemRB::GamePause(0, 0);

	MapWindow->Close();
}

static bool HasMapNotes()
{
	return GameCheck::IsBG2OrEE() || GameCheck::IsIWD2() || GameCheck::IsPST();
}

static void MapN() { GemRB::Scroll(WorldMapControl_, 0, -10, true); }
static void MapNE() { GemRB::Scroll(WorldMapControl_, 10, -10, true); }
static void MapE() { GemRB::Scroll(WorldMapControl_, 10, 0, true); }
static void MapSE() { GemRB::Scroll(WorldMapControl_, 10, 10, true); }
static void MapS() { GemRB::Scroll(WorldMapControl_, 0, 10, true); }
static void MapSW() { GemRB::Scroll(WorldMapControl_, -10, 10, true); }
static void MapW() { GemRB::Scroll(WorldMapControl_, -10, 0, true); }
static void MapNW() { GemRB::Scroll(WorldMapControl_, -10, -10, true); }
static void MapC() { GemRB::Scroll(WorldMapControl_, 0, 0, false); }

static void InitMapWindow(Window* Window)
{
	MapWindow = Window;

	// World Map
	Button* button = GetControl<Button>(Window, 1);
	OnPress(button, [](Control*) { OpenTravelWindowImpl(std::nullopt); });

	Control* Label = GetControl(Window, 0x10000003);

	// Map Control
	MapControl* Map;
	if (Label) {
		SetText(Label, u"");
		Map = ReplaceWithMapControl(Window, 2, Label);
	} else {
		Map = ReplaceWithMapControl(Window, 2, nullptr);
	}

	SetAction(Map, [Window](Control*) { Window->Close(); }, Control::Click, GEM_MB_ACTION, 0, 2);

	// Hide or Show mapnotes
	if (HasMapNotes()) {
		button = GetControl<Button>(Window, 3);
		SetFlags(button, IE_GUI_BUTTON_CHECKBOX, BitOp::OR);
		SetVarAssoc(button, "ShowMapNotes", IE_GUI_MAP_VIEW_NOTES);

		SetVarAssoc(Map, "ShowMapNotes", IE_GUI_MAP_VIEW_NOTES);
		OnRightPress(Map, [](Control*) { AddNoteWindow(); });
		Map->SetValue(IE_GUI_MAP_VIEW_NOTES); // Control_SetStatus on a non-button
	}

	Focus(Map);
}

static void InitWorldMapWindow(Window* Window)
{
	SetFlags(Window, WF_ALPHA_CHANNEL, BitOp::NAND);

	if (GameCheck::IsBG2OrEE()) {
		WorldMapControl_ = ReplaceWithWorldMapControl(Window, 4, "floattxt", "WMDAG", nullptr, nullptr, nullptr);
	} else if (GameCheck::IsBG1()) {
		const Color cnormal { 0, 0, 0, 0xff };
		const Color cselected { 0xff, 0, 0, 0xff };
		const Color cnotvisited { 0x80, 0x80, 0xf0, 0xa0 };
		WorldMapControl_ = ReplaceWithWorldMapControl(Window, 4, "toolfont", "WMDAG", &cnormal, &cselected, &cnotvisited);
	} else {
		WorldMapControl_ = ReplaceWithWorldMapControl(Window, 4, "infofont", "WMDAG", nullptr, nullptr, nullptr);
	}

	OnPress(WorldMapControl_, [](Control*) { GUIMACommon::MoveToNewArea(); });
	SetAction(WorldMapControl_, [](Control*) { ChangeTooltip(); }, Control::HoverBegin);
	// center on current area
	MapC();

	auto dirButton = [Window](ScriptingId id, void (*fn)()) {
		Button* button = GetControl<Button>(Window, id);
		OnPress(button, [fn](Control*) { fn(); });
		button->SetActionInterval(200);
	};

	if (!GameCheck::IsIWD2()) {
		dirButton(1, MapN); //north
		dirButton(2, MapS); //south
	}

	if (GameCheck::IsBG2OrEE()) {
		dirButton(8, MapNW); //northwest
		dirButton(9, MapNE); //northeast
		dirButton(10, MapW); //west
		dirButton(11, MapC); //center
		dirButton(12, MapE); //east
		dirButton(13, MapSW); //southwest
		dirButton(14, MapSE); //southeast
	}

	// Done
	Button* button = GetControl<Button>(Window, 0);
	SetState(button, IE_GUI_BUTTON_ENABLED);
	OnPress(button, [](Control*) { OpenMapWindowImpl(); });
}

static GUICommonWindows::TopWinLoader& ToggleMapWindowLoader()
{
	static GUICommonWindows::TopWinLoader loader = GUICommonWindows::CreateTopWinLoader(2, "GUIMAP", GUICommonWindows::ToggleWindow, InitMapWindow);
	return loader;
}

static GUICommonWindows::TopWinLoader& OpenMapWindowLoader()
{
	static GUICommonWindows::TopWinLoader loader = GUICommonWindows::CreateTopWinLoader(2, "GUIMAP", GUICommonWindows::OpenWindowOnce, InitMapWindow);
	return loader;
}

static GUICommonWindows::TopWinLoader& OpenTravelMapWindowLoader()
{
	const ScriptingId WMWID = GameCheck::IsIWD2() ? 2 : 0;
	static GUICommonWindows::TopWinLoader loader = GUICommonWindows::CreateTopWinLoader(WMWID, "GUIWMAP", GUICommonWindows::OpenWindowOnce, InitWorldMapWindow);
	return loader;
}

static Window* OpenMapWindowImpl()
{
	return OpenMapWindowLoader()(nullptr);
}

Window* ToggleMapWindow(Control* btn)
{
	return ToggleMapWindowLoader()(btn);
}

Window* OpenMapWindow(Control* btn)
{
	return OpenMapWindowLoader()(btn);
}

static void OpenTravelWindowImpl(std::optional<int> Travel)
{
	Window* Window = OpenTravelMapWindowLoader()(nullptr);
	SetVarAssoc(WorldMapControl_, "Travel", Travel ? Control::value_t(*Travel) : Control::INVALID_VALUE);

	if (Travel) {
		SetState(GetControl<Button>(Window, 0), IE_GUI_BUTTON_DISABLED);
	}
}

void OpenTravelWindow(std::optional<int> Travel)
{
	OpenTravelWindowImpl(Travel);
}

WorldMapControl* GetWorldMapControl()
{
	return WorldMapControl_;
}

///////////////////////////////////////////////////
// for farsight effect
///////////////////////////////////////////////////
void ShowMap()
{
	Window* Window = OpenMapWindowImpl();

	// World Map
	SetState(GetControl<Button>(Window, 1), IE_GUI_BUTTON_LOCKED);

	Control* Map = GetControl(Window, 2);

	// Hide or Show mapnotes
	if (HasMapNotes()) {
		SetState(GetControl<Button>(Window, 3), IE_GUI_BUTTON_LOCKED);

		SetText(GetControl(Window, 0x10000003), u"");

		SetVarAssoc(Map, "ShowMapNotes", IE_GUI_MAP_REVEAL_MAP);
	}

	OnPress(Map, [](Control*) { RevealMap(); });

	Window->DisplayModal(Window::ModalShadow::Gray);
	GemRB::GamePause(0, 0);
}

static void AddNoteWindow()
{
	Control* Label = GetControl(MapWindow, 0x10000003);
	const String Text = Label->QueryText();

	Window* NoteWindow = GemRB::LoadWindow(5, "GUIMAP");
	SetFlags(NoteWindow, WF_ALPHA_CHANNEL, BitOp::OR);

	Control* Map = GetControl(MapWindow, 2);
	SetWindowAction(NoteWindow, [Map](Window*) { SetVarAssoc(Map, "ShowMapNotes", IE_GUI_MAP_VIEW_NOTES); }, Window::Closed);

	if (GameCheck::IsIWD2()) {
		//convert to multiline, destroy unwanted resources
		Control* old = GetControl(NoteWindow, 1);
		const Region frame = GetFrame(old);
		old->RemoveFromSuperview();
		delete old;
		TextArea* ta = CreateTextArea(NoteWindow, 1, frame, "NORMAL");
		NoteLabel = ta;
		SetFlags(ta, IE_GUI_TEXTAREA_EDITABLE, BitOp::OR);
		SetColor(ta, ColorWhitish, TA_COLOR_NORMAL);

		// center relative to map
		const Region mapframe = GetFrame(MapWindow);
		Region noteframe = GetFrame(NoteWindow);
		noteframe.x = mapframe.x + mapframe.w / 2 - noteframe.w / 2 - 60;
		noteframe.y = mapframe.y + mapframe.h / 2 - noteframe.h / 2;
		SetFrame(NoteWindow, noteframe);
	} else {
		NoteLabel = GetControl(NoteWindow, 1);
		SetBackground(NoteLabel, ResRef());
	}

	SetText(NoteLabel, Text);

	for (int i = 0; i < 8; ++i) {
		Button* flag = GetControl<Button>(NoteWindow, 4 + i);
		//the .chu is crappy, we have to reset the flags
		SetSprites(flag, "FLAG1", i, 0, 1, 2, 0);
		SetFlags(flag, IE_GUI_BUTTON_RADIOBUTTON, BitOp::SET);
		SetVarAssoc(flag, "Color", Control::value_t(i));
		OnPress(flag, [](Control*) { Focus(NoteLabel); });
	}

	auto SetMapNote = [NoteWindow](const String& text) {
		const int PosX = int(GemRB::GetVar("MapControlX"));
		const int PosY = int(GemRB::GetVar("MapControlY"));
		const ieWord Color = ieWord(GemRB::GetVar("Color"));
		GemRB::SetMapnote(PosX, PosY, Color, text);
		NoteWindow->Close();
	};

	//set
	Button* button = GetControl<Button>(NoteWindow, 0);
	OnPress(button, [SetMapNote](Control*) { SetMapNote(NoteLabel->QueryText()); });
	SetText(button, ieStrRef(11973));
	MakeDefault(button);

	//cancel
	button = GetControl<Button>(NoteWindow, 2);
	OnPress(button, [NoteWindow](Control*) { NoteWindow->Close(); });
	SetText(button, ieStrRef(13727));
	MakeEscape(button);

	//remove
	button = GetControl<Button>(NoteWindow, 3);
	OnPress(button, [SetMapNote](Control*) { SetMapNote(u""); });
	SetText(button, ieStrRef(13957));

	NoteWindow->DisplayModal(Window::ModalShadow::Gray);
	Focus(NoteLabel);
}

static void ChangeTooltip()
{
	String tt;
	const std::optional<GemRB::DestinationArea> area = GemRB::GetDestinationArea(WorldMapControl_, false);
	if (area && area->Distance >= 0) {
		const String travelStr = GemRB::GetString(ieStrRef(23084));
		if (!travelStr.empty()) {
			tt = travelStr + u": " + ToString(area->Distance);
		}
	}

	SetTooltip(WorldMapControl_, tt);
}

}

namespace GUIMACommon {

static std::string Lower(std::string s)
{
	for (auto& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
	return s;
}

void MoveToNewArea()
{
	const std::optional<GemRB::DestinationArea> travel = GemRB::GetDestinationArea(GUIMA::GetWorldMapControl(), !GameCheck::IsPST()); // no random encounters in pst, AFAIR
	if (!travel) {
		return;
	}

	const int hours = travel->Distance;
	GUICommonWindows::CloseTopWindow();
	if (View* pstwmap = GemRB::GetView("WIN_PSTWMAP")) {
		static_cast<Window*>(pstwmap)->Close();
		GemRB::GamePause(0, 0);
	}

	if (Lower(travel->Destination.c_str()) == Lower(GemRB::GetGameString(STR_AREANAME))) {
		return;
	} else if (hours == -1) {
		Log(LogLevel::Message, "GUIScript", "Invalid target {}", travel->Destination);
		return;
	}

	// pst drops you off in the center
	std::string entrance = travel->Entrance;
	if (entrance.empty()) {
		entrance = "FROMMAP";
	}
	GemRB::CreateMovement(travel->Destination, entrance, travel->Direction);

	if (hours == 0) {
		return;
	}

	// distance is stored in hours, but the action needs seconds
	GemRB::ExecuteString(std::format("AdvanceTime({})", hours * 300).c_str(), 1);

	// ~The journey took <DURATION>.~ but pst has it without the token
	if (GameCheck::IsPST()) {
		// GemRB.DisplayString can only deal with resrefs, so cheat until noticed
		const String unit = GemRB::GetString(ieStrRef(hours > 1 ? 19313 : 19312));
		Log(LogLevel::Message, "Actor", "{}{} {}", MBStringFromString(GemRB::GetString(ieStrRef(19261))), hours, MBStringFromString(unit));
	} else {
		String time;
		GemRB::SetToken("HOUR", ToString(hours));
		if (hours > 1) {
			time = GemRB::GetString(ieStrRef(10700));
		} else {
			time = GemRB::GetString(ieStrRef(10701));
		}
		GemRB::SetToken("DURATION", time);
		GemRB::DisplayString(ieStrRef(10689), ColorWhite);
	}
}

}
}
