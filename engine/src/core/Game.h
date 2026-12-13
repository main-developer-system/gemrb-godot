// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Game: the clock and the game-wide state the scripts and movement read.
// Grows into the full Game (party, maps, journal, saving) in stage 9 and 11.
#pragma once

#include "Variables.h"

namespace ie {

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
};

} // namespace ie
