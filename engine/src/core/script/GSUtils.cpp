// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Port of GemRB core/GameScript/GSUtils.cpp, made by tools/port_script_unit.py; the
// definitions that need classes not ported yet are in deferred/GSUtils.cpp.txt.
#include "GSUtils.h"

#include "ScriptUnported.h"

#include "../Actor.h"
#include "../Container.h"
#include "../Door.h"
#include "../InfoPoint.h"
#include "../Game.h"
#include "../GameData.h"
#include "../Geometry.h"
#include "../Interface.h"
#include "../Map.h"
#include "../SClassID.h"
#include "../Tables.h"
#include "../TileMap.h"
#include "../ie_stats.h"

#include <cstdio>

namespace ie {

Gem_Polygon** polygons;

int GetReaction(const Actor* target, const Scriptable* Sender)
{
	int reaction = 10;

	auto repModTable = core->gamedata->LoadTable("rmodrep", true);
	if (repModTable) {
		int rep;
		if (target->GetStat(IE_EA) == EA_PC) {
			rep = core->GetGame()->Reputation / 10 - 1;
		} else {
			rep = target->GetStat(IE_REPUTATION) / 10 - 1;
		}
		rep = Clamp<int>(rep, 0, repModTable->GetColumnCount() - 1);
		reaction += repModTable->QueryFieldSigned<int>(0, rep);
	}

	auto chrModTable = core->gamedata->LoadTable("rmodchr", true);
	if (chrModTable) {
		int chr = Clamp<int>(0, target->GetStat(IE_CHR) - 1, 24);
		reaction += chrModTable->QueryFieldSigned<int>(0, chr);
	}

	// add -4 penalty when dealing with racial enemies
	const Actor* scr = Scriptable::As<Actor>(Sender);
	if (scr && core->HasFeature(GFFlags::RULES_3ED) && target->GetRangerLevel()) {
		reaction -= target->GetRacialEnemyBonus(scr);
	}

	return reaction;
}

ieWordSigned GetHappiness(const Scriptable* Sender, int reputation)
{
	const Actor* ab = Scriptable::As<Actor>(Sender);
	if (!ab) {
		return 0;
	}

	int alignment = ab->GetStat(IE_ALIGNMENT) & AL_GE_MASK; //good / evil
	// handle unset alignment
	if (!alignment) {
		alignment = AL_GE_NEUTRAL;
	}
	reputation = Clamp(reputation, 10, 200);

	auto happyTable = core->gamedata->LoadTable("happy", true);
	if (happyTable) {
		return happyTable->QueryFieldSigned<ieWordSigned>(reputation / 10 - 1, alignment - 1);
	}
	return 0;
}

int GetHPPercent(const Scriptable* Sender)
{
	const Actor* ab = Scriptable::As<Actor>(Sender);
	if (!ab) {
		return 0;
	}

	int hp1 = ab->GetStat(IE_MAXHITPOINTS);
	if (hp1 < 1) {
		return 0;
	}
	int hp2 = ab->GetBase(IE_HITPOINTS);
	if (hp2 < 1) {
		return 0;
	}
	return hp2 * 100 / hp1;
}

void HandleBitMod(ieDword& value1, ieDword value2, BitOp opcode)
{
	SetBits(value1, value2, opcode);
}

// SPIT is not in the original engine spec, it is reserved for the
// enchantable items feature
//                                              0       1       2       3       4
static const StringView spell_suffices[] = { "SPIT", "SPPR", "SPWI", "SPIN", "SPCL" };

//this function handles the polymorphism of Spell[RES] actions
//it returns spellres
bool ResolveSpellName(ResRef& spellRes, const Holder<Action>parameters)
{
	if (!parameters->resref0Parameter.IsEmpty()) {
		spellRes = parameters->resref0Parameter;
	} else {
		//resolve spell
		int type = parameters->int0Parameter / 1000;
		int spellid = parameters->int0Parameter % 1000;
		if (type > 4) {
			return false;
		}
		spellRes.Format("{}{:03d}", spell_suffices[type], spellid);
	}
	return core->gamedata->Exists(spellRes, IE_SPL_CLASS_ID);
}

void ResolveSpellName(ResRef& spellRes, ieDword number)
{
	//resolve spell
	unsigned int type = number / 1000;
	int spellid = number % 1000;
	if (type > 4) {
		type = 0;
	}
	spellRes.Format("{}{:03d}", spell_suffices[type], spellid);
}

ieDword ResolveSpellNumber(const ResRef& spellRef)
{
	ResRef tmp;
	tmp.Format("{:.4}", spellRef);
	for (int i = 0; i < 5; i++) {
		if (tmp == spell_suffices[i]) {
			tmp = ResRef(spellRef.c_str() + 4);
			ieDword n = strtounsigned<ieDword>(tmp.c_str());
			if (!n) {
				return 0xffffffff;
			}
			return i * 1000 + n;
		}
	}
	return 0xffffffff;
}

bool ResolveItemName(ResRef& itemres, const Actor* act, ieDword Slot)
{
	const CREItem* itm = act->inventory.GetSlotItem(Slot);
	if (itm) {
		itemres = itm->ItemResRef;
		return core->gamedata->Exists(itemres, IE_ITM_CLASS_ID);
	}
	return false;
}





void PlaySequenceCore(Scriptable* Sender, const Holder<Action>parameters, Animation::index_t value)
{
	Scriptable* tar;

	if (parameters->objects[1]) {
		tar = GetScriptableFromObject(Sender, parameters);
		if (!tar) {
			//could be an animation
			AreaAnimation* anim = Sender->GetCurrentArea()->GetAnimation(parameters->objects[1]->objectNameVar);
			if (anim) {
				//set animation's cycle to parameters->int0Parameter;
				anim->sequence = value;
				anim->frame = 0;
				anim->animation.clear();
				anim->InitAnimation();
			}
			return;
		}

	} else {
		tar = Sender;
	}

	Actor* actor = Scriptable::As<Actor>(tar);
	if (!actor) {
		return;
	}

	// WTF, as if AWAKE (adjective, not verb, the normal stance) and EMERGE are reversed in iwd2!?
	// it's visible even with party members: PlaySequence(Player2,AWAKE)
	// will have him stand up, while EMERGE will only glitch for a tick or two
	if (value == IE_ANI_AWAKE) {
		value = IE_ANI_EMERGE;
	} else if (value == IE_ANI_EMERGE) {
		value = IE_ANI_AWAKE;
	}

	// it should play out the sequence once and stop
	// does not reset the stance back once done; if the stance doesn't autotransition,
	// the actor will remain in the same one (eg. IE_ANI_DIE, IE_ANI_TWITCH, 17/IE_ANI_GET_UP)
	actor->SetStance(value);

	// return at least until we fix the extra stance ids
	if (core->HasFeature(GFFlags::ONE_BYTE_ANIMID)) return;

	// it's a blocking action family, but the original didn't actually block
	// give some time for 1 cycle of the new stance animation to play out
	// interestingly 16==our sleep crashes; seq.ids has sleep at our IE_ANI_GET_UP though
	CharAnimations* ca = actor->GetAnims();
	if (!ca) return;
	orient_t face = actor->GetOrientation();
	// nullptr if the stance's BAM is missing (already logged), so don't wait
	const auto* stanceAnims = ca->GetAnimation(value, face);
	if (!stanceAnims) return;
	const Animation* stanceAnim = stanceAnims->at(0).get();

	int duration = stanceAnim->GetFrameCount() * core->Time.defaultTicksPerSec / stanceAnim->fps;
	// 0x7F06 djinnis don't have any twitch frames, but it doesn't matter for the (only?) use in 61cefsum
	actor->SetWait(duration);
}

void TransformItemCore(Actor* actor, const Holder<Action>& parameters, bool onlyone)
{
	int i = actor->inventory.GetSlotCount();
	while (i--) {
		const CREItem* item = actor->inventory.GetSlotItem(i);
		if (!item) {
			continue;
		}
		if (item->ItemResRef != parameters->resref0Parameter) {
			continue;
		}
		actor->inventory.SetSlotItemRes(parameters->resref1Parameter, i, parameters->int0Parameter, parameters->int1Parameter, parameters->int2Parameter);
		if (onlyone) {
			break;
		}
	}
}






int CanSee(const Scriptable* Sender, const Scriptable* target, bool range, int seeflag, bool halveRange)
{
	if (target->Type == ST_ACTOR) {
		const Actor* tar = static_cast<const Actor*>(target);

		if (!tar->ValidTarget(seeflag, Sender)) {
			return 0;
		}
	}

	const Map* map = target->GetCurrentArea();
	//if (!(seeflag&GA_GLOBAL)) {
	if (!map || map != Sender->GetCurrentArea()) {
		return 0;
	}
	//}

	const Actor* snd = Scriptable::As<Actor>(Sender);
	if (range) {
		unsigned int dist;
		bool los = true;
		if (snd) {
			dist = snd->GetVisualRange();
			if (halveRange) dist /= 2;
		} else {
			dist = Scriptable::VOODOO_VISUAL_RANGE; // NOTE: perhaps we should use the parameter from LOS if that was used
			// iwd2 ar6102 SeeDeadMandal would detect you over a thick side wall otherwise
			los = core->HasFeature(GFFlags::RULES_3ED);
		}

		if (!WithinRange(target, Sender->Pos, dist)) {
			return 0;
		}
		if (!los) {
			return 1;
		}
	}

	return map->IsVisibleLOS(target->SMPos, Sender->SMPos);
}

//non actors can see too (reducing function to LOS)
//non actors can be seen too (reducing function to LOS)
int SeeCore(Scriptable* Sender, const Trigger* parameters, int extraFlags)
{
	//see dead; unscheduled actors are never visible, though
	int flags = GA_NO_UNSCHEDULED;

	if (extraFlags & 2) { // Detect sees all
		flags |= GA_DETECT;
	}
	if (extraFlags & 4) {
		flags |= GA_NO_HIDDEN;
	}
	if (!parameters->int0Parameter) { // can See see deaders?
		flags |= GA_NO_DEAD;
	}
	const Scriptable* tar = GetScriptableFromObject(Sender, parameters, flags);
	if (!tar) {
		return 0;
	}

	//both are actors
	if (CanSee(Sender, tar, true, flags)) {
		if (extraFlags & 1) { // just LOS
			Sender->objects.LastTrigger = tar->GetGlobalID();
			return 1;
		}
		// NOTE: Detect supposedly doesn't set LastMarked — disable on GA_DETECT if needed
		// don't set LastSeen if this isn't an actor ... except in iwd2, since ar6104 61pvpost.bcs relies on it
		bool setSeen = core->HasFeature(GFFlags::RULES_3ED) || Sender->Type == ST_ACTOR;
		if (setSeen && tar->Type == ST_ACTOR && Sender != tar) {
			Actor* snd = static_cast<Actor*>(Sender);
			snd->objects.LastSeen = tar->GetGlobalID();
			snd->objects.LastMarked = tar->GetGlobalID();
		}
		Sender->objects.LastTrigger = tar->GetGlobalID();
		return 1;
	}
	return 0;
}


void PolymorphCopyCore(const Actor* src, Actor* tar)
{
	tar->SetBase(IE_ANIMATION_ID, src->GetStat(IE_ANIMATION_ID));

	tar->SetBase(IE_ARMOR_TYPE, src->GetStat(IE_ARMOR_TYPE));
	for (int i = 0; i < 7; i++) {
		tar->SetBase(IE_COLORS + i, src->GetStat(IE_COLORS + i));
	}

	tar->SetName(src->GetShortName(), 0);
	tar->SetName(src->GetName(), 1);
	//add more attribute copying
}

static bool InspectEdges(Point& walkableStartPoint, const Region& vp, int currentStep, int offset)
{
	bool isPassable = false;
	switch (currentStep) {
		// Top-edge with random x offset
		case 0:
			if (offset < vp.w) {
				walkableStartPoint.x = vp.x + offset;
				walkableStartPoint.y = vp.y;
				isPassable = true;
			}
			break;
		// Bottom-edge with random x offset
		case 1:
			if (offset < vp.w) {
				walkableStartPoint.x = vp.x + offset;
				walkableStartPoint.y = vp.y + vp.h;
				isPassable = true;
			}
			break;
		// Left-edge with random y offset
		case 2:
			if (offset < vp.h) {
				walkableStartPoint.x = vp.x;
				walkableStartPoint.y = vp.y + offset;
				isPassable = true;
			}
			break;
		// Right-edge with random y offset
		case 3:
			if (offset < vp.h) {
				walkableStartPoint.x = vp.x + vp.w;
				walkableStartPoint.y = vp.y + offset;
				isPassable = true;
			}
			break;
		default:
			Log(LogLevel::Error, "GSUtils", "Someone broke FindOffScreenPoint, file a bug!");
			break;
	}
	return isPassable;
}







// check for searchmap travel regions, which should be identical to accessible map borders in practice
static bool NearEdge(const Scriptable* escapee)
{
	return bool(escapee->GetCurrentArea()->GetBlockedTile(escapee->SMPos) & PathMapFlags::TRAVEL);
}


static void GetTalkPositionFromScriptable(Scriptable* scr, Point& position)
{
	const InfoPoint* ip;
	switch (scr->Type) {
		case ST_AREA:
		case ST_GLOBAL:
			position = scr->Pos; //fake
			break;
		case ST_ACTOR:
			//if there are other moveables, put them here
			position = ((Movable*) scr)->GetMostLikelyPosition();
			break;
		case ST_TRIGGER:
		case ST_PROXIMITY:
		case ST_TRAVEL:
			ip = Scriptable::As<InfoPoint>(scr);
			if (ip->GetUsePoint()) {
				position = ip->UsePoint;
				break;
			}
			position = ip->TalkPos;
			break;
		case ST_DOOR:
		case ST_CONTAINER:
			position = static_cast<Highlightable*>(scr)->TrapLaunch;
			break;
		default: // ST_ANY
			break;
	}
}

void GetPositionFromScriptable(const Scriptable* scr, Point& position, bool dest)
{
	if (!dest) {
		position = scr->Pos;
		return;
	}

	const InfoPoint* ip;
	switch (scr->Type) {
		case ST_AREA:
		case ST_GLOBAL:
			position = scr->Pos; //fake
			break;
		case ST_ACTOR:
			//if there are other moveables, put them here
			position = static_cast<const Movable*>(scr)->GetMostLikelyPosition();
			break;
		case ST_TRIGGER:
		case ST_PROXIMITY:
		case ST_TRAVEL:
			ip = Scriptable::As<InfoPoint>(scr);
			if (ip->GetUsePoint()) {
				position = ip->UsePoint;
				break;
			}
		// intentional fallthrough
		case ST_DOOR:
		case ST_CONTAINER:
			position = static_cast<const Highlightable*>(scr)->TrapLaunch;
		default: // ST_ANY
			break;
	}
}


static EffectRef fx_movetoarea_ref = { "MoveToArea", -1 };



//repeat movement, until goal isn't reached
//if int0parameter is !=0, then it will try only x times
// for this family of actions, familiars cannot walk through a transition (that's flagged to allow NPCs to pass)
// ... but we don't check areas/chasing here anyway
void MoveToObjectCore(Scriptable* Sender, Holder<Action> parameters, ieDword flags, bool untilsee)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}
	const Scriptable* target = GetStoredActorFromObject(Sender, parameters);
	if (!target) {
		Sender->ReleaseCurrentAction();
		return;
	}

	// avoid repeated expensive pathfinding; eg. the fighter2 bg1 script will keep the actor close to the protagonist
	if (target->GetCurrentArea() != Sender->GetCurrentArea()) {
		Sender->ReleaseCurrentAction();
		return;
	}

	Point dest = target->Pos + parameters->pointParameter; // MoveToObjectOffset adds an offset
	if (target->Type == ST_TRIGGER && static_cast<const InfoPoint*>(target)->GetUsePoint()) {
		dest = static_cast<const InfoPoint*>(target)->UsePoint;
	}
	if (untilsee && CanSee(actor, target, true, 0, true)) {
		Sender->objects.LastSeen = target->GetGlobalID();
		Sender->ReleaseCurrentAction();
		actor->ClearPath(true);
		return;
	} else {
		if (PersonalDistance(actor, target) < MAX_OPERATING_DISTANCE) {
			if (flags & IF_NOINT) {
				actor->Interrupt();
			}
			Sender->ReleaseCurrentAction();
			return;
		}
	}
	if (!actor->InMove() || actor->Destination != dest) {
		actor->WalkTo(dest, flags);
	}

	//hopefully this hack will prevent lockups
	if (!actor->InMove()) {
		if (flags & IF_NOINT) {
			actor->Interrupt();
		}
		Sender->ReleaseCurrentAction();
		return;
	}

	// try just a few times (unused in original data)
	if (parameters->int0Parameter) {
		parameters->int0Parameter--;
		if (!parameters->int0Parameter) {
			actor->Interrupt();
			Sender->ReleaseCurrentAction();
		}
	}
}





