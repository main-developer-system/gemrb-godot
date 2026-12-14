// SPDX-License-Identifier: GPL-2.0-or-later
// Port of GemRB core/Scriptable/Scriptable.h: the base of everything a script can run
// on or name (actors, regions, doors, containers, areas): its scripts, action queue,
// triggers, timers, local variables and the remembered objects (LastAttacker...).
//
// Not here yet: spellcasting (CanCast, CastSpell*, wild surges; stage 10), the
// overhead text (stage 8), and the Selectable / Highlightable layers, whose parts
// Movable and Door still carry themselves.
#pragma once

#include "Region.h"
#include "Variables.h"
#include "ie_types.h"
#include "script/GameScript.h"

#include <array>
#include <list>
#include <map>
#include <string>
#include <type_traits>

namespace ie {

class Actor;
class GameScript;
class Map;
class Object;

#define MAX_GROUND_ICON_DRAWN 3
#define MAX_TRAVELING_DISTANCE 400

#define SCR_OVERRIDE  0
#define SCR_AREA      1
#define SCR_SPECIFICS 2
#define SCR_RESERVED  3
#define SCR_CLASS     4
#define SCR_RACE      5
#define SCR_GENERAL   6
#define SCR_DEFAULT   7
#define MAX_SCRIPTS   8
#define AI_SCRIPT_LEVEL 4 // the slot the party's AI (.bs) script loads into

#define PORTAL_CURSOR 1
#define PORTAL_TRAVEL 2

#define TRAP_INVISIBLE   1
//CheckTravel return value
#define CT_CANTMOVE      0 //inactive
#define CT_ACTIVE        1 //actor can move
#define CT_GO_CLOSER     2 //entire team would move, but not close enough
#define CT_WHOLE         3 //team can move
#define CT_SELECTED      4 //not all selected actors are there
#define CT_MOVE_SELECTED 5 //all selected can move

#define TRAP_RESET       2
#define TRAVEL_PARTY     4
#define TRAP_DETECTABLE  8
#define TRAP_TUTORIAL    32
#define TRAP_NPC         64
#define TRAP_SILENT      128
#define TRAP_DEACTIVATED 256
#define _TRAVEL_NONPC    512
#define _TRAP_USEPOINT   1024
#define INFO_DOOR        2048

#define IF_JUSTDIED   2
#define IF_REALLYDIED 8
#define IF_NORETICLE  16
#define IF_RUNNING    128
#define IF_USEDSAVE   0x400
#define IF_ACTIVE     0x10000
#define IF_VISIBLE    0x40000
#define IF_FROMGAME     4
#define IF_NOINT        32
#define IF_CLEANUP      64
#define IF_RUNFLAGS     (IF_RUNNING | IF_NORETICLE | IF_NOINT)
#define IF_INITIALIZED  0x200
#define IF_GOTAREA      0x800
#define IF_USEEXIT      0x1000
#define IF_INTRAP       0x2000
#define IF_PST_WMAPPING 0x8000
#define IF_IDLE         0x100000
#define IF_FORCEUPDATE  0x400000
#define IF_TRIGGER_AP   0x800000
#define IF_DUMPED       0x1000000
#define IF_STOPATTACK   (IF_JUSTDIED | IF_REALLYDIED | IF_CLEANUP | IF_IDLE)

using ScriptID = ieDword;

enum ScriptableType {
	ST_ACTOR = 0,
	ST_PROXIMITY = 1,
	ST_TRIGGER = 2,
	ST_TRAVEL = 3,
	ST_DOOR = 4,
	ST_CONTAINER = 5,
	ST_AREA = 6,
	ST_GLOBAL = 7,
	ST_ANY = 8
};

enum {
	trigger_acquired = 0x1,
	trigger_attackedby = 0x2,
	trigger_help = 0x3,
	trigger_joins = 0x4,
	trigger_leaves = 0x5,
	trigger_receivedorder = 0x6,
	trigger_said = 0x7,
	trigger_turnedby = 0x8,
	trigger_unusable = 0x9,
	trigger_alignment = 0xa,
	trigger_allegiance = 0xb,
	trigger_class = 0xc,
	trigger_exists = 0xd,
	trigger_general = 0xe,
	trigger_hpgt = 0x11,
	trigger_morale = 0x14,
	trigger_race = 0x17,
	trigger_range = 0x18,
	trigger_reputation = 0x19,
	trigger_specifics = 0x1d,
	trigger_hitby = 0x20,
	trigger_hotkey = 0x21,
	trigger_timerexpired = 0x22,
	trigger_trigger = 0x24,
	trigger_die = 0x25,
	trigger_targetunreachable = 0x26,
	trigger_heard = 0x2f,
	trigger_becamevisible = 0x33,
	trigger_oncreation = 0x36,
	trigger_statecheck = 0x37,
	trigger_reaction = 0x3c,
	trigger_inparty = 0x43,
	trigger_checkstat = 0x44,
	trigger_died = 0x4a,
	trigger_killed = 0x4b,
	trigger_entered = 0x4c,
	trigger_gender = 0x4c,
	trigger_opened = 0x52,
	trigger_closed = 0x53,
	trigger_detected = 0x54,
	trigger_reset = 0x55,
	trigger_disarmed = 0x56,
	trigger_unlocked = 0x57,
	trigger_breakingpoint = 0x5c,
	trigger_pickpocketfailed = 0x5d,
	trigger_stealfailed = 0x5e,
	trigger_disarmfailed = 0x5f,
	trigger_picklockfailed = 0x60,
	trigger_clicked = 0x70,
	trigger_triggerclick = 0x79,
	trigger_traptriggered = 0x87,
	trigger_partymemberdied = 0x88,
	trigger_spellcast = 0x91,
	trigger_partyrested = 0x93,
	trigger_vacant = 0x94,
	trigger_summoned = 0x97,
	trigger_harmlessopened = 0x9d,
	trigger_harmlessclosed = 0x9e,
	trigger_harmlessentered = 0x9f,
	trigger_spellcastonme = 0xa1,
	trigger_nulldialog = 0xa4,
	trigger_wasindialog = 0xa5,
	trigger_spellcastpriest = 0xa6,
	trigger_spellcastinnate = 0xa7,
	trigger_namelessbitthedust = 0xab,
	trigger_failedtoopen = 0xaf,
	trigger_tookdamage = 0xcc,
	trigger_walkedtotrigger = 0xd6,
	trigger_secreddoordetected = 0x100
};

enum {
	TEF_PROCESSED_EFFECTS = 1
};

struct TriggerEntry {
	explicit TriggerEntry(unsigned short id) : triggerID(id) {}
	TriggerEntry(unsigned short id, ieDword p1) : triggerID(id), param1(p1) {}
	TriggerEntry(unsigned short id, ieDword p1, ieDword p2) : triggerID(id), param1(p1), param2(p2) {}

