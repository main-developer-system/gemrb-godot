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
#include "TableMgr.h"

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




// TODO: work out if this should go somewhere more central (such
// as GetActorByDialog), or if there's a less awful way to do this
// (we could cache the entries, for example)
static Actor* FindBanter(const Scriptable* target, const ResRef& dialog)
{
	AutoTable pdtable = core->gamedata->LoadTable("interdia");
	if (!pdtable) return nullptr;

	TableMgr::index_t col;
	if (core->GetGame()->Expansion == GAME_TOB) {
		col = pdtable->GetColumnIndex("25FILE");
	} else {
		col = pdtable->GetColumnIndex("FILE");
	}
	TableMgr::index_t row = pdtable->FindTableValue(col, dialog);
	return target->GetCurrentArea()->GetActorByScriptName(pdtable->GetRowName(row));
}

static Color DialogOptionTint(ieStrRef strRef, const std::unordered_set<ieStrRef>* spoken)
{
	if (spoken && spoken->count(strRef)) {
		return displaymsg->GetColor(GUIColors::TA_LB_SPOKEN);
	}
	return ColorWhite; // unchanged
}


void DialogHandler::DialogChooseInitial(Scriptable* target, Actor* tgta) const
{
	// increasing talkcount after top level condition was determined
	GameControl* gc = core->GetGameControl();
	if (tgta) {
		if (gc->GetDialogueFlags() & DF_TALKCOUNT) {
			gc->SetDialogueFlags(DF_TALKCOUNT, BitOp::NAND);
			tgta->TalkCount++;
		} else if (gc->GetDialogueFlags() & DF_INTERACT) {
			gc->SetDialogueFlags(DF_INTERACT, BitOp::NAND);
			tgta->InteractCount++;
		}
	}

	// does this belong here? we must clear actions somewhere before
	// we start executing them (otherwise queued actions interfere)
	// executing actions directly does not work, because dialog
	// needs to end before final actions are executed due to
	// actions making new dialogs!
	// should we just queue dialog actions in front instead?
	// iwd2 didn't clear actions at all, unlike other games (confirmed bg2, bg2ee)
	// ar6100 61izbela.bcs needs it skipped to reenable the area exit
	// a shallow check is not enough as demonstrated by the rowing fire elementals not starting their play
	bool payload = !core->HasFeature(GFFlags::RULES_3ED);
	if (payload && !(target->GetInternalFlag() & IF_NOINT)) {
		target->Stop();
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
