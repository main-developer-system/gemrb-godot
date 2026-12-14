// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DialogHandler.h"

#include "DisplayMessage.h"
#include "Game.h"
#include "GameData.h"
#include "Interface.h"
#include "Map.h"
#include "ScriptEngine.h"

#include "GameControl.h"
#include "script/GameScript.h"

namespace ie {

// FIXME: arbitrary guess value
#define DIALOG_MOVE_SPEED 75

DialogHandler::DialogHandler(void)
{
	// translate section values (journal, quests, solved, user)
	if (core->HasFeature(GFFlags::JOURNAL_HAS_SECTIONS)) {
		sectionMap = { JournalSection::UserBit, JournalSection::Unsolved, JournalSection::Solved, JournalSection::Main };
	}
}









// GUIEnhancements bit, see GE_DIM_SPOKEN_CHOICES in GUIDefines.py
static constexpr int GE_DIM_SPOKEN_CHOICES = 128;



Actor* DialogHandler::GetLocalActorByGlobalID(ieDword ID) const
{
	if (!ID) return nullptr;

	const Game* game = core->GetGame();
	if (!game) return nullptr;

	const Map* area = game->GetCurrentArea();
	if (!area) return nullptr;

	return area->GetActorByGlobalID(ID);
}

Scriptable* DialogHandler::GetTarget() const
{
	if (!targetID) return nullptr;

	const Game* game = core->GetGame();
	if (!game) return nullptr;

	Map* area = game->GetCurrentArea();
	if (!area) return nullptr;

	return area->GetScriptableByGlobalID(targetID);
}

Actor* DialogHandler::GetSpeaker() const
{
	return GetLocalActorByGlobalID(speakerID);
}

bool DialogHandler::IsSpeaker(const Scriptable* scr) const
{
	return speakerID == scr->GetGlobalID();
}

static ScriptID SetVar(const StringView& var, ScriptID& id, const Scriptable* scr)
{
	if (scr) {
		id = scr->GetGlobalID();
	} else {
		id = 0;
	}

	const Actor* actor = Scriptable::As<const Actor>(scr);
	if (actor) {
		core->GetDictionary().Set(var, actor->InParty);
	} else {
		core->GetDictionary().Set(var, 0);
	}
	return id;
}

ScriptID DialogHandler::SetSpeaker(const Scriptable* scr)
{
	return SetVar("DLG_SPEAKER", speakerID, scr);
}

bool DialogHandler::IsTarget(const Scriptable* scr) const
{
	return targetID == scr->GetGlobalID();
}

ScriptID DialogHandler::SetTarget(const Scriptable* scr)
{
	return SetVar("DLG_TARGET", targetID, scr);
}

}