// checks the odd HasAdditionalRect / ADDITIONAL_RECT matching
// also returns true if the trigger is supposed to succeed
// formats supported by the originals:
// Normal (disabled) - If either the first or second parameter is negative.
// Point form: [x.y.range.unused] - If the fourth parameter is negative.
// Rect form: [left.top.right.bottom] (which we convert to a normal Region on load)




void SetVariable(Scriptable* Sender, const StringParam& VarName, ieDword value, VarContext context)
{
	ieVariable key { VarName };

	auto SetLocalVariable = [=](ieVarsMap& vars, const ieVariable& key, ieDword value) {
		vars.UpdateOrCreate(key, value, NoCreate);
	};

	if (context.IsEmpty()) {
		const char* varName = &VarName[6];
		//some HoW triggers use a : to separate the scope from the variable name
		if (*varName == ':') {
			varName++;
		}
		context.Format("{:.6}", VarName);
		key = ieVariable { varName };
	}
	ScriptDebugLog(DebugMode::VARIABLES, "Setting variable(\"{}{}\", {})", context, VarName, value);

	if (context == "MYAREA") {
		SetLocalVariable(Sender->GetCurrentArea()->locals, key, value);
		return;
	}
	if (context == "LOCALS") {
		SetLocalVariable(Sender->locals, key, value);
		return;
	}
	Game* game = core->GetGame();
	if (HasKaputz && context == "KAPUTZ") {
		SetLocalVariable(game->kaputz, key, value);
		return;
	}
	if (context == "GLOBAL") {
		SetLocalVariable(game->locals, key, value);
	} else {
		// map name context, eg. AR1324
		Map* map = game->GetMap(game->FindMap(context));
		if (map) {
			SetLocalVariable(map->locals, key, value);
		} else if (InDebugMode(DebugMode::VARIABLES)) {
			Log(LogLevel::Warning, "GameScript", "Invalid variable {} {} in SetVariable", context, VarName);
		}
	}
}

