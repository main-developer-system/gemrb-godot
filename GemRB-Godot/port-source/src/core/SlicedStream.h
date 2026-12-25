// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB Streams/SlicedStream.h. GemRB's SlicedStream wraps another stream and reads a
// window of it; our streams are views over a shared buffer, so a slice is a new view
// (DataStream::Slice) and SliceStream keeps GemRB's signature and ownership: the caller
// deletes the returned stream.
#ifndef SLICEDSTREAM_H
#define SLICEDSTREAM_H

#include "Common.h"
#include "DataStream.h"

namespace ie {

// GemRB SlicedStream(str, startpos, size): a window of str that reads on its own
class SlicedStream : public DataStream {
public:
	SlicedStream(const DataStream* str, strpos_t startpos, strpos_t size)
		: DataStream(std::move(*str->Slice(startpos, size)))
	{
	}
};

inline DataStream* SliceStream(DataStream* str, strpos_t startpos, strpos_t size, bool preservepos = false)
{
	if (!str) return nullptr;
	// GemRB reads a small slice (<= 16 KiB) through the parent, which leaves the parent
	// past it unless preservepos; a larger one is a separate view and the parent stays put
	if (size <= 16384) {
		size_t oldpos = str->Tell();
		str->Seek(startpos);
		str->Skip(size);
		if (preservepos) str->Seek(oldpos);
	}
	auto slice = str->Slice(startpos, size);
	return slice.release();
}

} // namespace ie

#endif
