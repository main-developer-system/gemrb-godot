// SPDX-License-Identifier: GPL-2.0-or-later
// The script engine's global state (GemRB GSUtils.cpp globals) and its start-up
// (GameScript.cpp InitializeIEScript, SetupTriggers/Actions/Objects, the BCS cache).
#pragma once

#include "GameScript.h"

#include <array>
#include <unordered_map>

namespace ie {

class GameData;
class IdsTable;

extern std::shared_ptr<IdsTable> triggersTable, actionsTable, overrideTriggersTable, overrideActionsTable, objectsTable;
extern std::array<TriggerFunction, MAX_TRIGGERS> triggers;
extern std::array<ActionFunction, MAX_ACTIONS> actions;
extern std::array<ObjectFunction, MAX_OBJECTS> objects;
extern std::array<IDSFunction, MAX_OBJECT_FIELDS> idtargets;
extern std::array<uint16_t, MAX_ACTIONS> actionflags;
extern std::array<short, MAX_TRIGGERS> triggerflags;
extern int ObjectIDSCount, DialogObjectIDSCount, MaxObjectNesting;
extern bool HasAdditionalRect, HasTriggerPoint, NoCreate, HasKaputz;
extern std::vector<ResRef> ObjectIDSTableNames, DialogObjectIDSTableNames;
extern std::vector<int> DialogObjectIDSOrder;
extern int ObjectFieldsCount, ExtraParametersCount;

// InitializeIEScript; false (with an error logged) if a critical file is missing
bool InitializeIEScript(GameData& gd);
GameData* ScriptGameData();

// GameScript::CacheScript: a parsed BCS (or BS for AI scripts), cached by name; null if
// missing or not a compiled script
std::shared_ptr<Script> LoadScript(const ResRef& name, bool aiScript = false);
// parse one compiled script from a stream (no caching)
std::shared_ptr<Script> ParseScript(DataStream& stream);

} // namespace ie