void SetPointVariable(Scriptable* Sender, const StringParam& VarName, const Point& p, const VarContext& Context)
{
	SetVariable(Sender, VarName, ((p.y & 0xFFFF) << 16) | (p.x & 0xFFFF), Context);
}

ieDword CheckVariable(const Scriptable* Sender, const StringParam& VarName, VarContext context, bool* valid)
{
	ieVariable key { VarName };

	auto GetLocalVariable = [](const ieVarsMap& vars, VarContext context, const ieVariable& key) -> ieDword {
		auto lookup = vars.find(key);
		if (lookup != vars.cend()) {
			ScriptDebugLog(DebugMode::VARIABLES, "CheckVariable {}{}: {}", context, key, lookup->second);
			return lookup->second;
		}

		return 0;
	};

	if (context.IsEmpty()) {
		const char* varName = &VarName[6];
		//some HoW triggers use a : to separate the scope from the variable name
		if (*varName == ':') {
			varName++;
		}
		context.Format("{:.6}", VarName);
		key = ieVariable { varName };
	}

	if (context == "MYAREA") {
		return GetLocalVariable(Sender->GetCurrentArea()->locals, context, key);
	}

	if (context == "LOCALS") {
		return GetLocalVariable(Sender->locals, context, key);
	}

	const Game* game = core->GetGame();
	if (HasKaputz && context == "KAPUTZ") {
		return GetLocalVariable(game->kaputz, context, key);
	}

	if (context == "GLOBAL") {
		return GetLocalVariable(game->locals, context, key);
	} else {
		// map name context, eg. AR1324
		const Map* map = game->GetMap(game->FindMap(context));
		if (map) {
			return GetLocalVariable(map->locals, context, key);
		} else {
			if (valid) *valid = false;
			ScriptDebugLog(DebugMode::VARIABLES, "Invalid variable {} {} in checkvariable", context, VarName);
		}
	}

	return 0;
}

