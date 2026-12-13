// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Game: the clock and the game-wide state the scripts and movement read.
// Grows into the full Game (party, maps, journal, saving) in stage 9 and 11.
#pragma once

#include "Variables.h"

#include <vector>

namespace ie {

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
	void RemoveMap(Map* map);
};

} // namespace ie
