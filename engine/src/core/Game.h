// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Game: the clock and the game-wide state the scripts and movement read.
// Grows into the full Game (party, maps, journal, saving) in stage 9 and 11.
#pragma once

#include "ResRef.h"
#include "Variables.h"

#include <vector>

namespace ie {

// GemRB Game.h
enum class JournalSection : uint8_t {
	Main,
	Unsolved,
	Solved,
	User,
	UserBit
};

class Actor;
class Map;

// Game::ControlStatus bits
#define CS_PARTY_AI  1 // enable party AI
#define CS_HIDEGUI   2
#define CS_DIALOG    4

class Game {
public:
	ieDword GameTime = 0; // advanced once per game update (Game::AdvanceTime)
	ieDword Ticks = 0;    // Game::Ticks
	int CombatCounter = 0;
	ieDword ControlStatus = CS_PARTY_AI;
	int nextBored = 0;
	bool StateOverrideFlag = false;
	ieDword StateOverrideTime = 0;
	ieVarsMap locals; // GLOBAL variables
	ieVarsMap kaputz; // PST's KAPUTZ variables
	ieDword PartyGold = 0;  // read from the saved game in stage 11
	ieDword Reputation = 0; // x10, as GemRB keeps it
	ieDword timestopEnd = 0;
	bool HOFMode = false; // Heart of Fury (IWD), from the saved game in stage 11
	int MapIndex = -1;
	std::vector<ResRef> mastarea; // mastarea.2da: areas whose creatures run without the party
	// Game::MasterArea / SetMasterArea
	bool MasterArea(const ResRef& area) const
	{
		for (const auto& ma : mastarea) {
			if (ma == area) return true;
		}
		return false;
	}
	void SetMasterArea(const ResRef& area)
	{
		if (MasterArea(area)) return;
		mastarea.push_back(area);
	} // the area the party is in

	// Game::GetCurrentArea, RemainingTimestop, IsTimestopActive, GetTotalPartyLevel
	Map* GetCurrentArea() const { return GetMap(MapIndex); }
	int RemainingTimestop() const { int remaining = int(timestopEnd - GameTime); return remaining > 0 ? remaining : 0; }
	bool IsTimestopActive() const { return timestopEnd > GameTime; }
	int GetTotalPartyLevel(bool onlyAlive) const;

	std::vector<Actor*> PCs;  // the party, in join order
	std::vector<Actor*> NPCs; // global (non-party) actors the game keeps
	std::vector<Map*> Maps;   // loaded areas

	// Game::FindPC / FindNPC by script name, GetGlobalActorByGlobalID, GetActorByGlobalID
	Actor* FindPC(const ieVariable& scriptingName) const;
	Actor* FindPC(unsigned int partyID) const; // by party slot, 1 based (Actor::InParty)
	Actor* GetPC(size_t slot, bool onlyAlive) const;
	int GetPartySize(bool onlyAlive) const;
	std::vector<Actor*> selected;
	Actor* FindNPC(const ieVariable& scriptingName) const;
	Actor* GetGlobalActorByGlobalID(ieDword globalID) const;
	Actor* GetActorByGlobalID(ieDword globalID) const;
	int InParty(const Actor* pc) const;
	void AddMap(Map* map);
	// Game::UpdateScripts: one game tick for every loaded area, then the path scheduler sync
	void UpdateScripts();
	// Game::FindMap / GetMap: loaded areas by resref
	int FindMap(const ResRef& resRef) const;
	Map* GetMap(int index) const { return index >= 0 && size_t(index) < Maps.size() ? Maps[size_t(index)] : nullptr; }
	void RemoveMap(Map* map);
};

} // namespace ie
