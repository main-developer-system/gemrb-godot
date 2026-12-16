// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB Streams/FileStream.h: a stream over a file on disk. Our DataStream already maps
// files (DataStream::OpenFile); FileStream keeps GemRB's raw-pointer OpenFile for the
// code that calls it that way. It adds no state, so deleting it as a DataStream is safe.
#ifndef FILESTREAM_H
#define FILESTREAM_H

#include "DataStream.h"

#include <string>

namespace ie {

class FileStream : public DataStream {
public:
	explicit FileStream(DataStream&& s) : DataStream(std::move(s)) {}

	static FileStream* OpenFile(const std::string& path)
	{
		auto s = DataStream::OpenFile(path);
		if (!s) return nullptr;
		return new FileStream(std::move(*s));
	}
};

} // namespace ie

#endif
