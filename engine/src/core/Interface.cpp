// SPDX-License-Identifier: GPL-2.0-or-later
#include "Interface.h"
#include "EffectQueue.h"
#include "Store.h"
#include "DialogMgr.h"
#include "Dialog.h"
#include "script/GameScript.h"
#include "KeyMap.h"
#include "BAMFontManager.h"

#include "WorldMap.h"
#include "WorldMapMgr.h"
#include "ie_cursors.h"
#include <cstring>
#include "Variables.h"
#include "DataStream.h"
#include "ResourceSource.h"
#include "SClassID.h"
#include "TlkFile.h"

#include "GameData.h"
#include "Actor.h"
#include "Container.h"
#include "Map.h"
#include "Game.h"
#include "PathFinderScheduler.h"
#include "TileMap.h"
#include "Tables.h"
#include "GameControl.h"
#include "Tooltip.h"
#include "WindowManager.h"
#include "script/ScriptEngine.h"

#include <limits>

#include <algorithm>
#include <thread>


namespace ie {

static Interface theCore;
Interface* core = &theCore;

variables_t& Interface::GetDictionary()
{
	return gamedata->vars;
}

const variables_t& Interface::GetDictionary() const
{
	return gamedata->vars;
}

void Interface::Init(GameData& gd)
{
	gamedata = &gd;
	// for simple GUIScript access
	gamedata->vars.Set("MaxPartySize", config.MaxPartySize);
	if (gamedata->vars.Get("Cheats", 1)) {
		EnableCheatKeys(1);
	}
	for (size_t i = 0; i < size_t(GFFlags::count); ++i) {
		gameFlags[i] = gd.HasFeature(GameFlagNames[i]);
	}
	deathVarFormat = HasFeature(GFFlags::IWD2_DEATHVARFORMAT) ? "_DEAD{}" : "SPRITE_IS_DEAD{}";
	// GemRB Interface::Init: the INIConfig without its extension names the GAM and SAV files
	{
		std::string tmp = gd.IniConfig();
		GameNameResRef = ResRef(tmp.substr(0, tmp.find('.')));
	}
	if (HasFeature(GFFlags::HAS_BEASTS_INI)) {
		Log(LogLevel::Message, "Core", "Loading beasts definition File...");
		INIbeasts = MakePluginHolder<DataFileMgr>(IE_INI_CLASS_ID);
		if (!INIbeasts->Open(DataStream::OpenFile(PathJoin(config.GamePath, "beast.ini")))) {
			Log(LogLevel::Warning, "Core", "Failed to load beast definitions.");
		}
	}
	{
		const bool resdata = HasFeature(GFFlags::RESDATA_INI);
		if (resdata || HasFeature(GFFlags::SOUNDS_INI)) {
			Log(LogLevel::Message, "Core", "Loading resource data File...");
			INIresdata = MakePluginHolder<DataFileMgr>(IE_INI_CLASS_ID);
			DataStream* ds = gd.GetResourceStream(ResRef(resdata ? "resdata" : "sounds"), IE_INI_CLASS_ID);
			if (!ds || !INIresdata->Open(std::unique_ptr<DataStream> { ds })) {
				Log(LogLevel::Warning, "Core", "Failed to load resource data.");
			}
		}
	}
	calendar = std::make_unique<Calendar>();
	// Interface::LoadGemRBINI
	MaximumAbility = gd.GemRBIni().GetInt("resources", "MaximumAbility", 25);
	features.startActive = gd.HasFeature("StartActive");
	features.rules3ed = gd.HasFeature("3EdRules");
	features.pstStateFlags = gd.HasFeature("PSTStateFlags");
	features.efficientOr = gd.HasFeature("EfficientORTrigger");
	features.clearingActionOverride = gd.HasFeature("ClearingActionOverride");
	features.cutsceneAreaScripts = gd.HasFeature("CutsceneAreascripts");
	features.areaOverride = gd.HasFeature("AreaOverride");
	features.charNameIsGabber = gd.HasFeature("CharNameIsGabber");

	// Interface::Init: the path scheduler, with GemRB's default worker count
	// (InterfaceConfig DetectPathfinderThreadsCount) and main thread mode
	PathFinderScheduler::Stop();
	const unsigned int hardwareThreads = std::thread::hardware_concurrency();
	const unsigned int workerThreads = hardwareThreads > 0 ? hardwareThreads - 1 : 0;
	PathFinderScheduler::Start(uint16_t(std::clamp<unsigned int>(workerThreads, 2, 8)), "immediate");

	// Interface::Init
	if (!gd.ReadResRefTable(ResRef("defsound"), gd.defaultSounds)) {
		Log(LogLevel::Error, "Core", "Cannot find defsound.2da.");
	}
	InitAudio();
	InitItemTypes();
	ReadRandomItems();
	InitAbilityTables();
	// Interface::LoadGemRBINI: the cursor and ground circle images
	MainCursorsImage = ResRef(gd.GemRBIni().GetString("resources", "MainCursorsImage"));
	ScrollCursorBam = ResRef(gd.GemRBIni().GetString("resources", "ScrollCursorBAM"));
	TextCursorBam = ResRef(gd.GemRBIni().GetString("resources", "TextCursorBAM")); //console cursor
	TextFontResRef = ResRef(gd.GemRBIni().GetString("resources", "TextFont"));
	ButtonFontResRef = ResRef(gd.GemRBIni().GetString("resources", "ButtonFont"));
	TooltipFontResRef = ResRef(gd.GemRBIni().GetString("resources", "TooltipFont"));
	tooltipBG = ResRef(gd.GemRBIni().GetString("resources", "TooltipBack"));
	for (int size = 0; size < MAX_CIRCLE_SIZE; size++) {
		const std::string sv = gd.GemRBIni().GetString("resources", std::format("GroundCircleBAM{}", size + 1));
		if (sv.empty()) continue;
		size_t pos = sv.find('/');
		if (pos != std::string::npos) {
			GroundCircleScale[size] = atoi(sv.c_str() + pos + 1);
			GroundCircleBam[size] = ResRef(sv.substr(0, pos));
		} else {
			GroundCircleBam[size] = ResRef(sv);
		}
	}
	LoadSprites();

	if (!tooltipBG.IsEmpty() && !config.UseAsLibrary) {
		auto anim = gamedata->GetFactoryResourceAs<const AnimationFactory>(tooltipBG, IE_BAM_CLASS_ID, true);
		Log(LogLevel::Message, "Core", "Initializing Tooltips...");
		if (anim) {
			int ttMargin = gd.GemRBIni().GetInt("resources", "TooltipMargin", 10);
			int ttSpeed = gd.GemRBIni().GetInt("resources", "TooltipSpeed", 0);

			TooltipBG = std::make_unique<TooltipBackground>(anim->GetFrame(0, 0), anim->GetFrame(0, 1), anim->GetFrame(0, 2));
			TooltipBG->SetAnimationSpeed(ttSpeed);
			TooltipBG->SetMargin(ttMargin);
		}
	}

	LoadFonts();
	gamedata->PreloadColors();

	Log(LogLevel::Message, "Core", "Initializing string constants...");
	displaymsg = std::make_unique<DisplayMessage>();
	if (!ReadGameTimeTable()) {
		throw CIE("Failed to read game time table...");
	}
	if (!ReadDamageTypeTable()) {
		Log(LogLevel::Warning, "Core", "Reading damage type table...");
	}

	projServer = std::make_unique<ProjectileServer>();

	// before any game loads: a creature or the world looks up its scripts as it is read
	Log(LogLevel::Message, "Core", "Reading game script tables...");
	InitializeIEScript(gd);

	if (!config.UseAsLibrary) {
		Log(LogLevel::Message, "Core", "Initializing keymap tables...");
		keyMap = std::make_unique<KeyMap>();
		if (!keyMap->InitializeKeyMap("keymap.ini", "keymap")) {
			Log(LogLevel::Warning, "Core", "Failed to initialize keymaps.");
		}
	}

	// GemRB's start screen begins a new game with GemRB.LoadGame(None): the default game
	// (baldur.gam and the world map), so the game has the data's own version and party data.
	// The viewer starts in a game, so it is loaded here.
	// GemRB loads its plugins (the FXOpcodes initializer registers the effect opcodes)
	// before any game
	RegisterCoreOpcodes();
	RegisterIWDOpcodes();
	RegisterTormentOpcodes();
	LoadGame(nullptr, GAMVersion::GemRB);
}

WorldMap* Interface::GetWorldMap() const
{
	return GetWorldMap(game->CurrentArea);
}

WorldMap* Interface::GetWorldMap(const ResRef& area) const
{
	size_t index = worldmap->FindAndSetCurrentMap(area);
	return worldmap->GetWorldMap(index);
}

} // namespace ie

