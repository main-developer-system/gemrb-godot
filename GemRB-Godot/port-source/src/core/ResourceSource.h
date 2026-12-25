// SPDX-License-Identifier: GPL-2.0-or-later
// Resource sources: GemRB core/ResourceSource.h + plugins KEYImporter, BIFImporter,
// DirectoryImporter. The ResourceManager searches a list of these in order.
#pragma once

#include "DataStream.h"
#include "ResRef.h"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace ie {

class ResourceSource {
public:
	virtual ~ResourceSource() = default;
	virtual bool Has(const ResRef& ref, uint16_t type) const = 0;
	virtual std::unique_ptr<DataStream> Get(const ResRef& ref, uint16_t type) = 0;
	const std::string& Description() const { return description; }

protected:
	std::string description;
};

// GemRB CachedDirectoryImporter: indexes a folder once by lowercased "name.ext".
// Files whose base name is longer than 8 chars cannot be resrefs and are ignored by lookups.
class DirectorySource : public ResourceSource {
public:
	bool Open(const std::string& path, std::string desc);
	// GemRB DirectoryImporter (not cached): looks the file up on every call, for folders
	// that change while the game runs (the cache). Files are read whole, not mapped, since
	// the game rewrites them.
	bool OpenLive(const std::string& path, std::string desc);
	bool Has(const ResRef& ref, uint16_t type) const override;
	std::unique_ptr<DataStream> Get(const ResRef& ref, uint16_t type) override;
	size_t FileCount() const { return files.size(); }

private:
	std::string root;
	bool live = false;
	std::unordered_map<std::string, std::string> files; // lowercased name -> real name
};

// One opened BIF (BIFF V1, uncompressed). Compressed variants are expanded once
// into the cache directory, as GemRB does.
class BifArchive {
public:
	bool Open(const std::string& path, const std::string& cacheDir);
	std::unique_ptr<DataStream> Get(uint32_t locator, uint16_t type) const;

private:
	struct FileEntry { uint32_t locator, offset, size; uint16_t type; };
	struct TileEntry { uint32_t locator, offset, count, tileSize; uint16_t type; };
	std::unique_ptr<DataStream> stream;
	std::vector<FileEntry> files;
	std::vector<TileEntry> tilesets;
};

// GemRB KEYImporter: Chitin.key index of every resource in every BIF.
class KeySource : public ResourceSource {
public:
	// gamePath holds chitin.key; dataPaths are extra roots to search for BIFs (CDs).
	bool Open(const std::string& keyPath, const std::string& gamePath,
		  const std::vector<std::string>& extraPaths, const std::string& cacheDir);
	bool Has(const ResRef& ref, uint16_t type) const override;
	std::unique_ptr<DataStream> Get(const ResRef& ref, uint16_t type) override;

	struct BifEntry {
		std::string name; // as written in the key, '/' separated
		std::string path; // resolved on disk, empty if not found
		uint16_t locator = 0;
	};
	const std::vector<BifEntry>& Bifs() const { return bifs; }
	size_t ResourceCount() const { return resources.size(); }
	const std::unordered_map<ResKey, uint32_t, ResKeyHash>& Resources() const { return resources; }

private:
	std::vector<BifEntry> bifs;
	std::unordered_map<ResKey, uint32_t, ResKeyHash> resources;
	std::vector<std::unique_ptr<BifArchive>> opened; // lazily opened, kept open
	std::string cache;
};

// Case-insensitive path resolution: GemRB ResolveCase / FileExists on case-sensitive FS.
std::string ResolveCasePath(const std::string& base, const std::string& relative);
// System/VFS.h PathJoin: base/relative, with the case GemRB's ResolveCase finds on disk
inline std::string PathJoin(const std::string& base, const std::string& relative);
// PathJoin<false>: the name as given, for a file about to be written
template<bool RESOLVE_CASE>
inline std::string PathJoin(const std::string& base, const std::string& relative)
{
	if constexpr (RESOLVE_CASE) return PathJoin(base, relative);
	return base.empty() || base.back() == '/' ? base + relative : base + "/" + relative;
}
// GemRB's PathJoin takes any number of parts
template<typename... Rest>
inline std::string PathJoin(const std::string& base, const std::string& next, const std::string& more, const Rest&... rest)
{
	return PathJoin(PathJoin(base, next), more, rest...);
}
inline std::string PathJoin(const std::string& base, const std::string& relative)
{
	std::string found = ResolveCasePath(base, relative);
	if (!found.empty()) return found;
	return base.empty() || base.back() == '/' ? base + relative : base + "/" + relative;
}

} // namespace ie
