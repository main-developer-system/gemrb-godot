// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Interface.cpp, the definitions listed in tools/interface/Game.txt
// (tools/port_interface_part.py).

#include "Interface.h"
#include "Interface.h"

#include "Actor.h"
#include "DisplayMessage.h"
#include "Game.h"
#include "GameData.h"
#include "Inventory.h"
#include "Item.h"
#include "GameControl.h"
#include "Spell.h"
#include "Projectile.h"
#include "EffectQueue.h"
#include "Map.h"
#include "ie_stats.h"
#include "Log.h"
#include "Tables.h"
#include "TlkFile.h"

#include <stdexcept>

namespace ie {

const std::unique_ptr<ProjectileServer>& Interface::GetProjectileServer() const noexcept
{
	return projServer;
}


bool Interface::IsFreezed() const
{
	return !update_scripts;
}

void Interface::SetCutSceneMode(bool active)
{
	GameControl* gc = GetGameControl();
	if (gc) {
		gc->SetCutSceneMode(active);
	}

	ToggleViewsVisible(!active, "HIDE_CUT");

	if (active) {
		GetGUIScriptEngine()->RunFunction("GUICommonWindows", "CloseTopWindow");
	} else {
		SetCutSceneRunner(nullptr);
	}
}

bool Interface::GSUpdate(bool update)
{
	if (update) {
		return timer.Update();
	} else {
		timer.Freeze();
		return false;
	}
}

void Interface::GameLoop()
{
	update_scripts = false;
	GameControl* gc = GetGameControl();
	if (gc) {
		update_scripts = !(gc->GetDialogueFlags() & DF_FREEZE_SCRIPTS);
	}

	bool do_update = GSUpdate(update_scripts);

	if (game) {
		if (gc && !game->selected.empty()) {
			gc->ChangeMap(GetFirstSelectedPC(true), false);
		}
		//in multi player (if we ever get to it), only the server must call this
		if (do_update) {
			// the game object will run the area scripts as well
			game->UpdateScripts();
		}
	}
}

void Interface::DisableGameControl(bool disable) const
{
	if (!gamectrl || InCutSceneMode()) return;
	gamectrl->SetFlags(View::IgnoreEvents, disable ? BitOp::OR : BitOp::NAND);
}

void Interface::AskAndExit()
{
	// if askExit is 1 then we are trying to quit a second time and should instantly do so
	ieDword askExit = gamedata->vars.Get("AskAndExit", 0);

	// GemRB stops a playing movie here: movies come with the video stage

	if (game && !askExit) {
		SetPause(PauseState::On);
		gamedata->vars.Set("AskAndExit", 1);

		GetGUIScriptEngine()->RunFunction("GUIOPT", "OpenQuitMsgWindow");
		Log(LogLevel::Message, "Info", "Press ctrl-c (or close the window) again to quit GemRB.\n");
	} else {
		QuitFlag |= QF_EXITGAME;
	}
}

bool Interface::InCutSceneMode(bool checkDialog) const
{
	const GameControl* gc = GetGameControl();
	if (!gc) return false;
	if (gc->GetScreenFlags().Test(ScreenFlags::Cutscene)) {
		return true;
	}
	if (checkDialog && gc->InDialog()) {
		return true;
	}
	return false;
}

// dealing with applying effects
void Interface::ApplySpell(const ResRef& spellRef, Actor* actor, Scriptable* caster, int level) const
{
	const Spell* spellBase = core->gamedata->GetSpell(spellRef);
	if (!spellBase) {
		return;
	}

	Spell spell(*spellBase);
	int header = spell.GetHeaderIndexFromLevel(level);

	auto block = spell.GetEffectBlock(caster, actor->Pos, header, level);
	ApplyEffectQueue(&block, actor, caster, actor->Pos);
}

void Interface::ApplySpellPoint(const ResRef& spellRef, Map* area, const Point& pos, Scriptable* caster, int level) const
{
	const Spell* spellBase = core->gamedata->GetSpell(spellRef);
	if (!spellBase) {
		return;
	}

	Spell spell(*spellBase);
	int header = spell.GetHeaderIndexFromLevel(level);
	auto pro = spell.GetProjectile(caster, header, level, pos);
	pro->SetCaster(caster->GetGlobalID(), level);
	area->AddProjectile(std::move(pro), caster->Pos, pos);
}

//-1 means the effect was reflected back to the caster
//0 means the effect was resisted and should be removed
//1 means the effect was applied
int Interface::ApplyEffect(std::unique_ptr<Effect> effect, Actor* actor, Scriptable* caster) const
{
	if (!effect) {
		return 0;
	}

	EffectQueue fxqueue;
	fxqueue.AddEffect(std::move(effect));
	int res = ApplyEffectQueue(&fxqueue, actor, caster);
	return res;
}

int Interface::ApplyEffectQueue(EffectQueue* fxqueue, Actor* actor, Scriptable* caster) const
{
	Point p(-1, -1); //the effect should have all its coordinates already set
	return ApplyEffectQueue(fxqueue, actor, caster, p);
}

int Interface::ApplyEffectQueue(EffectQueue* fxqueue, Actor* actor, Scriptable* caster, Point p) const
{
	int res = fxqueue->CheckImmunity(actor);
	if (res) {
		if (res == -1 && caster) {
			//bounced back at a nonliving caster
			if (caster->Type != ST_ACTOR) {
				return 0;
			}
			actor = (Actor*) caster;
		}
		fxqueue->SetOwner(caster);

		if (fxqueue->AddAllEffects(actor, p) == FX_NOT_APPLIED) {
			res = 0;
		}
	}
	return res;
}

PauseState Interface::TogglePause() const
{
	const GameControl* gc = GetGameControl();
	if (!gc) return PauseState::Off;
	PauseState pause = (PauseState) ((gc->GetDialogueFlags() & DF_FREEZE_SCRIPTS) == 0);
	if (SetPause(pause)) return pause;
	return (PauseState) ((gc->GetDialogueFlags() & DF_FREEZE_SCRIPTS) > 0);
}

bool Interface::SetPause(PauseState pause, int flags) const
{
	GameControl* gc = GetGameControl();

	//don't allow soft pause in cutscenes and dialog
	if (!(flags & PF_FORCED) && InCutSceneMode()) gc = nullptr;

	if (gc && ((bool) (gc->GetDialogueFlags() & DF_FREEZE_SCRIPTS) != (bool) pause)) { // already paused
		HCStrings strref;
		if (pause == PauseState::On) {
			strref = HCStrings::Paused;
			gc->SetDialogueFlags(DF_FREEZE_SCRIPTS, BitOp::OR);
		} else {
			strref = HCStrings::Unpaused;
			gc->SetDialogueFlags(DF_FREEZE_SCRIPTS, BitOp::NAND);
		}
		if (!(flags & PF_QUIET)) {
			if (pause == PauseState::On) gc->SetDisplayText(strref, 0); // time 0 = removed instantly on unpause (for pst)
			displaymsg->DisplayConstantString(strref, GUIColors::RED);
		}
		return true;
	}
	return false;
}

bool Interface::Autopause(AUTOPAUSE flag, Scriptable* target) const
{
	AUTOPAUSE autopause_flags = GetDictionary().GetAs<AUTOPAUSE>("Auto Pause State", AUTOPAUSE::UNUSABLE);

	if (!(autopause_flags & AUTOPAUSE(1 << ieDword(flag)))) {
		return false;
	}

	if (!SetPause(PauseState::On, PF_QUIET)) {
		return false;
	}

	displaymsg->DisplayConstantStringName(HCStrings(ieDword(HCStrings::ApUnusable) + ieDword(flag)), GUIColors::RED, target);

	ieDword centerOnAutoPause = GetDictionary().Get("Auto Pause Center", 0);

	if (centerOnAutoPause && target) {
		GameControl* gc = GetGameControl();
		gc->MoveViewportTo(target->Pos, true);
		Actor* tar = Scriptable::As<Actor>(target);
		if (tar && tar->GetStat(IE_EA) < EA_GOODCUTOFF) {
			core->GetGame()->SelectActor(tar, true, SELECT_REPLACE);
		}
	}
	return true;
}

}
