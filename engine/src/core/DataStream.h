// SPDX-License-Identifier: GPL-2.0-or-later
// Port of GemRB core/Streams (DataStream, MemoryStream, SlicedStream, FileStream).
// Design: every stream is a read-only view over a shared byte buffer (a whole file
// read once, or an mmap'd BIF). Slices are zero-copy. Little-endian only (all IE data).
#pragma once

#include <cstdint>
#include <cstring>
#include <memory>
#include <string>

namespace ie {

// Backing storage, shared by every stream that views it.
struct ByteBuffer {
	virtual ~ByteBuffer() = default;
	const uint8_t* data = nullptr;
	size_t size = 0;
};

std::shared_ptr<ByteBuffer> MapFile(const std::string& path); // mmap, read-only
std::shared_ptr<ByteBuffer> OwnBytes(std::string&& bytes);

class DataStream {
public:
	static constexpr size_t npos = static_cast<size_t>(-1);

	DataStream() = default;
	DataStream(std::shared_ptr<ByteBuffer> buf, size_t offset, size_t length, std::string name = {});

	static std::unique_ptr<DataStream> OpenFile(const std::string& path);

	size_t Size() const { return length; }
	size_t Tell() const { return pos; }
	bool Seek(size_t p) { if (p > length) return false; pos = p; return true; }
	bool Skip(size_t n) { return Seek(pos + n); }
	bool AtEnd() const { return pos >= length; }

	// GemRB semantics: no partial reads. Returns false and reads nothing if short.
	bool Read(void* dst, size_t n);
	template<typename T> bool ReadLE(T& out) { return Read(&out, sizeof(T)); } // host is LE (arm64/x86)
	bool ReadU8(uint8_t& v) { return ReadLE(v); }
	bool ReadU16(uint16_t& v) { return ReadLE(v); }
	bool ReadU32(uint32_t& v) { return ReadLE(v); }
	bool ReadS32(int32_t& v) { return ReadLE(v); }
	bool ReadFixed(std::string& out, size_t n); // NUL-trimmed fixed-width field

	// GemRB DataStream::ReadLine: CR, LF or CRLF end a line; tabs become spaces.
	// Returns false only when already at end.
	bool ReadLine(std::string& out, size_t maxlen = 0);

	// GemRB DataStream::CheckEncrypted: 0xFFFF header => XOR-encrypted text resource.
	// Decrypts in place into an owned copy so later reads are plain.
	bool CheckEncrypted();

	std::unique_ptr<DataStream> Slice(size_t offset, size_t len) const;
	const uint8_t* Ptr() const { return base() + pos; } // direct access, no copy
	const uint8_t* Data() const { return base(); }

	std::string filename;

private:
	const uint8_t* base() const { return buffer ? buffer->data + offset : nullptr; }
	std::shared_ptr<ByteBuffer> buffer;
	size_t offset = 0;
	size_t length = 0;
	size_t pos = 0;
};

} // namespace ie
