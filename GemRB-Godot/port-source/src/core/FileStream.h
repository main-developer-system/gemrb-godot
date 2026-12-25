// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB Streams/FileStream.h: a stream over a file on disk. Reading maps the file
// (DataStream::OpenFile). Create makes a writable stream whose bytes go to the file when
// the stream is closed or destroyed, as GemRB's FileStream writes through to its file.
#ifndef FILESTREAM_H
#define FILESTREAM_H

#include "DataStream.h"

#include <string>

namespace ie {

class FileStream : public DataStream {
public:
	FileStream() = default;
	explicit FileStream(DataStream&& s) : DataStream(std::move(s)) {}
	FileStream(const FileStream&) = delete;
	FileStream& operator=(const FileStream&) = delete;
	~FileStream() override;

	static FileStream* OpenFile(const std::string& path)
	{
		auto s = DataStream::OpenFile(path);
		if (!s) return nullptr;
		return new FileStream(std::move(*s));
	}

	/** GemRB FileStream::Create: a new, empty file in the cache folder named fname.<ext of ClassID> */
	bool Create(const std::string& fname, uint16_t classID);
	bool Create(const std::string& folder, const std::string& fname, uint16_t classID);
	/** a new, empty file at path (outside the cache) */
	bool Create(const std::string& path);
	/** writes what was written so far to the file; false if the file cannot be written */
	bool Close();
	const std::string& OriginalFile() const { return originalfile; }

private:
	std::string originalfile;
	bool created = false;
};

} // namespace ie

#endif