namespace ie {

int Interface::CloseCurrentContainer()
{
	UseContainer = false;
	if (!CurrentContainer) {
		return -1;
	}
	//remove empty ground piles on closeup
	CurrentContainer->GetCurrentArea()->TMap->CleanupContainer(CurrentContainer);
	CurrentContainer = nullptr;
	return 0;
}

void Interface::SetCurrentContainer(const Actor* actor, Container* arg, bool flag)
{
	//abort action if the first selected PC isn't the original actor
	if (actor != GetFirstSelectedPC(false)) {
		CurrentContainer = nullptr;
		return;
	}
	CurrentContainer = arg;
	UseContainer = flag;
}

Store* Interface::GetCurrentStore()
{
	return CurrentStore;
}

void Interface::CloseCurrentStore()
{
	gamedata->SaveStore(CurrentStore);
	CurrentStore = nullptr;
	GetDictionary().Set("BARTER_PC", 0);
}

Store* Interface::SetCurrentStore(const ResRef& resName, ieDword owner)
{
	if (CurrentStore) {
		if (CurrentStore->Name == resName) {
			return CurrentStore;
		}

		//not simply delete the old store, but save it
		CloseCurrentStore();
	}

	CurrentStore = gamedata->GetStore(resName);
	if (CurrentStore == nullptr) {
		GetDictionary().Set("BARTER_PC", 0);
		return nullptr;
	}
	// this is set when opening the store and not updated when changing PC
	GetDictionary().Set("BARTER_PC", game->GetSelectedPCSingle());
	if (owner) {
		CurrentStore->SetOwnerID(owner);
	}
	return CurrentStore;
}

ieStrRef Interface::GetRumour(const ResRef& dlgref)
{
	PluginHolder<DialogMgr> dm = GetImporter<DialogMgr>(IE_DLG_CLASS_ID);
	dm->Open(gamedata->GetResourceStream(dlgref, IE_DLG_CLASS_ID));
	Holder<Dialog> dlg = dm->GetDialog();

	if (!dlg) {
		Log(LogLevel::Error, "Interface", "Cannot load dialog: {}", dlgref);
		return ieStrRef(-1);
	}
	Scriptable* pc = game->GetSelectedPCSingle(false);

	// forcefully rerandomize
	RandomNumValue = RAND<int>();
	ieStrRef ret = ieStrRef(-1);

	int i = dlg->FindRandomState(pc);
	if (i >= 0) {
		ret = dlg->GetState(i)->StrRef;
	}
	return ret;
}

Actor* Interface::GetFirstSelectedPC(bool forced)
{
	Actor* ret = nullptr;
	int slot = 0;
	int partySize = game->GetPartySize(false);
	if (!partySize) return nullptr;

	for (int i = 0; i < partySize; i++) {
		Actor* actor = game->GetPC(i, false);
		if (!actor->IsSelected()) continue;

		if (actor->InParty < slot || !ret) {
			ret = actor;
			slot = actor->InParty;
		}
	}

	if (forced && !ret) {
		return game->FindPC(1u);
	}
	return ret;
}

Actor* Interface::GetFirstSelectedActor()
{
	if (!game->selected.empty()) {
		return game->selected[0];
	}
	return nullptr;
}

void Interface::Shutdown()
{
	// ~Interface: the windows go first; the game window takes the GameControl with it
	if (winmgr) {
		winmgr.reset();
		gamectrl = nullptr;
	}
	PathFinderScheduler::Stop();
	delete game;
	game = nullptr;
	worldmap.reset();
	ShutdownAudio();
}

int Interface::LoadSymbol(const ResRef& name)
{
	auto table = gamedata->LoadSymbol(name);
	if (!table) return -1;
	for (size_t i = 0; i < symbols.size(); ++i) {
		if (symbols[i] == table) return int(i);
	}
	symbols.push_back(std::move(table));
	return int(symbols.size()) - 1;
}


// GemRB Interface::GetString. GemRB keeps a second table (strings2, dialogf.tlk) for
// the female protagonist's text; the BG2 demo has none, so ALTREF strings read the main one.
std::string Interface::GetMBString(ieStrRef strref, STRING_FLAGS options) const
{
	STRING_FLAGS flags = STRING_FLAGS::NONE;
	if (!(options & STRING_FLAGS::STRREFOFF)) {
		flags = static_cast<STRING_FLAGS>(gamedata->vars.Get("Strref On", int32_t(0)));
	}
	if (HasFeature(GFFlags::ALL_STRINGS_TAGGED)) {
		// tagged text, bg1 and iwd don't mark them specifically, all entries are tagged
		options |= STRING_FLAGS::RESOLVE_TAGS;
	}
	if (!strings) return {};
	return strings->GetString(uint32_t(strref), UnderType(flags | options));
}

String Interface::GetString(ieStrRef strref, STRING_FLAGS options) const
{
	return StringFromUtf8(GetMBString(strref, options));
}


// InterfaceGame.cpp: a custom string goes to the override table only when it changed
ieStrRef Interface::UpdateString(ieStrRef strref, const String& text) const
{
	String current = GetString(strref, STRING_FLAGS::NONE);
	if (current != text) {
		return ieStrRef(strings->UpdateString(uint32_t(strref), MBStringFromString(text)));
	} else {
		return strref;
	}
}

String Interface::GetString(HCStrings idx, STRING_FLAGS options) const
{
	return GetString(DisplayMessage::GetStringReference(idx), options);
}

bool Interface::IsAvailable(int filetype) const
{
	switch (filetype) {
		case IE_ARE_CLASS_ID:
		case IE_CRE_CLASS_ID:
		case IE_WED_CLASS_ID:
		case IE_ITM_CLASS_ID:
		case IE_EFF_CLASS_ID:
		case IE_PRO_CLASS_ID:
			return true;
		default:
			return false;
	}
}


void Interface::LoadInitialValues(const ResRef& name, ieVarsMap& map) const
{
	// we only support PST's var.var for now
	std::string nPath = ResolveCasePath(config.GamePath, "var.var");
	auto fs = nPath.empty() ? nullptr : DataStream::OpenFile(nPath);
	if (!fs) {
		return;
	}

	char buffer[41];
	ieDword value;
	buffer[40] = 0;
	ieVariable varname;

	// first value is useless
	if (!fs->Read(buffer, 40)) return;
	if (fs->ReadDword(value) != 4) return;

	while (fs->Tell() < fs->Size()) {
		// read data
		if (!fs->Read(buffer, 40)) return;
		if (fs->ReadDword(value) != 4) return;
		// is it the type we want? if not, skip
		if (!name.BeginsWith(std::string_view(buffer, 6))) continue;
		// copy variable (types got 2 extra spaces, and the name is padded too)
		// (true = uppercase, needed for original engine save compat, see 315b8f2e)
		std::string upper(MakeVariable(std::string_view(buffer + 8, strnlen(buffer + 8, 32))).view());
		for (char& ch : upper) ch = char(std::toupper((unsigned char) ch));
		varname = upper;
		map[varname] = value;
	}
}


String StringFromTLK(std::string_view tlkview)
{
	if (core && core->strings) {
		return StringFromUtf8(core->strings->Decode(tlkview.data(), tlkview.size()));
	}
	// no table open: GemRB's default TLK encoding, ISO-8859-1, maps bytes to code points
	String out;
	out.reserve(tlkview.size());
	for (char ch : tlkview) out.push_back(char16_t(static_cast<unsigned char>(ch)));
	return out;
}

} // namespace ie

