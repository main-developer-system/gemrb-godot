// SPDX-License-Identifier: GPL-2.0-or-later
#include "Game.h"

#include "Actor.h"
#include "Map.h"
#include "ie_stats.h"

#include <algorithm>

namespace ie {

Actor* Game::FindPC(const ieVariable& scriptingName) const
{
	for (auto pc : PCs) {
		if (pc->GetScriptName() == scriptingName) return pc;
	}
	return nullptr;
}

static bool IsAlive(const Actor* pc)
{
	return !(pc->GetStat(IE_STATE_ID) & STATE_DEAD);
}

// PCs is kept in party order, so the party slot is the index + 1
Actor* Game::FindPC(unsigned int partyID) const
{
	if (partyID == 0 || partyID > PCs.size()) return nullptr;
	return PCs[partyID - 1];
}

Actor* Game::GetPC(size_t slot, bool onlyAlive) const
{
	if (slot >= PCs.size()) {
		return nullptr;
	}
	if (onlyAlive) {
		for (const auto& pc : PCs) {
			if (!IsAlive(pc)) continue;
			if (!slot) return pc;
			--slot;
		}
		return nullptr;
	}
	return PCs[slot];
}

int Game::GetPartySize(bool onlyAlive) const
{
	if (onlyAlive) {
		int count = 0;
		for (const auto& pc : PCs) {
			if (IsAlive(pc)) count++;
		}
		return count;
	}
	return int(PCs.size());
}

Actor* Game::FindNPC(const ieVariable& scriptingName) const
{
	for (auto npc : NPCs) {
		if (npc->GetScriptName() == scriptingName) return npc;
	}
	return nullptr;
}

Actor* Game::GetGlobalActorByGlobalID(ieDword globalID) const
{
	for (auto pc : PCs) {
		if (pc->GetGlobalID() == globalID) return pc;
	}
	for (auto npc : NPCs) {
		if (npc->GetGlobalID() == globalID) return npc;
	}
	return nullptr;
}

Actor* Game::GetActorByGlobalID(ieDword globalID) const
{
	for (auto map : Maps) {
		if (Actor* actor = map->GetActorByGlobalID(globalID)) return actor;
	}
	return GetGlobalActorByGlobalID(globalID);
}

int Game::InParty(const Actor* pc) const
{
	for (size_t i = 0; i < PCs.size(); ++i) {
		if (PCs[i] == pc) return int(i);
	}
	return -1;
}

void Game::AddMap(Map* map)
{
	if (std::find(Maps.begin(), Maps.end(), map) == Maps.end()) Maps.push_back(map);
	// the viewer has one area at a time, and the party is in it
	MapIndex = int(Maps.size()) - 1;
}

int Game::GetTotalPartyLevel(bool onlyAlive) const
{
	int amount = 0;

	for (const auto& pc : PCs) {
		if (onlyAlive && pc->GetStat(IE_STATE_ID) & STATE_DEAD) {
			continue;
		}
		amount += pc->GetXPLevel(0);
	}

	return amount;
}

int Game::FindMap(const ResRef& resRef) const
{
	for (size_t i = 0; i < Maps.size(); ++i) {
		if (Maps[i]->areaName == resRef) return int(i);
	}
	return -1;
}

void Game::RemoveMap(Map* map)
{
	std::erase(Maps, map);
	MapIndex = Maps.empty() ? -1 : int(Maps.size()) - 1;
}

} // namespace ie
