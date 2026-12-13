// SPDX-License-Identifier: GPL-2.0-or-later
// Placeholders for the GemRB GameScript pieces the runtime calls before they are ported:
// object matching (Matching.cpp, Objects.cpp, Targets.cpp) and text actions
// (ParseText.cpp). Each reports itself once, and finds nothing / builds nothing.
#include "Matching.h"
#include "ScriptUnported.h"

namespace ie {

Scriptable* GetScriptableFromObject(Scriptable*, const Object*, int, bool)
{
	ReportUnported("GetScriptableFromObject");
	return nullptr;
}
Scriptable* GetScriptableFromObject(Scriptable* Sender, const Trigger* parameters, int gaFlags)
{
	return GetScriptableFromObject(Sender, parameters->objectParameter.get(), gaFlags);
}
Scriptable* GetScriptableFromObject(Scriptable* Sender, const Holder<Action>& parameters, int gaFlags)
{
	return GetScriptableFromObject(Sender, parameters->objects[1].get(), gaFlags);
}
Scriptable* GetScriptableFromObject2(Scriptable* Sender, const Holder<Action>& parameters, int gaFlags)
{
	return GetScriptableFromObject(Sender, parameters->objects[2].get(), gaFlags);
}
bool MatchActor(const Scriptable*, ieDword, const Object*)
{
	ReportUnported("MatchActor");
	return false;
}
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