Point CheckPointVariable(const Scriptable* Sender, const StringParam& VarName, const VarContext& Context, bool* valid)
{
	ieDword val = CheckVariable(Sender, VarName, Context, valid);
	return Point(val & 0xFFFF, val >> 16);
}

// checks if a variable exists in any context
bool VariableExists(const Scriptable* Sender, const StringParam& VarName, const VarContext& context)
{
	const Game* game = core->GetGame();

	auto hasLocalVariable = [](const ieVarsMap& vars, const ieVariable& key) -> bool {
		return vars.find(key) != vars.cend();
	};

	ieVariable key { VarName };

	if (hasLocalVariable(Sender->GetCurrentArea()->locals, key)) {
		return true;
	} else if (hasLocalVariable(Sender->locals, key)) {
		return true;
	} else if (HasKaputz && hasLocalVariable(game->kaputz, key)) {
		return true;
	} else if (hasLocalVariable(game->locals, key)) {
		return true;
	} else {
		const Map* map = game->GetMap(game->FindMap(context));
		if (map && hasLocalVariable(map->locals, key)) {
			return true;
		}
	}
	return false;
}

bool DiffCore(ieDword a, ieDword b, DiffMode diffMode)
{
	switch (diffMode) {
		case DiffMode::LESS_THAN:
			return a < b;
		case DiffMode::EQUALS:
			return a == b;
		case DiffMode::GREATER_THAN:
			return a > b;
		case DiffMode::GREATER_OR_EQUALS:
			return a >= b;
		case DiffMode::NOT_EQUALS:
			return a != b;
		case DiffMode::BINARY_LESS_OR_EQUALS:
			return (a & b) == a;
		case DiffMode::BINARY_MORE:
			return (a & b) != a;
		case DiffMode::BINARY_MORE_OR_EQUALS:
			return (a & b) == b;
		case DiffMode::BINARY_LESS:
			return (a & b) != b;
		case DiffMode::BINARY_INTERSECT:
			return static_cast<bool>(a & b);
		case DiffMode::BINARY_NOT_INTERSECT:
			return !(a & b);
		default: //less or equals
			return a <= b;
	}
}


