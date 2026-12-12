// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/ResourceManager + the search-path setup in Interface::Interface.
#pragma once

#include "ResourceSource.h"

#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

namespace ie {

struct ResourceConfig {
	std::string gamePath;            // folder holding chitin.key
	std::string gemrbDataPath;       // folder holding GemRB's override/ and unhardcoded/
	std::string gameType = "bg2";    // bg1, bg2, iwd, iwd2, pst, ...
	std::string cachePath;           // writable cache folder
	std::vector<std::string> modPaths;
	std::vector<std::string> cdPaths;
	// GemRB defaults for the game's own sub folders.
	std::string dataDir = "data", overrideDir = "override", soundsDir = "sounds",
		    scriptsDir = "scripts", portraitsDir = "portraits", moviesDir = "movies";
};

class ResourceManager {
public:
	// Builds the search path in GemRB's exact priority order. Returns false if
	// chitin.key cannot be loaded (fatal in GemRB too).
	bool Init(const ResourceConfig& cfg);

	bool Exists(const ResRef& ref, uint16_t type) const;
	std::unique_ptr<DataStream> Get(const ResRef& ref, uint16_t type) const;
	// GemRB ResourceDesc lists: first type found, in order, across one source before the next.
	std::unique_ptr<DataStream> GetAny(const ResRef& ref, std::initializer_list<uint16_t> types,
					   uint16_t* foundType = nullptr) const;

	const KeySource* Key() const { return key; }
	const std::vector<std::unique_ptr<ResourceSource>>& Sources() const { return sources; }
	// Which source would serve this resource (for debugging/tools). Empty if none.
	std::string SourceOf(const ResRef& ref, uint16_t type) const;

private:
	void AddDir(const std::string& path, const std::string& desc);
	std::vector<std::unique_ptr<ResourceSource>> sources;
	KeySource* key = nullptr;
};

} // namespace ie
