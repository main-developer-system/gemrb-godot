// SPDX-License-Identifier: GPL-2.0-or-later
#include "ResourceManager.h"

#include "Log.h"

#include <sys/stat.h>

namespace ie {

void ResourceManager::AddDir(const std::string& path, const std::string& desc)
{
	if (path.empty()) return;
	auto src = std::make_unique<DirectorySource>();
	if (!src->Open(path, desc)) {
		Log(LogLevel::Debug, "ResourceManager", "Invalid path given: " + path + " (" + desc + ")");
		return;
	}
	sources.push_back(std::move(src));
}

bool ResourceManager::Init(const ResourceConfig& cfg)
{
	sources.clear();
	key = nullptr;
	auto game = [&](const std::string& sub) { return ResolveCasePath(cfg.gamePath, sub); };

	// Order follows GemRB Interface::Interface + AddGameOverrides.
	if (!cfg.cachePath.empty()) {
		// GemRB Interface::Init: MakeDirectories, DelTree (unless KeepCache), then the cache is
		// the first source (a DirectoryImporter, looked up live)
		mkdir(cfg.cachePath.c_str(), 0755);
		auto src = std::make_unique<DirectorySource>();
		if (src->OpenLive(cfg.cachePath, "Cache")) {
			sources.push_back(std::move(src));
		} else {
			Log(LogLevel::Fatal, "Core", "The cache path couldn't be registered, please check!");
			return false;
		}
	}
	for (const auto& p : cfg.modPaths) AddDir(p, "Mod paths");
	AddDir(cfg.gemrbDataPath + "/override/" + cfg.gameType, "GemRB Override");
	AddDir(cfg.gemrbDataPath + "/override/shared", "shared GemRB Override");
	AddDir(game(cfg.moviesDir), "Movies");
	AddDir(game(cfg.portraitsDir), "Portraits");
	AddDir(game(cfg.soundsDir), "Sounds");
	AddDir(game(cfg.scriptsDir), "Scripts");
	AddDir(game(cfg.overrideDir), "Override");
	AddDir(game(cfg.dataDir), "Data");
	for (size_t i = 0; i < cfg.cdPaths.size(); ++i) {
		AddDir(ResolveCasePath(cfg.cdPaths[i], cfg.dataDir), "CD" + std::to_string(i) + "/data");
	}

	std::string keyPath = ResolveCasePath(cfg.gamePath, "chitin.key");
	auto ks = std::make_unique<KeySource>();
	if (keyPath.empty() || !ks->Open(keyPath, cfg.gamePath, cfg.cdPaths, cfg.cachePath)) {
		Log(LogLevel::Fatal, "Core", "Failed to load \"chitin.key\" from " + cfg.gamePath);
		return false;
	}
	key = ks.get();
	sources.push_back(std::move(ks));

	AddDir(cfg.gemrbDataPath + "/unhardcoded/" + cfg.gameType, "GemRB Unhardcoded data");
	AddDir(cfg.gemrbDataPath + "/unhardcoded/shared", "shared GemRB Unhardcoded data");
	return true;
}

bool ResourceManager::Exists(const ResRef& ref, uint16_t type) const
{
	for (const auto& s : sources) {
		if (s->Has(ref, type)) return true;
	}
	return false;
}

std::unique_ptr<DataStream> ResourceManager::Get(const ResRef& ref, uint16_t type) const
{
	for (const auto& s : sources) {
		if (!s->Has(ref, type)) continue;
		if (auto stream = s->Get(ref, type)) return stream;
	}
	return nullptr;
}

std::unique_ptr<DataStream> ResourceManager::GetAny(const ResRef& ref, std::initializer_list<uint16_t> types,
						    uint16_t* foundType) const
{
	for (const auto& s : sources) {
		for (uint16_t t : types) {
			if (!s->Has(ref, t)) continue;
			if (auto stream = s->Get(ref, t)) {
				if (foundType) *foundType = t;
				return stream;
			}
		}
	}
	return nullptr;
}

std::string ResourceManager::SourceOf(const ResRef& ref, uint16_t type) const
{
	for (const auto& s : sources) {
		if (s->Has(ref, type)) return s->Description();
	}
	return {};
}

} // namespace ie