Actor* GetNearestEnemyOf(const Map* map, const Actor* origin, int whoseeswho)
{
	//determining the allegiance of the origin
	GroupType type = GetGroup(origin);

	//neutral has no enemies
	if (type == GroupType::Neutral) {
		return nullptr;
	}

	Targets* tgts = new Targets();

	int i = map->GetActorCount(true);
	Actor* ac;
	while (i--) {
		ac = map->GetActor(i, true);
		if (ac == origin) continue;

		if (whoseeswho & ENEMY_SEES_ORIGIN) {
			if (!CanSee(ac, origin, true, GA_NO_DEAD | GA_NO_UNSCHEDULED)) {
				continue;
			}
		}
		if (whoseeswho & ORIGIN_SEES_ENEMY) {
			if (!CanSee(ac, origin, true, GA_NO_DEAD | GA_NO_UNSCHEDULED)) {
				continue;
			}
		}

		int distance = Distance(ac, origin);
		if (type == GroupType::PC) {
			if (ac->GetStat(IE_EA) >= EA_EVILCUTOFF) {
				tgts->AddTarget(ac, distance, GA_NO_DEAD | GA_NO_UNSCHEDULED);
			}
		} else { // GroupType::Enemy
			if (ac->GetStat(IE_EA) <= EA_GOODCUTOFF) {
				tgts->AddTarget(ac, distance, GA_NO_DEAD | GA_NO_UNSCHEDULED);
			}
		}
	}
	ac = static_cast<Actor*>(tgts->GetTarget(0, ST_ACTOR));
	delete tgts;
	return ac;
}