	unsigned short triggerID;
	ieDword param1 = 0;
	ieDword param2 = 0;
	unsigned int flags = 0;
};

struct StoredObjects {
	ieDword LastAttacker = 0;
	ieDword LastCommander = 0;
	ieDword LastProtector = 0;
	ieDword LastProtectee = 0;
	ieDword LastHitter = 0;
	ieDword LastHelp = 0;
	ieDword LastTrigger = 0;
	ieDword LastSeen = 0;
	ieDword LastTalker = 0;
	ieDword LastHeard = 0;
	ieDword LastSummoner = 0;
	ieDword LastFollowed = 0;
	ieDword LastMarked = 0;
	ieDword MyTarget = 0;
	ieDword LastKilled = 0;
	int LastMarkedSpell = 0;

	ieDword LastSpellTarget = 0;
	Point LastTargetPos;
	ieDword LastTarget = 0;
	ieDword LastTargetPersistent = 0;
	ieDword LastSpellOnMe = 0xffffffff;
};

class Scriptable {
public:
	explicit Scriptable(ScriptableType type);
	Scriptable(const Scriptable&) = delete;
	virtual ~Scriptable();
	Scriptable& operator=(const Scriptable&) = delete;

private:
	tick_t WaitCounter = 0;
	std::map<ieDword, ieDword> scriptTimers;
	ScriptID globalID = 0;

protected:
	std::list<TriggerEntry> triggers;
	ieVariable scriptName;
	ResRef Dialog;
	std::list<Holder<Action>> actionQueue;
	Holder<Action> CurrentAction = nullptr;

public:
	// GemRB keeps these protected; the movement code (ported before this class) and the
	// Godot wrapper read them directly, as GemRB's friends do
	Map* area = nullptr;
	ieDword InternalFlags = 0;

	ScriptableType Type = ST_ACTOR;
	Point Pos;
	SearchmapPoint SMPos;
	Region BBox;
	ieDword DialogName = 0xffffffff; // ieStrRef::INVALID
	static unsigned int VOODOO_VISUAL_RANGE;

	int CurrentActionState = 0;
	ieDword CurrentActionTarget = 0;
	bool CurrentActionInterruptible = true;
	ieDword CurrentActionTicks = 0;

