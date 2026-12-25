// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include "VFS.h"

#include "Interface.h"

#include <filesystem>
#include <sys/stat.h>

namespace fs = std::filesystem;

namespace ie {

bool DirExists(const path_t& path)
{
	std::error_code ec;
	return fs::is_directory(path, ec);
}

bool FileExists(const path_t& path)
{
	std::error_code ec;
	return fs::exists(path, ec);
}

std::tm* FileModificationTime(const path_t& path)
{
	static std::tm ttm;
	struct stat st {};
	if (stat(path.c_str(), &st) != 0) {
		return nullptr;
	}
	localtime_r(&st.st_mtime, &ttm);
	return &ttm;
}

path_t ExtractFileFromPath(const path_t& path)
{
	auto pos = path.find_last_of(SPathDelimiter);
	return pos == path_t::npos ? path : path.substr(pos + 1);
}

bool MakeDirectories(const path_t& path)
{
	std::error_code ec;
	fs::create_directories(path, ec);
	return DirExists(path);
}

bool MakeDirectory(const path_t& path)
{
	std::error_code ec;
	fs::create_directory(path, ec);
	return DirExists(path);
}

void DelTree(const path_t& path, bool onlySave)
{
	if (path.empty()) return; // don't delete the root filesystem :)

	DirectoryIterator dir(path);
	dir.SetFlags(DirectoryIterator::Files);
	if (!dir) {
		return;
	}
	do {
		const path_t& name = dir.GetName();
		if (!onlySave || core->SavedExtension(name)) {
			UnlinkFile(dir.GetFullPath());
		}
	} while (++dir);
}

bool RemoveDirectory(const path_t& path)
{
	std::error_code ec;
	return fs::remove(path, ec);
}

bool UnlinkFile(const path_t& path)
{
	std::error_code ec;
	return fs::remove(path, ec);
}

DirectoryIterator::DirectoryIterator(path_t p)
	: path(std::move(p))
{
	Scan();
}

void DirectoryIterator::Scan()
{
	entries.clear();
	index = 0;
	std::error_code ec;
	fs::directory_iterator it(path, ec);
	opened = !ec;
	if (!opened) return;
	for (const auto& e : it) {
		const path_t name = e.path().filename().string();
		if (name == "." || name == "..") continue;
		const bool isDir = e.is_directory(ec);
		if (isDir && !(flags & Directories)) continue;
		if (!isDir && !(flags & Files)) continue;
		entries.emplace_back(name, isDir);
	}
}

void DirectoryIterator::SetFlags(int f, bool reset)
{
	if (f != flags || reset) {
		flags = f;
		Rewind();
	}
}

bool DirectoryIterator::IsDirectory() const
{
	return entries[index].second;
}

const path_t& DirectoryIterator::GetName() const
{
	return entries[index].first;
}

path_t DirectoryIterator::GetFullPath() const
{
	return path + SPathDelimiter + entries[index].first;
}

DirectoryIterator& DirectoryIterator::operator++()
{
	++index;
	return *this;
}

void DirectoryIterator::Rewind()
{
	Scan();
}

}