Actor* GetNearestOf(const Map* map, const Actor* origin, int whoseeswho)
{
	Targets* tgts = new Targets();

	int i = map->GetActorCount(true);
	Actor* ac;
	while (i--) {
		ac = map->GetActor(i, true);
		if (ac == origin) continue;

		if (whoseeswho & ENEMY_SEES_ORIGIN) {
			if (!CanSee(ac, origin, true, GA_NO_DEAD | GA_NO_UNSCHEDULED)) {
				continue;
			}
		}
		if (whoseeswho & ORIGIN_SEES_ENEMY) {
			if (!CanSee(ac, origin, true, GA_NO_DEAD | GA_NO_UNSCHEDULED)) {
				continue;
			}
		}

		int distance = Distance(ac, origin);
		tgts->AddTarget(ac, distance, GA_NO_DEAD | GA_NO_UNSCHEDULED);
	}
	ac = static_cast<Actor*>(tgts->GetTarget(0, ST_ACTOR));
	delete tgts;
	return ac;
}

Point GetEntryPoint(const ResRef& areaname, const ResRef& entryname)
{
	auto tab = core->gamedata->LoadTable("entries");
	if (!tab) {
		return {};
	}
	const char* tmpstr = tab->QueryField(areaname, entryname).c_str();
	Point p;
	sscanf(tmpstr, "%d.%d", &p.x, &p.y);
	return p;
}



