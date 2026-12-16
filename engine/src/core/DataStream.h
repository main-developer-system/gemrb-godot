// SPDX-License-Identifier: GPL-2.0-or-later
// Port of GemRB core/Streams (DataStream, MemoryStream, SlicedStream, FileStream).
// Design: every stream is a read-only view over a shared byte buffer (a whole file
// read once, or an mmap'd BIF). Slices are zero-copy. Little-endian only (all IE data).
#pragma once

#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <type_traits>

#define GEM_CURRENT_POS  0
#define GEM_STREAM_START 1
#define GEM_STREAM_END   2

#define ReadWord             ReadScalar<ieWord>
#define ReadDword            ReadScalar<ieDword>
#define ReadStrRef           ReadEnum<ieStrRef>
#define ReadResRef(str)      ReadRTrimString(str, str.Size)
#define ReadVariable(str)    ReadRTrimString(str, str.Size)
#define ReadArray(arr)       Read(arr.data(), arr.size() * sizeof(decltype(arr)::value_type))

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
	// GemRB DataStream::GetPos, Remains, Rewind (decrypted streams are plain copies
	// here, so the start is 0 for them too)
	size_t GetPos() const { return pos; }
	size_t Remains() const { return length - pos; }
	void Rewind() { pos = 0; }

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

	// GemRB's DataStream reading interface, so importers port whole. Short reads fail
	// whole, as above; strret_t is the byte count or -1.
	using strret_t = std::make_signed_t<size_t>;
	using stroff_t = std::make_signed_t<size_t>;
	template<typename T>
	strret_t ReadScalar(T& dest) { return Read(&dest, sizeof(T)) ? strret_t(sizeof(T)) : -1; }
	template<typename DST, typename SRC>
	strret_t ReadScalar(DST& dest)
	{
		static_assert(sizeof(DST) >= sizeof(SRC), "This flavor of ReadScalar requires DST to be >= SRC.");
		SRC src {};
		strret_t len = ReadScalar(src);
		dest = src; // preserve sign extension
		return len;
	}
	template<typename ENUM>
		requires std::is_enum_v<ENUM>
	strret_t ReadEnum(ENUM& dest)
	{
		std::underlying_type_t<ENUM> scalar {};
		strret_t ret = ReadScalar(scalar);
		dest = static_cast<ENUM>(scalar);
		return ret;
	}
	// a fixed-width name field, cut at its NUL and trailing whitespace (GemRB RTrim)
	template<typename STR>
	strret_t ReadRTrimString(STR& dest, size_t len)
	{
		std::string raw(len, '\0');
		if (!Read(raw.data(), len)) return -1;
		raw.resize(strnlen(raw.c_str(), len));
		while (!raw.empty() && (raw.back() == ' ' || raw.back() == '\t' || raw.back() == '\n' || raw.back() == '\r')) raw.pop_back();
		dest = STR(raw);
		return strret_t(len);
	}
	// DataStream::Seek(pos, GEM_STREAM_START / GEM_CURRENT_POS / GEM_STREAM_END)
	stroff_t Seek(stroff_t p, int mode)
	{
		size_t target = mode == GEM_STREAM_START ? size_t(p) : mode == GEM_CURRENT_POS ? size_t(stroff_t(pos) + p) : size_t(stroff_t(length) - p);
		return Seek(target) ? stroff_t(pos) : -1;
	}
	template<typename P>
	strret_t ReadPoint(P& p)
	{
		// in the data files Points are 16bit per coord as opposed to our 32ish
		strret_t ret = ReadScalar<int, int16_t>(p.x);
		ret += ReadScalar<int, int16_t>(p.y);
		return ret;
	}
	template<typename S>
	strret_t ReadSize(S& s)
	{
		strret_t ret = ReadScalar<int, uint16_t>(s.w);
		ret += ReadScalar<int, uint16_t>(s.h);
		return ret;
	}
	template<typename R>
	strret_t ReadRegion(R& r, bool asPoints = false)
	{
		strret_t ret = ReadPoint(r.origin);
		ret += ReadSize(r.size);
		if (asPoints) { // size is really the "max" coord
			r.w -= r.x;
			r.h -= r.y;
		}
		return ret;
	}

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
