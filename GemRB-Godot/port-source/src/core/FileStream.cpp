// SPDX-License-Identifier: GPL-2.0-or-later
#include "FileStream.h"

#include "Interface.h"
#include "Log.h"
#include "ResRef.h"

#include <cstdio>
#include <filesystem>

namespace ie {

FileStream::~FileStream()
{
	Close();
}

bool FileStream::Create(const std::string& fname, uint16_t classID)
{
	return Create(core->config.CachePath, fname, classID);
}

bool FileStream::Create(const std::string& folder, const std::string& fname, uint16_t classID)
{
	// PathJoinExt (folder, ExtractFileFromPath (fname), TypeExt (ClassID))
	std::string file = std::filesystem::path(fname).filename().string();
	std::string path = (std::filesystem::path(folder) / (file + "." + TypeExt(classID))).string();
	return Create(path);
}

bool FileStream::Create(const std::string& path)
{
	Close();

	// GemRB opens the file at once (OpenNew truncates it), so a failure shows here
	std::FILE* f = std::fopen(path.c_str(), "wb");
	if (!f) {
		return false;
	}
	std::fclose(f);

	auto s = DataStream::CreateWritable(0, std::filesystem::path(path).filename().string());
	static_cast<DataStream&>(*this) = std::move(*s);
	originalfile = path;
	created = true;
	return true;
}

bool FileStream::Close()
{
	if (!created) {
		return true;
	}
	created = false;
	std::FILE* f = std::fopen(originalfile.c_str(), "wb");
	if (!f) {
		Log(LogLevel::Error, "Streams", "Cannot write " + originalfile);
		return false;
	}
	std::string_view bytes = Bytes();
	const bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
	std::fclose(f);
	return ok;
}

} // namespace ie