//read the wish 2da
void SetupWishCore(Scriptable* Sender, TableMgr::index_t column, int picks)
{
	// in the original, picks was at first the number of wish choices to set up,
	// but then it was hard coded to 5 (and SetupWishObject disused)
	if (picks == 1) picks = 5;

	auto tm = core->gamedata->LoadTable("wish");
	if (!tm) {
		Log(LogLevel::Error, "GameScript", "Cannot find wish.2da.");
		return;
	}

	std::vector<int> selects(picks, -1);
	int count = tm->GetRowCount();
	// handle the unused SetupWishObject, which passes WIS instead of a column
	// just cutting the 1-25 range into four pieces (roughly how the djinn dialog works)
	TableMgr::index_t cols = tm->GetColumnCount();
	if (column > cols) {
		column = (column - 1) / 6;
		if (column == 4) column = RAND(0, 3);
	}

	ieVariable varname;
	for (int i = 0; i < 99; i++) {
		varname.Format("wishpower{:02d}", i);
		if (CheckVariable(Sender, varname, "GLOBAL")) {
			SetVariable(Sender, varname, 0, "GLOBAL");
		}
	}

	if (count < picks) {
		for (int i = 0; i < count; i++) {
			selects[i] = i;
		}
	} else {
		for (int i = 0; i < picks; i++) {
			selects[i] = RAND(0, count - 1);

			int j = 0;
			while (j < i) {
				if (selects[i] == selects[j]) {
					selects[i]++;
					j = 0; // retry from the start
					continue;
				}
				j++;
			}
		}
	}

	for (int i = 0; i < picks; i++) {
		if (selects[i] < 0) continue;
		std::string cell = tm->QueryField(selects[i], column - 1);
		if (cell == "*") continue;
		int spnum = atoi(cell.c_str());
		varname.Format("wishpower{:02d}", spnum);
		SetVariable(Sender, varname, 1, "GLOBAL");
	}
}


#define MAX_ISLAND_POLYGONS 10

//read a polygon 2da
Gem_Polygon* GetPolygon2DA(ieDword index)
{
	ResRef resRef;

	if (index >= MAX_ISLAND_POLYGONS) {
		return nullptr;
	}

	if (!polygons) {
		polygons = (Gem_Polygon**) calloc(MAX_ISLAND_POLYGONS, sizeof(Gem_Polygon*));
	}
	if (polygons[index]) {
		return polygons[index];
	}
	resRef.Format("ISLAND{:02d}", index);
	auto tm = core->gamedata->LoadTable(resRef);
	if (!tm) {
		return nullptr;
	}
	TableMgr::index_t cnt = tm->GetRowCount();
	if (!cnt) {
		return nullptr;
	}

	std::vector<Point> p(cnt);
	while (cnt--) {
		p[cnt].x = tm->QueryFieldSigned<int>(cnt, 0);
		p[cnt].y = tm->QueryFieldSigned<int>(cnt, 1);
	}

	polygons[index] = new Gem_Polygon(std::move(p), nullptr);
	return polygons[index];
}






int NumItemsCore(Scriptable* Sender, const Trigger* parameters)
{
	const Scriptable* target = GetScriptableFromObject(Sender, parameters);
	if (!target) {
		return 0;
	}

	const Inventory* inventory = nullptr;
	if (target->Type == ST_ACTOR) {
		inventory = &(static_cast<const Actor*>(target)->inventory);
	} else if (target->Type == ST_CONTAINER) {
		inventory = &(static_cast<const Container*>(target)->inventory);
	}
	if (!inventory) {
		return 0;
	}

	return inventory->CountItems(parameters->resref0Parameter, true);
}

static EffectRef fx_level_bounce_ref = { "Bounce:SpellLevel", -1 };
static EffectRef fx_level_bounce_dec_ref = { "Bounce:SpellLevelDec", -1 };
unsigned int NumBouncingSpellLevelCore(Scriptable* Sender, const Trigger* parameters)
{
	const Scriptable* target = GetScriptableFromObject(Sender, parameters);
	const Actor* actor = Scriptable::As<Actor>(target);
	if (!actor) {
		return 0;
	}

	unsigned int bounceCount = 0;
	if (actor->fxqueue.HasEffectWithPower(fx_level_bounce_ref, parameters->int0Parameter)) {
		bounceCount = 0xFFFFFFFF;
	} else {
		const Effect* fx = actor->fxqueue.HasEffectWithPower(fx_level_bounce_dec_ref, parameters->int0Parameter);
		if (fx) {
			bounceCount = fx->Parameter1;
		}
	}

	return bounceCount;
}

