// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB plugins/TLKImporter: the token half (BuiltinToken, ExternalToken and the helpers
// they read the game through). TlkFile resolves tags without knowing the game, so the
// game installs these as its token resolver once Interface::Init has run.

#include "Actor.h"
#include "ie_stats.h"
#include "ie_stats.h"
#include "Calendar.h"
#include "DialogHandler.h"
#include "Game.h"
#include "GameControl.h"
#include "GameData.h"
#include "Interface.h"
#include "Tables.h"
#include "TlkFile.h"

#include <map>

namespace ie {

namespace {

struct gt_type {
	int type;
	ieStrRef male;
	ieStrRef female;
};

struct TokenState {
	std::map<std::string, gt_type> gtmap; // gender.2da, by token
	int charname = 0;
};

/* -1	 - GABBER
		0	 - PROTAGONIST
		1-9 - PLAYERx
*/
const Actor* GetActorFromSlot(int slot)
{
	if (slot == -1) {
		const GameControl* gc = core->GetGameControl();
		const Actor* act = nullptr;
		if (gc) {
			act = gc->dialoghandler->GetSpeaker();
		}
		return act;
	}
	const Game* game = core->GetGame();
	if (!game) {
		return nullptr;
	}
	if (slot == 0) {
		return game->GetPC(0, false); //protagonist
	}
	return game->FindPC(slot);
}

std::string Utf8(const String& s)
{
	return MBStringFromString(s);
}

std::string TlkString(ieStrRef strref, STRING_FLAGS flags = STRING_FLAGS::NONE)
{
	return core->strings ? core->strings->GetString(uint32_t(strref), uint32_t(flags)) : std::string();
}

std::string Gabber()
{
	const GameControl* gc = core->GetGameControl();
	const Actor* act = gc ? gc->dialoghandler->GetSpeaker() : nullptr;
	if (act) {
		return Utf8(act->GetName());
	}
	return "?";
}

std::string CharName(int slot)
{
	const Actor* act = GetActorFromSlot(slot);
	if (act) {
		return Utf8(act->GetName());
	}
	if (!act) {
		act = core->GetFirstSelectedActor();
		if (act) return Utf8(act->GetName());
	}
	return "?";
}

ieStrRef ClassStrRef(int slot)
{
	int clss = 0;
	const Actor* act = GetActorFromSlot(slot);
	if (act) {
		clss = act->GetActiveClass();
	}

	AutoTable tab = core->gamedata->LoadTable("classes");
	if (!tab) {
		return ieStrRef::INVALID;
	}
	TableMgr::index_t row = tab->FindTableValue("ID", clss, 0);
	const auto& rowName = tab->GetRowName(row);
	return tab->QueryFieldAsStrRef(rowName, "NAME_REF");
}

ieStrRef RaceStrRef(int slot)
{
	int race = 0;
	const Actor* act = GetActorFromSlot(slot);
	if (act) {
		race = act->GetStat(IE_RACE);
	}

	AutoTable tab = core->gamedata->LoadTable("racetext");
	if (!tab) {
		return ieStrRef::INVALID;
	}
	TableMgr::index_t row = tab->FindTableValue("ID", race, 0);
	const auto& raceName = tab->GetRowName(row);
	return tab->QueryFieldAsStrRef(raceName, "NAME");
}

ieStrRef GenderStrRef(int slot, ieStrRef malestrref, ieStrRef femalestrref)
{
	const Actor* act = GetActorFromSlot(slot);
	if (act && (act->GetStat(IE_SEX) == SEX_FEMALE)) {
		return femalestrref;
	}
	return malestrref;
}

std::string BuiltinToken(const TokenState& st, const std::string& Token)
{
	//these are gender specific tokens, they are customisable by gender.2da
	auto lookup = st.gtmap.find(Token);
	if (lookup != st.gtmap.cend()) {
		const auto& entry = lookup->second;
		return TlkString(GenderStrRef(entry.type, entry.male, entry.female));
	}

	//these are hardcoded, all engines are the same or don't use them
	if (Token == "DAYANDMONTH") {
		ieDword dayandmonth = core->GetDictionary().Get("DAYANDMONTH", 0);
		//preparing sub-tokens
		if (core->GetCalendar()) core->GetCalendar()->GetMonthName((int) dayandmonth);
		return TlkString(ieStrRef::DAYANDMONTH, STRING_FLAGS::RESOLVE_TAGS);
	}

	if (Token == "FIGHTERTYPE") {
		return TlkString(ieStrRef::FIGHTERTYPE, STRING_FLAGS::NONE);
	}
	if (Token == "CLASS") {
		//allow this to be used by direct setting of the token
		ieStrRef strref = ClassStrRef(-1);
		return TlkString(strref, STRING_FLAGS::NONE);
	}

	if (Token == "RACE") {
		return TlkString(RaceStrRef(-1), STRING_FLAGS::NONE);
	}

	// handle Player10 (max for MaxPartySize), then the rest
	if (Token == "PLAYER10") {
		return CharName(10);
	}
	if (Token.starts_with("PLAYER") && Token.size() > 6) {
		return CharName(Token[6] - '1');
	}

	if (Token == "GABBER") {
		return Gabber();
	}
	if (Token == "CHARNAME") {
		return CharName(st.charname);
	}
	if (Token == "PRO_CLASS") {
		return TlkString(ClassStrRef(0), STRING_FLAGS::NONE);
	}
	if (Token == "PRO_RACE") {
		return TlkString(RaceStrRef(0), STRING_FLAGS::NONE);
	}
	if (Token == "MAGESCHOOL") {
		//this is subject to change, the row number in magesch.2da, default value is 0 (generalist)
		ieDword row = core->GetDictionary().Get("MAGESCHOOL", 0);
		AutoTable tm = core->gamedata->LoadTable("magesch");
		if (tm) {
			ieStrRef value = tm->QueryFieldAsStrRef(row, 2);
			return TlkString(value, STRING_FLAGS::NONE);
		}
	}
	// "TM" is resolved by TlkFile itself

	return {};
}

// check if there's a user-defined token in tokentxt.2da
std::string ExternalToken(const std::string& token)
{
	static AutoTable tokenTable = core->gamedata->LoadTable("tokentxt", false);
	if (!tokenTable) return {};

	int tokenCount = static_cast<int>(tokenTable->GetRowCount());
	for (int idx = 0; idx < tokenCount; ++idx) {
		const auto& name = tokenTable->QueryField(idx, 0);
		if (token != name) continue;

		// set to non-zero for protagonist (Player1) tokens, set to zero for current talker tokens
		int protagonist = tokenTable->QueryFieldSigned<int>(idx, 1);
		int32_t stat = tokenTable->QueryFieldSigned<int32_t>(idx, 2);
		int32_t value = tokenTable->QueryFieldSigned<int32_t>(idx, 3);
		int cmp = tokenTable->QueryFieldSigned<int>(idx, 4);
		std::string trueStr = tokenTable->QueryField(idx, 5);
		std::string falseStr = tokenTable->QueryField(idx, 6);

		const GameControl* gc = core->GetGameControl();
		const Actor* speaker = gc ? gc->dialoghandler->GetSpeaker() : nullptr;
		if (protagonist != 0) speaker = core->GetGame() ? core->GetGame()->GetPC(0, false) : nullptr;
		if (!speaker) continue;
		stat = speaker->GetStat(stat);
		if (cmp) {
			return stat < value ? trueStr : falseStr;
		} else {
			return stat == value ? trueStr : falseStr;
		}
	}
	return {};
}

} // namespace

// TLKImporter::TLKImporter (the gender table and CHARNAMEISGABBER), then ResolveTags'
// lookup order: built-in tokens, tokentxt.2da, then the token dictionary (TlkFile's own)
void InstallTlkTokens(TlkFile& tlk)
{
	auto st = std::make_shared<TokenState>();
	if (core->HasFeature(GFFlags::CHARNAMEISGABBER)) {
		st->charname = -1;
	}

	AutoTable tm = core->gamedata->LoadTable("gender", true);
	TableMgr::index_t gtcount = 0;
	if (tm) {
		gtcount = tm->GetRowCount();
	}
	for (TableMgr::index_t i = 0; i < gtcount; ++i) {
		ieVariable key = tm->GetRowName(i);
		auto& entry = st->gtmap[std::string(key.c_str())];
		entry.type = tm->QueryFieldSigned<int>(i, 0);
		entry.male = tm->QueryFieldAsStrRef(i, 1);
		entry.female = tm->QueryFieldAsStrRef(i, 2);
	}

	tlk.SetTokenResolver([st](const std::string& token, std::string& out) {
		ieVariable upper = token; // ieVariable compares without case, as GemRB's tokens do
		std::string key(upper.c_str());
		for (auto& c : key) c = char(std::toupper(static_cast<unsigned char>(c)));
		out = BuiltinToken(*st, key);
		if (out.empty()) out = ExternalToken(key);
		if (out.empty()) {
			const auto& tokens = core->GetTokenDictionary();
			auto lookup = tokens.find(upper);
			if (lookup != tokens.cend()) out = Utf8(lookup->second);
		}
		return !out.empty();
	});
}

} // namespace ie
