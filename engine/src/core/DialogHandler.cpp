// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DialogHandler.h"

#include "Dialog.h"
#include "DialogMgr.h"
#include "DisplayMessage.h"
#include "Game.h"
#include "GameData.h"
#include "Interface.h"
#include "Map.h"
#include "ScriptEngine.h"
#include "TableMgr.h"

#include "GameControl.h"
#include "TextArea.h"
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

void DialogHandler::UpdateJournalForTransition(const Holder<DialogTransition> tr) const
{
	if (!tr || !(tr->Flags & IE_DLG_TR_JOURNAL)) return;

	int Section = 0;
	if (tr->Flags & IE_DLG_UNSOLVED) {
		Section |= 1; // quests
	}
	if (tr->Flags & IE_DLG_SOLVED) {
		Section |= 2; // completed
	}

	core->GetGame()->AddJournalEntry(tr->journalStrRef, sectionMap[Section], ieByte(tr->Flags >> 16));
}

//Try to start dialogue between two actors (one of them could be inanimate)
bool DialogHandler::InitDialog(Scriptable* spk, Scriptable* tgt, const ResRef& dialogRef, ieDword si)
{
	dlg = nullptr;

	if (dialogRef.IsEmpty() || IsStar(dialogRef)) {
		return false;
	}

	PluginHolder<DialogMgr> dm = GetImporter<DialogMgr>(IE_DLG_CLASS_ID);
	dm->Open(core->gamedata->GetResourceStream(dialogRef, IE_DLG_CLASS_ID));
	dlg = dm->GetDialog();

	if (!dlg) {
		Log(LogLevel::Error, "DialogHandler", "Cannot start dialog ({}): {} with {}", dialogRef, fmt::WideToChar { spk->GetName() }, fmt::WideToChar { tgt->GetName() });
		return false;
	}

	dlg->resRef = dialogRef; //this isn't handled by GetDialog???

	//target is here because it could be changed when a dialog runs onto
	//and external link, we need to find the new target (whose dialog was
	//linked to)
	Actor* oldTarget = GetLocalActorByGlobalID(targetID);
	SetSpeaker(spk);
	SetTarget(tgt);
	if (!originalTargetID) originalTargetID = targetID;
	if (tgt->Type == ST_ACTOR) {
		Actor* tar = (Actor*) tgt;
		// TODO: verify
		spk->objects.LastTalker = targetID;
		tar->objects.LastTalker = speakerID;
		tar->SetCircleSize();
	}
	if (oldTarget) oldTarget->SetCircleSize();

	GameControl* gc = core->GetGameControl();

	if (!gc)
		return false;

	// iwd2 ignores conditions when following external references and
	// also just goes directly for the referenced state
	// look at 41cmolb1 and 41cmolb2 for an example
	// Actually bg2 is the same, misca vs imoenj (freeing minsc)
	if (initialState == -1) {
		initialState = dlg->FindFirstState(tgt);
	} else {
		if (originalTargetID == targetID) {
			initialState = dlg->FindFirstState(tgt);
			if (initialState < 0) {
				initialState = si;
			}
		} else {
			initialState = si;
		}
	}
	if (initialState < 0) {
		Log(LogLevel::Debug, "DialogHandler", "Could not find a proper state");
		return false;
	}

	core->ToggleViewsEnabled(false, "NOT_DLG");
	prevViewPortLoc = gc->Viewport().origin;
	gc->MoveViewportTo(tgt->Pos, true, DIALOG_MOVE_SPEED);

	//there are 3 bits, if they are all unset, the dialog freezes scripts
	// NOTE: besides marking pause/not pause, they determine what happens if
	// hostile actions are taken against the speaker from a EA < GOODCUTOFF creature:
	//Bit 0: Enemy()
	//Bit 1: EscapeArea()
	//Bit 2: nothing (but since the action was hostile, it behaves similar to bit 0)
	unsigned int flags = DF_IN_DIALOG;
	if (!(dlg->Flags & 7)) {
		flags |= DF_FREEZE_SCRIPTS;
	}
	gc->SetDialogueFlags(flags, BitOp::OR);
	return true;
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

static int GetDialogOptions(const Holder<DialogState> ds, std::vector<SelectOption>& options, Scriptable* target, const std::unordered_set<ieStrRef>* spoken)
{
	int idx = 0;
	// first looking for a 'continue' opportunity, the order is descending (a la IE)
	for (int x = ds->transitionsCount - 1; x >= 0; x--) {
		if (ds->transitions[x]->Flags & IE_DLG_TR_TRIGGER) {
			if (ds->transitions[x]->condition && !ds->transitions[x]->condition->Evaluate(target)) {
				continue;
			}
		}

		idx++;
		if (ds->transitions[x]->textStrRef == ieStrRef::INVALID) {
			// dialogchoose should be set to x
			// it isn't important which END option was chosen, as it ends
			core->GetDictionary().Set("DialogOption", x);
			if (ds->transitions[x]->Flags & IE_DLG_TR_FINAL) {
				core->GetGameControl()->SetDialogueFlags(DF_OPENENDWINDOW, BitOp::OR);
				break;
			} else if (ds->transitions[x]->Flags & IE_DLG_TR_TRIGGER) {
				if (ds->transitions[x]->condition && !ds->transitions[x]->condition->Evaluate(target)) {
					continue;
				}
			}
			core->GetGameControl()->SetDialogueFlags(DF_OPENCONTINUEWINDOW, BitOp::OR);
			break;
		} else {
			ieStrRef strRef = ds->transitions[x]->textStrRef;
			options.emplace_back(x, core->GetString(strRef), DialogOptionTint(strRef, spoken));
		}
	}

	std::reverse(options.begin(), options.end());
	return idx;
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

const std::unordered_set<ieStrRef>* DialogHandler::SpokenChoices() const
{
	if (!(core->GetDictionary().Get("GUIEnhancements", 0) & GE_DIM_SPOKEN_CHOICES)) {
		return nullptr;
	}
	const auto it = spokenChoices.find(dlg->resRef);
	return it == spokenChoices.end() ? nullptr : &it->second;
}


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