static EffectRef fx_level_immunity_ref = { "Protection:Spelllevel", -1 };
static EffectRef fx_level_immunity_dec_ref = { "Protection:SpellLevelDec", -1 };
unsigned int NumImmuneToSpellLevelCore(Scriptable* Sender, const Trigger* parameters)
{
	const Scriptable* target = GetScriptableFromObject(Sender, parameters);
	const Actor* actor = Scriptable::As<Actor>(target);
	if (!actor) {
		return 0;
	}

	unsigned int bounceCount = 0;
	if (actor->fxqueue.HasEffectWithPower(fx_level_immunity_ref, parameters->int0Parameter)) {
		bounceCount = 0xFFFFFFFF;
	} else {
		const Effect* fx = actor->fxqueue.HasEffectWithPower(fx_level_immunity_dec_ref, parameters->int0Parameter);
		if (fx) {
			bounceCount = fx->Parameter1;
		}
	}

	return bounceCount;
}

void RunAwayFromCore(Scriptable* Sender, const Holder<Action>& parameters, int flags)
{
	Actor* actor = Scriptable::As<Actor>(Sender);
	if (!actor) {
		Sender->ReleaseCurrentAction();
		return;
	}
	// Avenger: I believe being dead still interrupts RunAwayFromNoInterrupt
	if (Sender->GetInternalFlag() & IF_STOPATTACK) {
		Sender->ReleaseCurrentAction();
		return;
	}

	// pst RunAwayFromEx uses int1Parameter to denote whether to run away regardless of new threats
	// so basically RunAwayFromNoInterrupt when it's true, since pst lacked it (even though it's present in bg1)
	if (parameters->int1Parameter) {
		flags |= RunAwayFlags::NoInterrupt;
	}

	// already fleeing or just about to end?
	if (Sender->CurrentActionState > 0) {
		Sender->CurrentActionState--;
		return;
	} else if (Sender->CurrentActionTicks > 0) {
		if (flags & RunAwayFlags::NoInterrupt) {
			actor->Interrupt();
		}
		Sender->ReleaseCurrentAction();
		return;
	}

	// start fleeing
	Sender->CurrentActionState = parameters->int0Parameter;

	Point start = parameters->pointParameter;
	if (!(flags & RunAwayFlags::UsePoint)) {
		const Scriptable* tar = GetStoredActorFromObject(Sender, parameters);
		if (!tar) {
			Sender->ReleaseCurrentAction();
			return;
		}
		start = tar->Pos;
	}

	// estimate max distance with time and actor speed
	float_t speed = actor->GetSpeed();
	int maxDistance = parameters->int0Parameter;
	if (speed) {
		maxDistance = static_cast<int>(maxDistance * core->gamedata->GetStepTime() / speed);
	}

	if (flags & RunAwayFlags::NoInterrupt) { // should we just mark the action as CurrentActionInterruptible = false instead?
		actor->NoInterrupt();
	}

	//TODO: actor could use travel areas (if flags & RAF_LEAVE_AREA)
	actor->RunAwayFrom(start, maxDistance, false);

	// TODO: only reset morale when moving to a new area (like the original)
	if (flags & RunAwayFlags::LeaveArea && actor->ShouldModifyMorale()) {
		actor->NewBase(IE_MORALE, 20, MOD_ABSOLUTE);
	}
}


// account for iwd2 stats.ids differences
int OverrideStatsIDS(int stat)
{
	if (!core->HasFeature(GFFlags::RULES_3ED)) return stat;

	// ideally we'd look it up again by symbol name, but we don't expect changes to these numbers
	std::map<int, int> badStats { { 12, 25 }, { 25, 115 }, { 89, 152 }, { 90, 135 }, { 91, 177 }, { 92, 180 }, { 93, 222 }, { 94, 123 }, { 95, 216 }, { 96, 240 }, { 97, 241 }, { 98, 242 }, { 99, 243 }, { 100, 34 }, { 101, 244 }, { 102, 245 }, { 103, 246 }, { 104, 69 }, { 105, 247 }, { 106, 68 } };
	auto it = badStats.find(stat);
	if (it == badStats.end()) {
		return stat;
	} else {
		return it->second;
	}
}

}
