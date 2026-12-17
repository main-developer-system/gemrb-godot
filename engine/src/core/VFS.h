// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB System/VFS.h: the file system calls saving and loading use, over std::filesystem.
// PathJoin (with GemRB's case resolution) is in ResourceSource.h.
#ifndef VFS_H
#define VFS_H

#include "Common.h"
#include "ResourceSource.h"

#include <ctime>
#include <string>
#include <vector>

namespace ie {

constexpr char SPathDelimiter = '/';
constexpr char PathDelimiter = '/'; // GemRB VFS.h (not Windows)

bool DirExists(const path_t& path);
bool FileExists(const path_t& path);
std::tm* FileModificationTime(const path_t& path);
path_t ExtractFileFromPath(const path_t& path);
bool MakeDirectories(const path_t& path);
bool MakeDirectory(const path_t& path);
/** removes the files in path (only the saved kinds if onlySave), not the folder */
void DelTree(const path_t& path, bool onlySave);
bool RemoveDirectory(const path_t& path);
bool UnlinkFile(const path_t& path);

inline path_t PathJoinExt(const path_t& dir, const path_t& base, const path_t& ext)
{
	return PathJoin(dir, base + "." + ext);
}

// GemRB DirectoryIterator: the entries of a folder, with "." and ".." skipped
class DirectoryIterator {
public:
	enum Flags {
		Files = 1,
		Directories = 2,
		All = Files | Directories
	};

	explicit DirectoryIterator(path_t path);
	void SetFlags(int flags, bool reset = false);
	explicit operator bool() const noexcept { return opened && index < entries.size(); }
	bool IsDirectory() const;
	const path_t& GetName() const;
	path_t GetFullPath() const;
	DirectoryIterator& operator++();
	void Rewind();

private:
	void Scan();
	path_t path;
	int flags = All;
	bool opened = false;
	std::vector<std::pair<path_t, bool>> entries; // name, is a folder
	size_t index = 0;
};

}

#endif
