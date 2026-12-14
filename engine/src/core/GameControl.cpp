// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GameControl.h"

#include "ie_cursors.h"
#include "ie_stats.h"

#include "CharAnimations.h"
#include "DialogHandler.h"
#include "DisplayMessage.h"
#include "Game.h"
#include "GameData.h"
#include "GlobalTimer.h"
#include "Interface.h"
#include "KeyMap.h"
#include "Map.h"
#include "PathFinder.h"
#include "ScriptEngine.h"
#include "TileMap.h"

#include "EventMgr.h"
#include "script/GSUtils.h"
#include "Container.h"
#include "Door.h"
#include "InfoPoint.h"

#include <array>

namespace ie {

constexpr uint8_t FORMATIONSIZE = 10;
using formation_t = std::array<Point, FORMATIONSIZE>;


static const ResRef TestSpell = "SPWI207";

uint32_t GameControl::DebugFlags = 0;
uint8_t GameControl::DebugPropVal = 0;

static Actor* GetMainSelectedActor()
{
	auto actor = core->GetFirstSelectedPC(false);
	if (actor) return actor;
	return core->GetFirstSelectedActor();
}

//If one of the actors has tracking on, the gamecontrol needs to display
//arrow markers on the edges to point at detected monsters
//tracterID is the tracker actor's global ID
//distance is the detection distance
void GameControl::SetTracker(const Actor* actor, ieDword dist)
{
	trackerID = actor->GetGlobalID();
	distance = dist;
}

GameControl::GameControl(const Region& frame)
	: View(frame), viewport(Point { 0, 0 }, frame.size)
{
	this->AlwaysRun = core->GetDictionary().Get("Always Run", 0);

	ResetTargetMode();
	SetCursor(nullptr);

	int lookup = core->GetDictionary().Get("Center", 0);
	if (lookup) {
		screenFlags.Set(ScreenFlags::AlwaysCenter);
	}
	// the game always starts paused so nothing happens till we are ready
	dialoghandler = std::make_unique<DialogHandler>();

	EventMgr::EventCallback cb = METHOD_CALLBACK(&GameControl::OnGlobalMouseMove, this);
	eventMonitors[0] = EventMgr::RegisterEventMonitor(cb, Event::MouseMoveMask);
	EventMgr::EventCallback cb2 = METHOD_CALLBACK(&GameControl::DispatchEvent, this);
	eventMonitors[1] = EventMgr::RegisterEventMonitor(cb2, Event::KeyDownMask);
}

GameControl::~GameControl()
{
	for (unsigned long eventMonitor : eventMonitors) {
		EventMgr::UnRegisterEventMonitor(eventMonitor);
	}
}



GameControl::FormationPoints GameControl::GetFormationPoints(const Point& origin, const std::vector<Actor*>& actors,
							     float_t angle) const
{
	FormationPoints formation;
	for (size_t i = 0; i < actors.size(); ++i) {
		formation.emplace_back(GetFormationPoint(origin, i, angle, formation));
	}
	return formation;
}

void GameControl::DrawFormation(const std::vector<Actor*>& actors, const Point& formationPoint, float_t angle) const
{
	std::vector<Point> formationPoints = GetFormationPoints(formationPoint, actors, angle);
	for (size_t i = 0; i < actors.size(); ++i) {
		DrawTargetReticle(actors[i], formationPoints[i] - viewport.origin);
	}
}

void GameControl::ClearMouseState()
{
	isSelectionRect = false;
	isFormationRotation = false;

	SetCursor(nullptr);
}



bool GameControl::ShouldRun(const Actor* actor) const
{
	return CanRun(actor) && AlwaysRun;
}





// FIXME: some of this should happen during mouse events
void GameControl::OutlineInfoPoints() const
{
	const Game* game = core->GetGame();
	const Map* area = game->GetCurrentArea();

	for (const auto& infoPoint : area->TMap->GetInfoPoints()) {
		infoPoint->Highlight = false;

		if (infoPoint->VisibleTrap(0)) {
			if (overMe == infoPoint.get() && targetMode != TargetMode::None) {
				infoPoint->outlineColor = displaymsg->GetColor(GUIColors::HOVERTARGETABLE);
			} else {
				infoPoint->outlineColor = displaymsg->GetColor(GUIColors::TRAPCOLOR);
			}
			infoPoint->Highlight = true;
			continue;
		}
	}
}

// FIXME: some of this should happen during mouse events
void GameControl::OutlineDoors() const
{
	const Game* game = core->GetGame();
	const Map* area = game->GetCurrentArea();

	for (const auto& door : area->TMap->GetDoors()) {
		door->Highlight = false;
		if (door->Flags & DOOR_HIDDEN) {
			continue;
		}

		if (door->Flags & DOOR_SECRET) {
			if (door->Flags & DOOR_FOUND) {
				door->Highlight = true;
				door->outlineColor = displaymsg->GetColor(GUIColors::HIDDENDOOR);
			} else {
				continue;
			}
		}

		// traps always take precedence
		if (door->VisibleTrap(0)) {
			door->Highlight = true;
			door->outlineColor = displaymsg->GetColor(GUIColors::TRAPCOLOR);
			continue;
		}

		if (overMe != door.get()) continue;

		door->Highlight = true;
		if (targetMode != TargetMode::None) {
			if (door->Visible() && door->IsLocked()) {
				// only highlight targetable doors
				door->outlineColor = displaymsg->GetColor(GUIColors::HOVERTARGETABLE);
			}
		} else if (!(door->Flags & DOOR_SECRET)) {
			// mouse over, not in target mode, no secret door
			door->outlineColor = displaymsg->GetColor(GUIColors::HOVERDOOR);
		}
	}
}

// FIXME: some of this should happen during mouse events
void GameControl::OutlineContainers() const
{
	const Game* game = core->GetGame();
	const Map* area = game->GetCurrentArea();

	for (const auto& container : area->TMap->GetContainers()) {
		if (container->Flags & CONT_DISABLED) {
			continue;
		}

		if (overMe == container.get()) {
			container->Highlight = true;
			if (targetMode == TargetMode::None) {
				container->outlineColor = displaymsg->GetColor(GUIColors::HOVERCONTAINER);
			} else if (container->IsLocked()) {
				container->outlineColor = displaymsg->GetColor(GUIColors::HOVERTARGETABLE);
			}
		}

		// traps always take precedence
		if (container->VisibleTrap(0)) {
			container->Highlight = true;
			container->outlineColor = displaymsg->GetColor(GUIColors::TRAPCOLOR);
		}
	}
}


















bool GameControl::IsDisabledCursor() const
{
	bool isDisabled = View::IsDisabledCursor();
	if (lastCursor != IE_CURSOR_INVALID)
		isDisabled |= bool(lastCursor & IE_CURSOR_GRAY);

	return isDisabled;
}






Point GameControl::GameMousePos() const
{
	return viewport.origin + ConvertPointFromScreen(screenMousePos);
}




Region GameControl::Viewport() const
{
	return viewport;
}














// list of allowed area and exit combinations in pst that trigger worldmap travel
static const ResRefMap<std::vector<ResRef>> pstWMapExits {
	{ "ar0100", { "to0300", "to0200", "to0101" } },
	{ "ar0101", { "to0100" } },
	{ "ar0200", { "to0100", "to0301", "to0400" } },
	{ "ar0300", { "to0100", "to0301", "to0400" } },
	{ "ar0301", { "to0200", "to0300" } },
	{ "ar0400", { "to0200", "to0300" } },
	{ "ar0500", { "to0405", "to0600" } },
	{ "ar0600", { "to0500" } }
};

// pst: determine if we need to trigger worldmap travel, since it had it's own system
// eg. it doesn't use the searchmap for this in ar0500 when travelling globally
// has to be a plain travel region and on the whitelist
bool GameControl::ShouldTriggerWorldMap(const Actor* pc) const
{
	if (!core->HasFeature(GFFlags::TEAM_MOVEMENT)) return false;

	bool keyAreaVisited = CheckVariable(pc, "AR0500_Visited", "GLOBAL") == 1;
	if (!keyAreaVisited) return false;

	bool teamMoved = (pc->GetInternalFlag() & IF_USEEXIT) && overMe && overMe->Type == ST_TRAVEL;
	if (!teamMoved) return false;

	teamMoved = false;
	auto wmapExits = pstWMapExits.find(pc->GetCurrentArea()->GetScriptRef());
	if (wmapExits != pstWMapExits.end()) {
		for (const auto& exit : wmapExits->second) {
			if (exit == overMe->GetScriptName()) {
				teamMoved = true;
				break;
			}
		}
	}

	return teamMoved;
}




bool GameControl::OnMouseWheelScroll(const Point& delta)
{
	if (core->GetDictionary().Get("Zoom Lock", 0) == 1) {
		// touchpad two finger scrolling ends up here as well
		// redirect to panning like on middle-click, but make more intuitive
		Scroll({ delta.x, -delta.y });
		return true;
	}

	auto lastScale = GetScalePercent();
	// EEs have 27 zoom steps
	if (delta.y > 0 && zoomLevel > 1) {
		zoomLevel--;
	} else if (delta.y < 0 && zoomLevel < 27) {
		zoomLevel++;
	}

	ScaleViewport(lastScale);

	return true;
}

void GameControl::ScaleViewport(unsigned int lastScale)
{
	// reset to 100% first
	if (lastScale != 100) {
		viewport.Unscale(lastScale);
	}

	auto scale = GetScalePercent();
	if (scale == 100) {
		return;
	}

	viewport.Scale(scale);
}


void GameControl::ApplyKeyScrolling()
{
	// Use the scrollKeysActive flags to set the vector values.
	// This vector is then used in WillDraw to perform scrolling.
	vpVector.reset();
	auto keyScrollSpd = core->GetDictionary().Get("Keyboard Scroll Speed", 64);

	if (scrollKeysActive & SK_LEFT) {
		vpVector.x = -1 * keyScrollSpd;
	} else if (scrollKeysActive & SK_RIGHT) {
		vpVector.x = keyScrollSpd;
	}
	if (scrollKeysActive & SK_UP) {
		vpVector.y = -1 * keyScrollSpd;
	} else if (scrollKeysActive & SK_DOWN) {
		vpVector.y = keyScrollSpd;
	}
}

void GameControl::Scroll(const Point& amt)
{
	MoveViewportTo(viewport.origin + amt, false);
}

// only party members and familiars can start conversations from the GUI
static Actor* GetTalkInitiator()
{
	const Game* game = core->GetGame();
	Actor* source;
	if (core->HasFeature(GFFlags::PROTAGONIST_TALKS)) {
		source = game->GetPC(0, false); // protagonist
	} else {
		source = core->GetFirstSelectedPC(false);
		if (!source) {
			// check also for familiars
			for (auto& npc : game->selected) {
				if (npc->GetBase(IE_EA) == EA_FAMILIAR) {
					source = npc;
					break;
				}
			}
		}
	}
	return source;
}



void GameControl::ResetTargetMode()
{
	targetTypes = GA_NO_DEAD | GA_NO_HIDDEN | GA_NO_UNSCHEDULED;
	SetTargetMode(TargetMode::None);
}

void GameControl::UpdateTargetMode()
{
	SetTargetMode(targetMode);
}

Region GameControl::SelectionRect() const
{
	Point pos = GameMousePos();
	if (isSelectionRect) {
		return Region::RegionFromPoints(pos, gameClickPoint);
	}
	return Region(pos.x, pos.y, 1, 1);
}





void GameControl::FlagsChanged(unsigned int /*oldflags*/)
{
	if (Flags() & IgnoreEvents) {
		ClearMouseState();
		vpVector.reset();
		scrollKeysDown = scrollKeysActive = 0;
	}
}

bool GameControl::SetScreenFlags(ScreenFlags value, BitOp mode)
{
	auto bits = screenFlags.to_ulong();
	bool toggled = SetBits(bits, (unsigned long) (1 << UnderType(value)), mode);
	screenFlags = EnumBitset<ScreenFlags>(bits);
	return toggled;
}

void GameControl::SetDialogueFlags(unsigned int value, BitOp mode)
{
	SetBits(DialogueFlags, value, mode);
	SetFlags(IgnoreEvents, (DialogueFlags & DF_IN_DIALOG || screenFlags.Test(ScreenFlags::Cutscene)) ? BitOp::OR : BitOp::NAND);
}

Map* GameControl::CurrentArea() const
{
	const Game* game = core->GetGame();
	if (game) {
		return game->GetCurrentArea();
	}
	return nullptr;
}

Actor* GameControl::GetLastActor() const
{
	Actor* actor = nullptr;
	const Map* area = CurrentArea();
	if (area) {
		actor = area->GetActorByGlobalID(lastActorID);
	}
	return actor;
}


bool GameControl::IsOverLastActor(const Point& pos) const
{
	const Actor* lastActor = lastActorID != 0 ? GetLastActor() : nullptr;
	return lastActor && lastActor->IsOver(pos + viewport.origin);
}

Scriptable* GameControl::GetHoverObject() const
{
	Scriptable* const lastActor = lastActorID != 0 ? GetLastActor() : nullptr;
	return lastActor != nullptr ? lastActor : overMe;
}

//Set up an item use which needs targeting
//Slot is an inventory slot
//header is the used item extended header
//u is the user
//target type is a bunch of GetActor flags that alter valid targets
//cnt is the number of different targets (usually 1)
void GameControl::SetupItemUse(int slot, size_t header, int targettype, int cnt)
{
	spellName.Reset();
	spellOrItem = -1;
	spellSlot = slot;
	spellIndex = static_cast<int>(header);
	//item use also uses the casting icon, this might be changed in some custom game?
	SetTargetMode(TargetMode::Cast);
	targetTypes = targettype;
	spellCount = cnt;
}

//Set up spell casting which needs targeting
//type is the spell's type
//level is the caster level
//idx is the spell's number
//u is the caster
//target type is a bunch of GetActor flags that alter valid targets
//cnt is the number of different targets (usually 1)
void GameControl::SetupCasting(const ResRef& spellname, int type, int level, int idx, int targettype, int cnt)
{
	spellName = spellname;
	spellOrItem = type;
	spellSlot = level;
	spellIndex = idx;
	SetTargetMode(TargetMode::Cast);
	targetTypes = targettype;
	spellCount = cnt;
}

void GameControl::SetDisplayText(const String& text, unsigned int time)
{
	DisplayTextTime = time;
	DisplayText = text;
}


void GameControl::ToggleAlwaysRun()
{
	AlwaysRun = !AlwaysRun;
	core->GetDictionary().Set("Always Run", AlwaysRun);
}


void GameControl::SetScalePercent(unsigned int level, bool force)
{
	unsigned int oldScale = GetScalePercent();
	auto value = Clamp(level, 25u, 160u);
	zoomLevel = (value - 20) / 5;

	ScaleViewport(force ? oldScale : 100);
}

unsigned int GameControl::GetScalePercent() const
{
	return 20 + zoomLevel * 5;
}

Point GameControl::ConvertPointFromScreen(const Point& p) const
{
	auto scale = GetScalePercent();
	if (scale == 100) {
		return View::ConvertPointFromScreen(p);
	}

	auto offset = p;
	offset.x = (offset.x * scale) / 100;
	offset.y = (offset.y * scale) / 100;

	return offset;
}

}
