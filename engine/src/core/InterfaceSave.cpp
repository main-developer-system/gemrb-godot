// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Interface.cpp: the token lookup and the parts that write a saved game
// (SwapoutArea, WriteGame, WriteWorldMap, CompressSave).
#include "Interface.h"
#include "MusicMgr.h"
#include "ScriptEngine.h"
#include "TlkFile.h"

#include "ArchiveImporter.h"
#include "FileStream.h"
#include "Log.h"
#include "Map.h"
#include "MapMgr.h"
#include "SClassID.h"
#include "SaveGameMgr.h"
#include "VFS.h"
#include "WorldMap.h"
#include "WorldMapMgr.h"
#include "globals.h"

#include <chrono>

namespace ie {

const String& Interface::GetToken(const ieVariable& key, const String& fallback) const
{
	auto lookup = tokens.find(key);
	if (lookup != tokens.cend()) {
		return lookup->second;
	}

	return fallback;
}

// dealing with saved games
int Interface::SwapoutArea(Map* map) const
{
	auto RemoveFromCache = [&](const ResRef& resref, SClass_ID classID) {
		path_t filename = PathJoinExt(config.CachePath, resref.Str(), TypeExt(uint16_t(classID)));
		UnlinkFile(filename);
	};

	//refuse to save ambush areas, for example
	if (map->AreaFlags & AF_NOSAVE) {
		Log(LogLevel::Debug, "Core", "Not saving area {}",
		    map->GetScriptName());
		RemoveFromCache(map->GetScriptRef(), IE_ARE_CLASS_ID);
		return 0;
	}

	auto mm = GetImporter<MapMgr>(IE_ARE_CLASS_ID);
	if (mm == nullptr) {
		return -1;
	}
	int size = mm->GetStoredFileSize(map);
	if (size > 0) {
		//created streams are always autofree (close file on destruct)
		//this one will be destructed when we return from here
		FileStream str;

		str.Create(map->GetScriptRef().Str(), IE_ARE_CLASS_ID);
		int ret = mm->PutArea(&str, map);
		if (ret != GEM_OK) {
			Log(LogLevel::Warning, "Core", "Area removed: {}",
			    map->GetScriptName());
			RemoveFromCache(map->GetScriptRef(), IE_ARE_CLASS_ID);
		}
	} else {
		Log(LogLevel::Warning, "Core", "Area removed: {}",
		    map->GetScriptName());
		RemoveFromCache(map->GetScriptRef(), IE_ARE_CLASS_ID);
	}
	//make sure the stream isn't connected to sm, or it will be double freed
	return 0;
}

int Interface::WriteGame(const path_t& folder)
{
	PluginHolder<SaveGameMgr> gm = GetImporter<SaveGameMgr>(IE_GAM_CLASS_ID);
	if (gm == nullptr) {
		return -1;
	}

	int size = gm->GetStoredFileSize(game);
	if (size > 0) {
		//created streams are always autofree (close file on destruct)
		//this one will be destructed when we return from here
		FileStream str;

		str.Create(folder, GameNameResRef.Str(), IE_GAM_CLASS_ID);
		int ret = gm->PutGame(&str, game);
		if (ret < 0) {
			Log(LogLevel::Warning, "Core", "Game cannot be saved: {}", folder);
			return -1;
		}
	} else {
		Log(LogLevel::Warning, "Core", "Internal error, game cannot be saved: {}", folder);
		return -1;
	}
	return 0;
}

int Interface::WriteWorldMap(const path_t& folder)
{
	PluginHolder<WorldMapMgr> wmm = MakePluginHolder<WorldMapMgr>(IE_WMP_CLASS_ID);
	if (wmm == nullptr) {
		return -1;
	}

	if (!WorldMapName[1].IsEmpty()) {
		worldmap->SetSingle(false);
	}

	int size1 = wmm->GetStoredFileSize(worldmap.get(), 0);
	int size2 = 1; //just a dummy value

	//if size is 0 for the first worldmap, then there is a problem
	if (!worldmap->IsSingle() && (size1 > 0)) {
		size2 = wmm->GetStoredFileSize(worldmap.get(), 1);
	}

	int ret = 0;
	if ((size1 < 0) || (size2 < 0)) {
		ret = -1;
	} else {
		//created streams are always autofree (close file on destruct)
		//this one will be destructed when we return from here
		FileStream str1;
		FileStream str2;

		str1.Create(folder, WorldMapName[0].Str(), IE_WMP_CLASS_ID);
		if (!worldmap->IsSingle()) {
			str2.Create(folder, WorldMapName[1].Str(), IE_WMP_CLASS_ID);
		}
		ret = wmm->PutWorldMap(&str1, &str2, worldmap.get());
	}
	if (ret < 0) {
		Log(LogLevel::Warning, "Core", "Internal error, worldmap cannot be saved: {}", folder);
		return -1;
	}
	return 0;
}

static bool IsBlobSaveItem(const path_t& path)
{
	auto areExt = path.find(".blb");
	auto pathLength = path.length();
	return areExt != path_t::npos && areExt == pathLength - 4;
}

int Interface::CompressSave(const path_t& folder, bool overrideRunning)
{
	FileStream str;

	// SAV's class id is past our 16-bit type ids: the extension is given directly
	str.Create(PathJoinExt(folder, GameNameResRef.Str(), "sav"));
	DirectoryIterator dir(config.CachePath);
	if (!dir) {
		return GEM_ERROR;
	}
	PluginHolder<ArchiveImporter> ai = MakePluginHolder<ArchiveImporter>(IE_SAV_CLASS_ID);
	ai->CreateArchive(&str);

	auto startTime = std::chrono::steady_clock::now();
	// If we override the savegame we are running to fetch AREs from, it has already dumped
	// itself as "ares.blb" into the cache folder. Otherwise, just copy directly.
	if (!overrideRunning && saveGameAREExtractor.copyRetainedAREs(&str) == GEM_ERROR) {
		Log(LogLevel::Error, "Interface", "Failed to copy ARE files into new save game.");
		return GEM_ERROR;
	}

	dir.SetFlags(DirectoryIterator::Files);
	//.tot and .toh should be saved last, because they are updated when an .are is saved
	int priority = 2;
	while (priority) {
		do {
			const path_t& name = dir.GetName();
			if (SavedExtension(name) == priority) {
				path_t dtmp = dir.GetFullPath();
				std::unique_ptr<FileStream> fs(FileStream::OpenFile(dtmp));
				if (!fs) {
					Log(LogLevel::Error, "Interface", "Failed to open \"{}\".", dtmp);
					continue;
				}
				fs->filename = name;

				if (IsBlobSaveItem(dtmp)) {
					if (overrideRunning) {
						saveGameAREExtractor.updateSaveGame(str.GetPos());
						ai->AddToSaveGameCompressed(&str, fs.get());
					}
				} else {
					ai->AddToSaveGame(&str, fs.get());
				}
			}
		} while (++dir);
		//reopen list for the second round
		priority--;
		if (priority > 0) {
			dir.Rewind();
		}
	}

	auto endTime = std::chrono::steady_clock::now();
	Log(LogLevel::Warning, "Core", "{} ms (compressing SAV file)", std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime).count());
	return GEM_OK;
}


