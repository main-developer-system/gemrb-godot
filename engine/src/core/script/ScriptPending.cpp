// SPDX-License-Identifier: GPL-2.0-or-later
// Placeholders for the GemRB GameScript pieces the runtime calls before they are ported:
// text actions (ParseText.cpp). Each reports itself once, and finds nothing / builds nothing.
#include "Matching.h"
#include "ScriptUnported.h"

namespace ie {

Holder<Action> GenerateAction(std::string)
{
	ReportUnported("GenerateAction");
	return nullptr;
}
Holder<Trigger> GenerateTrigger(std::string)
{
	ReportUnported("GenerateTrigger");
	return nullptr;
}

} // namespace ie