	std::array<Holder<GameScript>, MAX_SCRIPTS> Scripts {};
	int scriptLevel = 0;

	ieDword Ticks = 0;
	ieDword AdjustedTicks = 0;
	ieDword ScriptTicks = 0;
	ieDword IdleTicks = 0;
	ieDword AuraCooldown = 0;
	ieDword TriggerCountdown = 0;

	ieVarsMap locals;
	StoredObjects objects {};
	ieDword UnselectableTimer = 0;
	ieDword UnselectableType = 0;
	unsigned char weightsAsCases = 0;

	int SpellHeader = 0;
	ResRef SpellResRef;
	bool InterruptCasting = false;

	template<class RETURN, class PARAM>
	static constexpr auto As(PARAM* obj) -> std::conditional_t<std::is_const<PARAM>::value, const RETURN*, RETURN*>
	{
		static_assert(std::is_base_of<Scriptable, RETURN>::value, "Attempted bad Scriptable cast!");
		return dynamic_cast<decltype(As<RETURN, PARAM>(obj))>(obj);
	}
	template<class RETURN>
	RETURN* As() { return Scriptable::As<RETURN>(this); }
	template<class RETURN>
	const RETURN* As() const { return Scriptable::As<RETURN>(this); }

	ResRef GetDialog() const { return Dialog; }
	void SetDialog(const ResRef& resref);
	void SetScript(const ResRef& aScript, int idx, bool ai = false);
	void SetSpellResRef(const ResRef& resref) { SpellResRef = resref; }
	void SetWait(tick_t time) { WaitCounter = time; }
	tick_t GetWait() const { return WaitCounter; }
	void LeftDialog();
	void Interrupt() { InternalFlags &= ~IF_NOINT; }
	void NoInterrupt() { InternalFlags |= IF_NOINT; }
	void Hide() { InternalFlags &= ~IF_VISIBLE; }
	void Unhide() { InternalFlags |= IF_VISIBLE; }
	void Activate();
	void Deactivate() { InternalFlags &= ~(IF_ACTIVE | IF_IDLE); }
	void PartyRested();
	ieDword GetInternalFlag() const { return InternalFlags; }
	void SetInternalFlag(unsigned int value, BitOp mode) { SetBits(InternalFlags, ieDword(value), mode); }
	const ieVariable& GetScriptName() const { return scriptName; }
	Map* GetCurrentArea() const { return area; }
	virtual void SetMap(Map* map) { area = map; }
	void SetScriptName(const ieVariable& text);
	void ImmediateEvent() { InternalFlags |= IF_FORCEUPDATE; }
	bool IsPC() const;
	virtual void Update();
	void TickScripting();
	virtual void ExecuteScript(int scriptCount);
	void AddAction(Holder<Action> aC);
	void AddActionInFront(Holder<Action> aC);
	Holder<Action> GetCurrentAction() const { return CurrentAction; }
	Holder<Action> GetNextAction() const;
	Holder<Action> PopNextAction();
	void ClearActions(int skipFlags = 0);
	virtual void Stop(int flags = 0) { ClearActions(flags); }
	virtual void ReleaseCurrentAction();
	bool InMove() const;
	void ProcessActions();
	void ClearTriggers() { triggers.clear(); }
	void AddTrigger(TriggerEntry trigger);
	void SetLastTrigger(ieDword triggerID, ieDword scriptableID);
	bool MatchTrigger(unsigned short id, ieDword param = 0) const;
	bool MatchTriggerWithObject(unsigned short id, const Object* obj, ieDword param = 0) const;
	const TriggerEntry* GetMatchingTrigger(unsigned short id, unsigned int notflags = 0) const;
	const std::list<TriggerEntry>& GetTriggers() const { return triggers; }
	virtual Region DrawingRegion() const { return BBox; }
	ScriptID GetGlobalID() const { return globalID; }
	bool TimerActive(ieDword ID);
	bool TimerExpired(ieDword ID);
	void StartTimer(ieDword ID, ieDword expiration);
	std::string GetName() const;
	unsigned int GetVisualRange() const;
	ieDword GetLocal(const ieVariable& key, ieDword fallback) const;
	virtual std::string dump() const = 0;
	void SetPos(const Point& pos)
	{
		Pos = pos;
		SMPos = SearchmapPoint(pos);
	}
};

} // namespace ie

template<>
struct std::formatter<ie::ScriptableType> : std::formatter<int> {
	auto format(ie::ScriptableType t, std::format_context& ctx) const { return std::formatter<int>::format(int(t), ctx); }
};
