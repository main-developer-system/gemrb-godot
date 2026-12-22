// SPDX-License-Identifier: GPL-2.0-or-later
// Ports GemRB GameScript.cpp (InitializeIEScript and the Setup* functions, CacheScript,
// Condition::AddTrigger, Object::isNull/dump, Action::MakeAction), ParseBCS.cpp and the
// GSUtils.cpp globals.
#include "ScriptEngine.h"

#include "ScriptTables.h"
#include "ScriptUnported.h"

#include "../GameData.h"
#include "../Tables.h"

#include <cctype>
#include <cstring>
#include <list>
#include <mutex>
#include <set>

namespace ie {

std::shared_ptr<IdsTable> triggersTable, actionsTable, overrideTriggersTable, overrideActionsTable, objectsTable;
std::array<TriggerFunction, MAX_TRIGGERS> triggers {};
std::array<ActionFunction, MAX_ACTIONS> actions {};
std::array<ObjectFunction, MAX_OBJECTS> objects {};
std::array<IDSFunction, MAX_OBJECT_FIELDS> idtargets {};
std::array<uint16_t, MAX_ACTIONS> actionflags {};
std::array<short, MAX_TRIGGERS> triggerflags {};
int ObjectIDSCount = 7;
int DialogObjectIDSCount = 7;
int MaxObjectNesting = 5;
bool HasAdditionalRect = false;
bool HasTriggerPoint = false;
bool NoCreate = false;
bool HasKaputz = false;
std::vector<ResRef> ObjectIDSTableNames;
std::vector<int> DialogObjectIDSOrder;
std::vector<ResRef> DialogObjectIDSTableNames;
int ObjectFieldsCount = 7;
int ExtraParametersCount = 0;
int RandomNumValue;
unsigned int MAX_OPERATING_DISTANCE = 40; // a search square is 16x12 (diagonal of 20), so that's about two

static GameData* gamedata = nullptr;
GameData* ScriptGameData() { return gamedata; }

// ---- unported function bookkeeping
static std::mutex unportedLock;
static std::set<std::string> unportedCalled;
void ReportUnported(const char* name)
{
	std::lock_guard<std::mutex> g(unportedLock);
	if (unportedCalled.insert(name).second) {
		Log(LogLevel::Warning, "GameScript", "{} is not ported yet", name);
	}
}
const std::set<std::string>& UnportedCalled() { return unportedCalled; }

// ---- name lookups

template<typename L, typename L2>
static const L* FindLink(std::string_view name, const L2& names)
{
	if (name.empty()) {
		return nullptr;
	}
	auto len = std::min(name.find('('), name.length());
	for (int i = 0; names[i].Name; i++) {
		if (!strncasecmp(names[i].Name, name.data(), len)) {
			return &names[i];
		}
	}
	return nullptr;
}

static const IDSLink* FindIdentifier(const std::string& idsname)
{
	size_t len = idsname.size() + 1;
	for (int i = 0; idsnames[i].Name; i++) {
		if (!strncasecmp(idsnames[i].Name, idsname.c_str(), len)) {
			return idsnames + i;
		}
	}
	Log(LogLevel::Warning, "GameScript", "Couldn't assign ids target: {}", idsname);
	return nullptr;
}

static std::string FunctionText(const std::string& str, int value)
{
	size_t len = str.find_first_of('(');
	if (len == std::string::npos) return std::format("{} {}", value, str);
	return std::format("{} {:*^{}}", value, str, len);
}

static void LoadActionFlags(const ResRef& tableName, int flag, bool critical)
{
	auto table = gamedata->LoadSymbol(tableName);
	if (!table) {
		if (critical) Log(LogLevel::Fatal, "GameScript", "Couldn't find {} symbols!", tableName.Str());
		return;
	}
	size_t j = table->GetSize();
	while (j--) {
		int i = table->GetValueIndex(j);
		if (i >= MAX_ACTIONS) {
			Log(LogLevel::Error, "GameScript", "{} action {} ({}) is too high, ignoring", tableName.Str(), i, table->GetStringIndex(j));
			continue;
		}
		if (!actions[size_t(i)]) {
			Log(LogLevel::Warning, "GameScript", "{} action {} ({}) doesn't exist, ignoring", tableName.Str(), i, table->GetStringIndex(j));
			continue;
		}
		actionflags[size_t(i)] |= uint16_t(flag);
	}
}

template<typename L, typename F>
static void CheckSynonym(const L& names, const F& func, const std::string& idx)
{
	for (int i = 0; names[i].Name; i++) {
		if (func == names[i].Function) {
			Log(LogLevel::Debug, "GameScript", "{} is a synonym of {}", idx, names[i].Name);
			break;
		}
	}
}

static void SetupTriggers()
{
	std::list<int> missingTriggers;
	size_t max = triggersTable->GetSize();
	for (size_t j = 0; j < max; j++) {
		int i = triggersTable->GetValueIndex(j);
		const std::string& name = triggersTable->GetStringIndex(j);
		const TriggerLink* poi = FindLink<TriggerLink>(name, triggernames);

		bool wasCondition = (i & 0x4000);
		i &= 0x3fff;
		if (i >= MAX_TRIGGERS) {
			Log(LogLevel::Error, "GameScript", "Trigger {} ({}) is too high, ignoring", i, name);
			continue;
		}
		if (triggers[size_t(i)]) {
			if (poi && triggers[size_t(i)] != poi->Function) {
				Log(LogLevel::Warning, "GameScript", "{} is in collision with {}", name, FunctionText(poi->Name, i));
			}
			continue; // we already found an alternative
		}
		if (poi == nullptr) {
			// missing trigger which might be resolved later
			triggers[size_t(i)] = nullptr;
			triggerflags[size_t(i)] = 0;
			missingTriggers.push_back(int(j));
			continue;
		}
		triggers[size_t(i)] = poi->Function;
		triggerflags[size_t(i)] = poi->Flags;
		if (wasCondition) triggerflags[size_t(i)] |= TF_CONDITION;
		if (name.find("o:") != std::string::npos) triggerflags[size_t(i)] |= TF_HAS_OBJECT;
	}
	for (int j : missingTriggers) {
		int ii = triggersTable->GetValueIndex(size_t(j)) & 0x3fff;
		if (ii >= MAX_TRIGGERS) continue;
		if (auto f = triggers[size_t(ii)]) {
			CheckSynonym(triggernames, f, triggersTable->GetStringIndex(size_t(j)));
			continue;
		}
		Log(LogLevel::Warning, "GameScript", "Couldn't assign function to trigger: {}",
		    FunctionText(triggersTable->GetStringIndex(size_t(j)), triggersTable->GetValueIndex(size_t(j))));
	}
}

static void SetupActions()
{
	std::list<int> missingActions;
	size_t max = actionsTable->GetSize();
	for (size_t j = 0; j < max; j++) {
		int i = actionsTable->GetValueIndex(j);
		const std::string& name = actionsTable->GetStringIndex(j);
		if (i >= MAX_ACTIONS) {
			Log(LogLevel::Error, "GameScript", "action {} ({}) is too high, ignoring", i, name);
			continue;
		}
		const ActionLink* poi = FindLink<ActionLink>(name, actionnames);
		if (actions[size_t(i)]) {
			if (poi && actions[size_t(i)] != poi->Function) {
				Log(LogLevel::Warning, "GameScript", "{} is in collision with {}", name, FunctionText(name, i));
			}
			continue; // we already found an alternative
		}
		if (poi == nullptr) {
			actions[size_t(i)] = nullptr;
			actionflags[size_t(i)] = 0;
			missingActions.push_back(int(j));
			continue;
		}
		actions[size_t(i)] = poi->Function;
		actionflags[size_t(i)] = poi->Flags;
		if (name.find("o:") != std::string::npos) actionflags[size_t(i)] |= AF_HAS_OBJECT;
	}
	for (int j : missingActions) {
		int ii = actionsTable->GetValueIndex(size_t(j));
		if (ii >= MAX_ACTIONS) continue;
		if (auto f = actions[size_t(ii)]) {
			CheckSynonym(actionnames, f, actionsTable->GetStringIndex(size_t(j)));
			continue;
		}
		Log(LogLevel::Warning, "GameScript", "Couldn't assign function to action: {}",
		    FunctionText(actionsTable->GetStringIndex(size_t(j)), ii));
	}
}

static void SetupObjects()
{
	std::list<size_t> missingObjects;
	size_t j = objectsTable->GetSize();
	while (j--) {
		int i = objectsTable->GetValueIndex(j);
		const std::string& name = objectsTable->GetStringIndex(j);
		if (i >= MAX_OBJECTS) {
			Log(LogLevel::Error, "GameScript", "object {} ({}) is too high, ignoring", i, name);
			continue;
		}
		const ObjectLink* poi = FindLink<ObjectLink>(name, objectnames);
		if (objects[size_t(i)]) {
			if (poi && objects[size_t(i)] != poi->Function) {
				Log(LogLevel::Warning, "GameScript", "{} is in collision with {}", name, FunctionText(name, i));
			}
			continue;
		}
		if (poi == nullptr) {
			objects[size_t(i)] = nullptr;
			missingObjects.push_back(j);
		} else {
			objects[size_t(i)] = poi->Function;
		}
	}
	for (size_t jj : missingObjects) {
		int ii = objectsTable->GetValueIndex(jj);
		if (ii >= MAX_OBJECTS) continue;
		if (auto f = objects[size_t(ii)]) {
			CheckSynonym(objectnames, f, objectsTable->GetStringIndex(jj));
			continue;
		}
		Log(LogLevel::Warning, "GameScript", "Couldn't assign function to object: {}", FunctionText(objectsTable->GetStringIndex(jj), ii));
	}
}

static void SetupOverrideActions()
{
	size_t max = overrideActionsTable->GetSize();
	for (size_t j = 0; j < max; j++) {
		int i = overrideActionsTable->GetValueIndex(j);
		const std::string& name = overrideActionsTable->GetStringIndex(j);
		if (i >= MAX_ACTIONS) {
			Log(LogLevel::Error, "GameScript", "action {} ({}) is too high, ignoring", i, name);
			continue;
		}
		const ActionLink* poi = FindLink<ActionLink>(name, actionnames);
		if (!poi) continue;
		const size_t k = size_t(i);
		if (actions[k] && (actions[k] != poi->Function || (actionflags[k] & AF_FILE_MASK) != (poi->Flags & AF_FILE_MASK))) {
			Log(LogLevel::Message, "GameScript", "{} overrides existing action {}", name, i);
		} else if (!actions[k]) {
			// add it to the main symbol table, so also lookups in actionsTable can find it
			actionsTable->AddSymbol(name, i);
		}
		actions[k] = poi->Function;
		actionflags[k] = poi->Flags;
		if (name.find("o:") != std::string::npos) actionflags[k] |= AF_HAS_OBJECT;
	}
}

static void SetupOverrideTriggers()
{
	size_t max = overrideTriggersTable->GetSize();
	for (size_t j = 0; j < max; j++) {
		int i = overrideTriggersTable->GetValueIndex(j);
		int triggerID = i;
		bool wasCondition = (i & 0x4000);
		i &= 0x3fff;
		const auto& trName = overrideTriggersTable->GetStringIndex(j);
		if (i >= MAX_TRIGGERS) {
			Log(LogLevel::Error, "GameScript", "Trigger {} ({}) is too high, ignoring", i, trName);
			continue;
		}
		const TriggerLink* poi = FindLink<TriggerLink>(trName, triggernames);
		if (!poi) continue;
		const size_t k = size_t(i);
		short tf = short(poi->Flags | (wasCondition ? TF_CONDITION : 0));
		if (triggers[k] && (triggers[k] != poi->Function || triggerflags[k] != tf)) {
			Log(LogLevel::Message, "GameScript", "{} overrides existing trigger {}", trName, i);
		} else if (!triggers[k]) {
			triggersTable->AddSymbol(trName, triggerID);
		}
		triggers[k] = poi->Function;
		triggerflags[k] = tf;
		if (trName.find("o:") != std::string::npos) triggerflags[k] |= TF_HAS_OBJECT;
	}
}

static void SetupSavedTriggers()
{
	auto saved = gamedata->LoadSymbol(ResRef("svtriobj"));
	if (!saved) {
		// leaving this as not strictly necessary, for now
		Log(LogLevel::Warning, "GameScript", "Couldn't find saved trigger symbols!");
		return;
	}
	size_t j = saved->GetSize();
	while (j--) {
		int i = saved->GetValueIndex(j) & 0x3fff;
		if (i >= MAX_TRIGGERS || !triggers[size_t(i)]) continue;
		triggerflags[size_t(i)] |= TF_SAVED;
	}
}

static bool InitializeObjectIDS(const Table2DA& objNameTable)
{
	auto idsRow = objNameTable.GetRowIndex("OBJECT_IDS_COUNT");
	ObjectIDSCount = atoi(objNameTable.QueryField(idsRow, 0).c_str());
	if (ObjectIDSCount < 0 || ObjectIDSCount > MAX_OBJECT_FIELDS) {
		Log(LogLevel::Fatal, "GameScript", "The IDS Count shouldn't be more than 10!");
		return false;
	}
	ObjectIDSTableNames.resize(size_t(ObjectIDSCount));
	for (int i = 0; i < ObjectIDSCount; i++) {
		const std::string& idsName = objNameTable.QueryField(idsRow, Table2DA::index_t(i + 1));
		const IDSLink* poi = FindIdentifier(idsName);
		idtargets[size_t(i)] = poi ? poi->Function : nullptr;
		ObjectIDSTableNames[size_t(i)] = ResRef(idsName);
	}
	auto dataCol = objNameTable.GetColumnIndex("DATA");
	auto field = [&](const char* row) { return atoi(objNameTable.QueryField(objNameTable.GetRowIndex(row), dataCol).c_str()); };
	MaxObjectNesting = field("MAX_OBJECT_NESTING");
	if (MaxObjectNesting < 0 || MaxObjectNesting > MAX_NESTING) {
		Log(LogLevel::Fatal, "GameScript", "The Object Nesting Count shouldn't be more than 5!");
		return false;
	}
	HasAdditionalRect = field("ADDITIONAL_RECT") != 0;
	ExtraParametersCount = field("EXTRA_PARAMETERS_COUNT");
	HasTriggerPoint = field("TRIGGER_POINT") != 0;
	ObjectFieldsCount = ObjectIDSCount - ExtraParametersCount;
	return true;
}

// IWD2 parses object selectors in differing orders for dialogs (text) and BCS (compiled)
static void InitializeDialogObjectIDS(const Table2DA& objNameTable)
{
	auto idsRow = objNameTable.GetRowIndex("DIALOG_IDS_COUNT");
	if (idsRow != Table2DA::npos) {
		DialogObjectIDSCount = atoi(objNameTable.QueryField(idsRow, 0).c_str());
		DialogObjectIDSTableNames.resize(size_t(DialogObjectIDSCount));
		for (int i = 0; i < DialogObjectIDSCount; i++) {
			DialogObjectIDSTableNames[size_t(i)] = ResRef(objNameTable.QueryField(idsRow, Table2DA::index_t(i + 1)));
		}
	} else {
		DialogObjectIDSCount = ObjectIDSCount;
		DialogObjectIDSTableNames = ObjectIDSTableNames;
	}
	auto orderRow = objNameTable.GetRowIndex("DIALOG_IDS_ORDER");
	DialogObjectIDSOrder.resize(size_t(DialogObjectIDSCount));
	for (int i = 0; i < DialogObjectIDSCount; i++) {
		DialogObjectIDSOrder[size_t(i)] = orderRow != Table2DA::npos ? atoi(objNameTable.QueryField(orderRow, Table2DA::index_t(i + 1)).c_str()) - 1 : i;
	}
}

bool InitializeIEScript(GameData& gd)
{
	gamedata = &gd;
	triggers.fill(nullptr);
	actions.fill(nullptr);
	objects.fill(nullptr);
	actionflags.fill(0);
	triggerflags.fill(0);

	NoCreate = gd.HasFeature("NoNewVariables");
	HasKaputz = gd.HasFeature("HasKaputz");
	if (gd.HasFeature("AreaOverride")) {
		MAX_OPERATING_DISTANCE = 40 * 3;
	}

	triggersTable = gd.LoadSymbol(ResRef("trigger"));
	actionsTable = gd.LoadSymbol(ResRef("action"));
	objectsTable = gd.LoadSymbol(ResRef("object"));
	overrideActionsTable = gd.LoadSymbol(ResRef("gemact"));
	overrideTriggersTable = gd.LoadSymbol(ResRef("gemtrig"));
	auto objNameTable = gd.LoadTable(ResRef("script"));
	if (!triggersTable || !actionsTable || !objectsTable || !objNameTable) {
		Log(LogLevel::Fatal, "GameScript", "A critical scripting file is missing!");
		return false;
	}

	if (!InitializeObjectIDS(*objNameTable)) return false;
	InitializeDialogObjectIDS(*objNameTable);

	SetupTriggers();
	SetupActions();
	if (overrideActionsTable) SetupOverrideActions();
	if (overrideTriggersTable) SetupOverrideTriggers();
	SetupObjects();

	if (gd.Exists(ResRef("dlginst"), RES_IDS, true)) {
		LoadActionFlags(ResRef("dlginst"), AF_DLG_INSTANT, true);
		LoadActionFlags(ResRef("scrinst"), AF_SCR_INSTANT, true);
	} else {
		LoadActionFlags(ResRef("instant"), AF_INSTANT, true);
	}
	LoadActionFlags(ResRef("actsleep"), AF_SLEEP, false);
	LoadActionFlags(ResRef("chase"), AF_CHASE, false);

	SetupSavedTriggers();
	return true;
}

// ---- script objects

void Condition::AddTrigger(Holder<Trigger> trigger, Holder<Object>& nextTriggerObject)
{
	// NextTriggerObject: the object the next trigger is evaluated for; not a trigger itself
	if (triggerflags[trigger->triggerID] & TF_NEXT_OBJECT) {
		nextTriggerObject = trigger->objectParameter;
		return;
	}
	if (nextTriggerObject) {
		trigger->senderObject = std::move(nextTriggerObject);
	}
	triggers.push_back(std::move(trigger));
}

bool Object::isNull() const
{
	if (objectName[0] != 0) return false;
	if (objectFilters[0]) return false;
	for (int i = 0; i < ObjectFieldsCount; i++) {
		if (objectFields[i]) return false;
	}
	return true;
}

std::string Object::dump(bool print) const
{
	std::string buffer;
	if (objectName[0]) {
		buffer = std::format("Object: {}\n", objectName);
		return buffer;
	}
	buffer = "IDS Targeting: ";
	for (auto f : objectFields) buffer += std::format("{} ", f);
	buffer += "\nFilters: ";
	for (auto f : objectFilters) buffer += std::format("{} ", f);
	buffer += "\n";
	if (print) Log(LogLevel::Debug, "GameScript", "{}", buffer);
	return buffer;
}

Holder<Action> Action::MakeAction() noexcept
{
	return Holder<Action>(new Action);
}

// ---- ParseBCS.cpp

static int ParseInt(const char*& src)
{
	char number[33];
	char* tmp = number;
	int i = 1;
	while (isdigit((unsigned char) *src) || *src == '-') {
		if (i == 33) {
			Log(LogLevel::Error, "GameScript", "Truncating too big integer!");
			break;
		}
		*tmp++ = *src++;
		i++;
	}
	*tmp = 0;
	if (*src) src++;
	return atoi(number);
}

static void ParseString(const char*& src, std::string& out)
{
	out.clear();
	while (*src != '"' && *src) out += *src++;
	if (*src) src++;
}

static std::string Lower(std::string s)
{
	for (auto& c : s) c = char(tolower((unsigned char) c));
	return s;
}

static Holder<Object> DecodeObject(const std::string& line)
{
	const char* cursor = line.c_str();
	Holder<Object> oB = MakeHolder<Object>();
	for (int i = 0; i < ObjectFieldsCount; i++) {
		oB->objectFields[i] = ParseInt(cursor);
	}
	for (int i = 0; i < MaxObjectNesting; i++) {
		oB->objectFilters[i] = ParseInt(cursor);
	}
	// iwd tolerates the missing rectangle, so we do so too
	if (HasAdditionalRect && (*cursor == '[')) {
		cursor++; // skip [
		int tmp[4];
		for (int& i : tmp) i = ParseInt(cursor);
		oB->objectRect = Region(tmp[0], tmp[1], tmp[2] - tmp[0], tmp[3] - tmp[1]);
		if (*cursor == ' ') cursor++;
	}
	if (*cursor == '"') cursor++;
	std::string name;
	ParseString(cursor, name);
	oB->objectName = name;
	// HACK for iwd2 AddExperiencePartyCR
	if (oB->objectName == "0.0.0.0 ") {
		oB->objectName.Reset();
	}
	if (*cursor == '"') cursor++;
	// this seems to be needed too
	if (ExtraParametersCount && *cursor) cursor++;
	for (int i = 0; i < ExtraParametersCount; i++) {
		oB->objectFields[i + ObjectFieldsCount] = ParseInt(cursor);
	}
	if (*cursor != 'O' || *(cursor + 1) != 'B') {
		Log(LogLevel::Warning, "GameScript", "Got confused parsing object line: {}", line);
	}
	// let the object realize it has no future (in case of null objects)
	if (oB->isNull()) return nullptr;
	return oB;
}

// the two quoted strings of a trigger or action line ("..." "...")
static void QuotedPair(const char* p, StringParam& s0, StringParam& s1)
{
	std::string a, b;
	if ((p = strchr(p, '"'))) {
		ParseString(++p, a);
		if ((p = strchr(p, '"'))) ParseString(++p, b);
	}
	s0 = Lower(a);
	s1 = Lower(b);
}

static Holder<Trigger> ReadTrigger(DataStream& stream)
{
	std::string line;
	stream.ReadLine(line);
	if (line.compare(0, 2, "TR") != 0) return nullptr;

	stream.ReadLine(line);
	Holder<Trigger> tR = MakeHolder<Trigger>();
	unsigned short id = 0;
	// this exists only in PST?
	if (HasTriggerPoint) {
		sscanf(line.data(), "%hu %d %d %d %d [%d,%d]", &id, &tR->int0Parameter, &tR->flags,
		       &tR->int1Parameter, &tR->int2Parameter, &tR->pointParameter.x, &tR->pointParameter.y);
	} else {
		sscanf(line.data(), "%hu %d %d %d %d", &id, &tR->int0Parameter, &tR->flags, &tR->int1Parameter, &tR->int2Parameter);
	}
	QuotedPair(line.c_str(), tR->string0Parameter, tR->string1Parameter);
	tR->triggerID = id & 0x3fff;

	stream.ReadLine(line);
	tR->objectParameter = DecodeObject(line);
	stream.ReadLine(line);

	// too high for triggerflags: a corrupt script or one built against another trigger.ids
	if (tR->triggerID >= MAX_TRIGGERS) {
		Log(LogLevel::Error, "GameScript", "Invalid script trigger ID {}!", tR->triggerID);
		return nullptr;
	}
	if (triggerflags[tR->triggerID] & TF_HAS_OBJECT && !tR->objectParameter) tR->flags |= TF_MISSING_OBJECT;
	tR->flags |= TF_PRECOMPILED;
	return tR;
}

static Holder<Condition> ReadCondition(DataStream& stream)
{
	std::string line;
	stream.ReadLine(line, 10);
	if (line.compare(0, 2, "CO") != 0) return nullptr;

	auto cO = MakeHolder<Condition>();
	Holder<Object> triggerer;
	while (Holder<Trigger> tR = ReadTrigger(stream)) {
		cO->AddTrigger(std::move(tR), triggerer);
	}
	if (triggerer) {
		Log(LogLevel::Warning, "GameScript", "Condition ends with NextTriggerObject, ignoring it.");
	}
	return cO;
}

static Holder<Response> ReadResponse(DataStream& stream)
{
	std::string line;
	stream.ReadLine(line);
	if (line.compare(0, 2, "RE") != 0) return nullptr;

	auto rE = MakeHolder<Response>();
	stream.ReadLine(line, 1024);
	char* poi;
	rE->weight = uint8_t(strtoul(line.c_str(), &poi, 10));
	if (strncmp(poi, "AC", 2) != 0) return rE;

	while (true) {
		Holder<Action> aC = Action::MakeAction();
		stream.ReadLine(line, 1024);
		aC->actionID = uint16_t(strtoul(line.c_str(), nullptr, 10));
		for (int i = 0; i < 3; i++) {
			stream.ReadLine(line, 1024);
			aC->objects[size_t(i)] = DecodeObject(line);
			if (i != 2) stream.ReadLine(line, 1024);
		}
		stream.ReadLine(line);
		sscanf(line.data(), "%d %d %d %d %d", &aC->int0Parameter, &aC->pointParameter.x, &aC->pointParameter.y,
		       &aC->int1Parameter, &aC->int2Parameter);
		QuotedPair(line.c_str(), aC->string0Parameter, aC->string1Parameter);
		if (aC->actionID >= MAX_ACTIONS) {
			aC->actionID = 0;
			Log(LogLevel::Error, "GameScript", "Invalid script action ID!");
		} else if (actionflags[aC->actionID] & AF_SCRIPTLEVEL) {
			// set at run time, since the same script may be loaded into different slots
			aC->int0Parameter = -1;
		}
		if (actionflags[aC->actionID] & AF_HAS_OBJECT && !aC->objects[0] && !aC->objects[1]) {
			aC->flags |= ACF_MISSING_OBJECT;
		}
		aC->flags |= ACF_PRECOMPILED;
		rE->actions.push_back(std::move(aC));

		if (!stream.ReadLine(line) || line.compare(0, 2, "RE") == 0) break;
	}
	return rE;
}

static Holder<ResponseSet> ReadResponseSet(DataStream& stream)
{
	std::string line;
	stream.ReadLine(line, 10);
	if (line.compare(0, 2, "RS") != 0) return nullptr;
	auto rS = MakeHolder<ResponseSet>();
	while (auto rE = ReadResponse(stream)) rS->responses.push_back(std::move(rE));
	return rS;
}

static Holder<ResponseBlock> ReadResponseBlock(DataStream& stream)
{
	std::string line;
	stream.ReadLine(line, 10);
	if (line.compare(0, 2, "CR") != 0) return nullptr;

	// a missing section leaves the rest of the stream out of step,
	// so returning null also stops reading the script
	Holder<Condition> condition = ReadCondition(stream);
	if (!condition) {
		Log(LogLevel::Error, "GameScript", "Script block without a condition, ignoring it and the rest of the script!");
		return nullptr;
	}
	Holder<ResponseSet> responseSet = ReadResponseSet(stream);
	if (!responseSet) {
		Log(LogLevel::Error, "GameScript", "Script block without a response set, ignoring it and the rest of the script!");
		return nullptr;
	}
	if (!stream.ReadLine(line, 10) || line.compare(0, 2, "CR") != 0) {
		Log(LogLevel::Error, "GameScript", "Script block truncated or not closed, ignoring it and the rest of the script!");
		return nullptr;
	}
	auto rB = MakeHolder<ResponseBlock>();
	rB->condition = std::move(condition);
	rB->responseSet = std::move(responseSet);
	return rB;
}

std::shared_ptr<Script> ParseScript(DataStream& stream)
{
	std::string line;
	stream.ReadLine(line, 10);
	if (line.compare(0, 2, "SC") != 0) {
		Log(LogLevel::Warning, "GameScript", "Not a Compiled Script file");
		return nullptr;
	}
	auto script = std::make_shared<Script>();
	while (auto rB = ReadResponseBlock(stream)) script->responseBlocks.push_back(std::move(rB));
	return script;
}

static std::mutex cacheLock;
static std::unordered_map<uint64_t, std::shared_ptr<Script>> bcsCache[2];

std::shared_ptr<Script> LoadScript(const ResRef& name, bool aiScript)
{
	if (name.IsEmpty()) return nullptr;
	if (!gamedata) {
		Log(LogLevel::Error, "GameScript", std::string("Script asked for before the script engine started: ") + name.c_str());
		return nullptr;
	}
	std::lock_guard<std::mutex> g(cacheLock);
	auto& cache = bcsCache[aiScript];
	auto it = cache.find(name.Key());
	if (it != cache.end()) return it->second;
	std::shared_ptr<Script> script;
	if (auto stream = gamedata->RM().Get(name, aiScript ? RES_BS : RES_BCS)) {
		script = ParseScript(*stream);
	}
	if (script) cache[name.Key()] = script; // GemRB caches only scripts that parsed
	return script;
}

} // namespace ie