void Interface::QuitGame(int BackToMain)
{
	SetCutSceneMode(false);

	//shutting down ingame music
	//(do it before deleting the game)
	if (auto music = GetMusicMgr()) {
		music->HardEnd();
	}
	// stop any ambients which are still enqueued
	if (musicLoop) {
		GetAmbientManager().Deactivate();
		musicLoop->Stop(); // also kill sounds
	}
	//delete game, worldmap
	delete game;
	game = nullptr;
	worldmap.reset();

	if (BackToMain) {
		// SetNextScript("Start"): the start screen is not ported yet
		GetGUIScriptEngine()->RunFunction("Start", "OnLoad");
	}
	// GSUpdate(true): GemRB's script update forcing has no counterpart here
}

void Interface::SetupLoadGame(Holder<SaveGame> sg, GAMVersion verOverride)
{
	gameToLoad.save = std::move(sg);
	gameToLoad.versionOverride = verOverride;
	QuitFlag |= QF_LOADGAME;
}

void Interface::LoadGame(Holder<SaveGame> sg, GAMVersion verOverride)
{
	// This function has rather painful error handling,
	// as it should swap all the objects or none at all
	// and the loading can fail for various reasons

	gamedata->SaveAllStores();
	if (strings) strings->CloseAux();
	tokens.clear(); //clearing the token dictionary

	// calendar = std::make_unique<Calendar>(): the calendar is read when asked for here

	DataStream* gamStr = nullptr;
	DataStream* savStr = nullptr;
	DataStream* wmpStr1 = nullptr;
	DataStream* wmpStr2 = nullptr;

	std::unique_ptr<Game> newGame;
	std::unique_ptr<WorldMapArray> newWorldmap;

	auto cleanup = [&]() {
		// Something went wrong, so try to clean after itself
		delete wmpStr1;
		delete wmpStr2;
		delete savStr;

		error("Core", "Unable to load game.");
	};

	LoadProgress(10);
	if (!config.KeepCache) DelTree(config.CachePath, true);
	LoadProgress(15);

	saveGameAREExtractor = SaveGameAREExtractor(sg);

	PluginHolder<SaveGameMgr> gamMgr;
	PluginHolder<WorldMapMgr> wmpMgr = MakePluginHolder<WorldMapMgr>(IE_WMP_CLASS_ID);

	if (sg == nullptr) {
		//Load the Default Game
		gamStr = gamedata->GetResourceStream(GameNameResRef, IE_GAM_CLASS_ID);
		savStr = nullptr;
		wmpStr1 = gamedata->GetResourceStream(WorldMapName[0], IE_WMP_CLASS_ID);
		if (!WorldMapName[1].IsEmpty()) {
			wmpStr2 = gamedata->GetResourceStream(WorldMapName[1], IE_WMP_CLASS_ID);
		}
	} else {
		gamStr = sg->GetGame();
		savStr = sg->GetSave();

		// extract the save early for ees, since they moved the wmp inside
		if (HasFeature(GFFlags::HAS_EE_EFFECTS)) {
			PluginHolder<ArchiveImporter> ai = MakePluginHolder<ArchiveImporter>(IE_SAV_CLASS_ID);
			if (ai && ai->DecompressSaveGame(savStr, saveGameAREExtractor) != GEM_OK) {
				return cleanup();
			}
			delete savStr;
			savStr = nullptr;
			wmpStr1 = gamedata->GetResourceStream(WorldMapName[0], IE_WMP_CLASS_ID, true);
		} else {
			wmpStr1 = sg->GetWmap(0);
		}

		if (!WorldMapName[1].IsEmpty()) { // TODO: ee
			wmpStr2 = sg->GetWmap(1);
			if (!wmpStr2) {
				//upgrade an IWD game to HOW
				wmpStr2 = gamedata->GetResourceStream(WorldMapName[1], IE_WMP_CLASS_ID);
			}
		}
	}

	if (!gamStr || !(wmpStr1 || wmpStr2)) {
		return cleanup();
	}

	// Load GAM file
	gamMgr = GetImporter<SaveGameMgr>(IE_GAM_CLASS_ID, gamStr);
	if (!gamMgr) return cleanup();

	newGame = gamMgr->LoadGame(std::make_unique<Game>(), verOverride);
	if (!newGame) return cleanup();
	// UpdateActorConfig(): the actor settings are read where they are used here

	// Load WMP (WorldMap) file
	if (!wmpMgr) return cleanup();
	if (!wmpMgr->Open(wmpStr1, wmpStr2)) return cleanup();

	newWorldmap = wmpMgr->GetWorldMapArray();
	wmpStr1 = nullptr;
	wmpStr2 = nullptr;

	LoadProgress(20);
	// Unpack SAV (archive) file to Cache dir, if we haven't done it above
	if (savStr) {
		PluginHolder<ArchiveImporter> ai = MakePluginHolder<ArchiveImporter>(IE_SAV_CLASS_ID);
		if (ai && ai->DecompressSaveGame(savStr, saveGameAREExtractor) != GEM_OK) {
			return cleanup();
		}
		delete savStr;
		savStr = nullptr;
	}

	// rarely caused crashes while loading, so stop the ambients
	GetAmbientManager().Reset();

	// Let's assume that now is everything loaded OK and swap the objects
	delete game;
	game = newGame.release();
	worldmap = std::move(newWorldmap);

	if (strings) strings->OpenAux();
	LoadProgress(70);
}
}
