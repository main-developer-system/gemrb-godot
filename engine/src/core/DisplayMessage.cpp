// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DisplayMessage.h"

#include "ie_stats.h" // can be removed once IE_* stats get converted to an enum class

#include "Interface.h"

#include "GameControl.h"
#include "Actor.h"

namespace ie {

std::unique_ptr<DisplayMessage> displaymsg;

static const auto DisplayFormatName = u"[color={:08X}]{} - [/color][p][color={:08X}]{}[/color][/p]";
static const auto DisplayFormatAction = u"[color={:08X}]{} - [/color][p][color={:08X}]{} {}[/color][/p]";
static const auto DisplayFormat = u"[p][color={:08X}]{}[/color][/p]";
static const auto DisplayFormatValue = u"[p][color={:08X}]{}: {}[/color][/p]";
static const auto DisplayFormatNameString = u"[color={:08X}]{} - [/color][p][color={:08X}]{}: {}[/color][/p]";
static const auto DisplayFormatSimple = u"[p]{}[/p]";

DisplayMessage::StrRefs DisplayMessage::SRefs;

bool DisplayMessage::EnableRollFeedback()
{
	return core->GetDictionary().Get("EnableRollFeedback", 0);
}


DisplayMessage::StrRefs::StrRefs()
{
	std::fill(table.begin(), table.end(), ieStrRef::INVALID);
}


ieStrRef DisplayMessage::StrRefs::Get(HCStrings idx, const Scriptable* speaker) const
{
	if (idx < HCStrings::count) {
		if (flags[idx] == 0 || !speaker || speaker->Type != ST_ACTOR) {
			return table[idx];
		}

		// handle PST personalized strings
		const Actor* gabber = Scriptable::As<Actor>(speaker);
		if (flags[idx] == -1) {
			if (gabber->GetStat(IE_SPECIFIC) == 2) return table[idx]; // TNO
			if (gabber->GetStat(IE_SPECIFIC) == 8) return extraRefs.at(idx).first; // Annah
			return extraRefs.at(idx).second; // anyone else
		}

		// handle flags mode 1 and 2
		// figure out PC index (TNO, Morte, Annah, Dakkon, FFG, Nordom, Ignus, Vhailor), anyone else
		// then use it to calculate personalized feedback strings
		int pcOffset;
		int specific = gabber->GetStat(IE_SPECIFIC);
		const std::array<int, 8> spec2offset = { 0, 7, 5, 6, 4, 3, 2, 1 };
		if (specific >= 2 && specific <= 9) {
			pcOffset = spec2offset[specific - 2];
		} else if (flags[idx] == 2) {
			pcOffset = spec2offset.size();
		} else { // rare, but could happen
			pcOffset = 6; // use Ignus as fallback
		}

		return ieStrRef(int(table[idx]) + pcOffset);
	}
	return ieStrRef::INVALID;
}

void DisplayMessage::LoadStringRefs()
{
	// "strings" is the default table. we could, in theory, load other tables
	static const std::string stringTableName = "strings";
	if (SRefs.loadedTable != stringTableName) {
		SRefs.LoadTable(stringTableName);
	}
}

ieStrRef DisplayMessage::GetStringReference(HCStrings idx, const Scriptable* speaker)
{
	return SRefs.Get(idx, speaker);
}

bool DisplayMessage::HasStringReference(HCStrings idx)
{
	return SRefs.Get(idx, nullptr) != ieStrRef(-1);
}


DisplayMessage::DisplayMessage()
{
	LoadStringRefs();
	GUIColorNames = GetAllColors();
}








static const std::string EmptyString = "";
const std::string& DisplayMessage::GetColorName(GUIColors color) const
{
	const auto it = GUIColorNames.find(color);
	if (it != GUIColorNames.end()) {
		return it->second;
	}
	return EmptyString;
}


void DisplayMessage::DisplayString(ieStrRef stridx, GUIColors color, STRING_FLAGS flags) const
{
	DisplayString(stridx, GetColor(color), flags);
}

void DisplayMessage::DisplayString(const String& text, GUIColors color, Scriptable* target) const
{
	DisplayString(text, GetColor(color), target);
}




// String format is
// <charname> - blah blah
void DisplayMessage::DisplayConstantStringName(HCStrings stridx, GUIColors color, const Scriptable* speaker) const
{
	DisplayConstantStringName(stridx, GetColor(color), speaker);
}





void DisplayMessage::DisplayStringName(ieStrRef stridx, GUIColors color, const Scriptable* speaker, STRING_FLAGS flags) const
{
	DisplayStringName(stridx, GetColor(color), speaker, flags);
}

void DisplayMessage::DisplayStringName(String text, GUIColors color, const Scriptable* speaker) const
{
	DisplayStringName(std::move(text), GetColor(color), speaker);
}



}