namespace ie {

// GemRB Interface.cpp's ThrowException (InterfaceRules.cpp has its own copy, file-static as there)
[[noreturn]]
static void ThrowException(const std::string& msg)
{
	FlushLogs();
	throw CIE(msg);
}

Holder<Sprite2D> Interface::GetScrollCursorSprite(orient_t orient, int spriteNum) const
{
	// map orientation to sprite frame
	orient = ReduceToHalf(orient); // there are only 8 valid directions instead of 16
	uint8_t frame = 6 - (orient / 2);
	frame = Clamp<uint8_t>(frame, 0, 7);
	return gamedata->GetBAMSprite(ScrollCursorBam, frame, spriteNum, true);
}

bool Interface::HasCurrentArea() const
{
	if (!game) return false;
	return game->GetCurrentArea() != nullptr;
}

Tooltip Interface::CreateTooltip()
{
	Font::PrintColors colors;
	colors.fg = displaymsg->GetColor(GUIColors::TOOLTIP);
	colors.bg = displaymsg->GetColor(GUIColors::TOOLTIPBG);

	return Tooltip(u"", GetFont(TooltipFontResRef), colors, std::move(TooltipBG));
}

GameControl* Interface::StartGameControl()
{
	assert(gamectrl == nullptr);

	Region screen(0, 0, config.Width, config.Height);
	gamectrl = new GameControl(screen);
	gamectrl->AssignScriptingRef(0, "GC");

	return gamectrl;
}

void Interface::LoadSprites()
{
	Log(LogLevel::Message, "Core", "Loading Cursors...");
	auto anim = gamedata->GetFactory(MainCursorsImage, true);
	size_t CursorCount = 0;
	if (anim) {
		CursorCount = anim->GetCycleCount();
		Cursors.reserve(CursorCount);
		for (size_t i = 0; i < CursorCount; i++) {
			Cursors.push_back(anim->GetFrame(0, (ieByte) i));
		}
	}
	// GemRB's non-BAM cursors (MainCursorsImage + XX images) are an EE/mod feature the BAM
	// games here do not use; they come with the image plugins

	// this is the last existing cursor type
	if (CursorCount < IE_CURSOR_WAY) {
		ThrowException(std::format("Failed to load enough cursors ({} < {}).", CursorCount, IE_CURSOR_WAY));
	}
	WindowManager::CursorMouseUp = Cursors[0];
	WindowManager::CursorMouseDown = Cursors[1];

	// Load ground circle bitmaps (PST only)
	Log(LogLevel::Message, "Core", "Loading Ground circle bitmaps...");
	for (int size = 0; size < MAX_CIRCLE_SIZE; size++) {
		if (GroundCircleBam[size].IsEmpty()) {
			continue;
		}
		anim = gamedata->GetFactory(GroundCircleBam[size]);
		if (!anim || anim->GetCycleCount() != 6) {
			// unknown type of circle anim
			ThrowException("Failed Loading Ground circle bitmaps...");
		}

		if (GroundCircleScale[size]) {
			// VideoDriver->SpriteScaleDown: PST's scaled circles come with the video port
			Log(LogLevel::Warning, "Core", "Ground circle {} is drawn unscaled until the video port", GroundCircleBam[size]);
		}
		for (int i = 0; i < 6; i++) {
			Holder<Sprite2D> sprite = anim->GetFrame(0, (ieByte) i);
			GroundCircles[size][i] = std::move(sprite);
		}
	}
}


void Interface::LoadFonts()
{
	Log(LogLevel::Message, "Core", "Loading Fonts...");
	AutoTable tab = gamedata->LoadTable("fonts");
	if (!tab) {
		throw CIE("Cannot find fonts.2da.");
	}

	// FIXME: we used to try and share like fonts
	// this only ever had a benefit when using non-bam fonts
	// it could potentially save a a few megs of space (nice for handhelds)
	// but we should re-enable this by simply letting Font instances share their atlas data

	TableMgr::index_t count = tab->GetRowCount();
	for (TableMgr::index_t row = 0; row < count; ++row) {
		const auto& rowName = tab->GetRowName(row);

		ResRef resref = tab->QueryField(rowName, "RESREF");
		const auto& font_name = tab->QueryField(rowName, "FONT_NAME");
		ieWord font_size = tab->QueryFieldUnsigned<ieWord>(rowName, "PX_SIZE"); // not available in BAM fonts.
		FontStyle font_style = (FontStyle) tab->QueryFieldSigned<int>(rowName, "STYLE"); // not available in BAM fonts.
		bool background = tab->QueryFieldSigned<int>(rowName, "BACKGRND") != 0;

		// GemRB asks the BAM or the TTF font manager (FLAGS 1 prefers BAM); TrueType fonts
		// belong to the EE games' data, the BAM manager serves the originals
		Holder<Font> fnt;
		BAMFontManager fntMgr;
		if (fntMgr.Import(*gamedata, ResRef(font_name))) fnt = fntMgr.GetFont(font_size, font_style, background);

		if (!fnt) {
			Log(LogLevel::Error, "Core", "Unable to load font resource: {} for ResRef {} (check fonts.2da)", font_name, resref);
		} else {
			fonts[resref] = std::move(fnt);

			Log(LogLevel::Message, "Core", "Loaded Font: {} for ResRef {}", font_name, resref);
		}
	}

	Log(LogLevel::Message, "Core", "Fonts Loaded...");
}

Holder<Sprite2D> Interface::GetCursorSprite() const
{
	return gamedata->GetBAMSprite(TextCursorBam, 0, 0);
}

Timer& Interface::SetTimer(const EventHandler& handler, tick_t interval, int repeats)
{
	timers.emplace_back(interval, handler, repeats);
	return timers.back();
}

void Interface::UpdateTimers(tick_t time)
{
	for (auto it = timers.begin(); it != timers.end();) {
		if (it->IsRunning()) {
			it->Update(time);
			++it;
		} else {
			it = timers.erase(it);
		}
	}
}

void Interface::ApplyTooltipDelay() const
{
	ieDword tooltipDelay = GetDictionary().Get("Tooltips", 0);

	// PST: [0, 119] -> [0, 2500]
	// everything else: [0, 10] * 10 -> [0, 2500]
	// with the highest value meaning "never"
	int delay = 0;
	if (HasFeature(GFFlags::PST_STATE_FLAGS)) {
		delay = tooltipDelay >= 119 ? std::numeric_limits<int>::max() : int(tooltipDelay * 21);
	} else {
		delay = tooltipDelay >= 100 ? std::numeric_limits<int>::max() : int(tooltipDelay * 25);
	}

	WindowManager::SetTooltipDelay(delay);
}

bool Interface::SaveConfig()
{
	return gamedata->SaveConfig();
}

std::string TLKStringFromString(const String& string)
{
	std::string newString;
	if (core && core->strings) {
		newString = core->strings->Encode(MBStringFromString(string));
	} else { // ISO-8859-1
		for (char16_t ch : string) newString.push_back(ch < 256 ? char(ch) : '?');
	}

	auto zero = newString.find('\0');
	if (zero != std::string::npos) {
		newString.resize(zero);
	}
	return newString;
}

static const char* const saved_extensions[] = { ".are", ".sto", ".wmp", ".blb", nullptr };
static const char* const saved_extensions_last[] = { ".tot", ".toh", nullptr };

//returns the priority of the file to be saved
//2 - save
//1 - save last
//0 - don't save
int Interface::SavedExtension(const path_t& filename) const
{
	size_t pos = filename.find_first_of('.');
	if (pos == path_t::npos) return 0;

	for (const auto ext : saved_extensions) {
		if (ext && !strcasecmp(ext, &filename[pos])) return 2;
	}
	for (const auto ext : saved_extensions_last) {
		if (ext && !strcasecmp(ext, &filename[pos])) return 1;
	}
	return 0;
}

} // namespace ie
