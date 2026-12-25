// SPDX-License-Identifier: GPL-2.0-or-later
#include "TlkFile.h"

#include "Log.h"
#include "Interface.h"
#include "VFS.h"
#include <fstream>
#include <iterator>

#include <algorithm>
#include <cstring>
#include <iconv.h>

namespace ie {

static constexpr uint32_t kOverrideStart = 450000; // GemRB ieStrRef::OVERRIDE_START
static constexpr uint32_t kBioStart = 62016, kBioEnd = 62016 + 5; // GemRB ieStrRef::BIO_START/END

bool TlkFile::Open(std::unique_ptr<DataStream> stream, std::string enc)
{
	if (!stream) return false;
	str = std::move(stream);
	encoding = std::move(enc);
	char sig[8];
	if (!str->Read(sig, 8) || std::memcmp(sig, "TLK V1  ", 8) != 0) {
		Log(LogLevel::Error, "TLKImporter", "Not a valid TLK File.");
		return false;
	}
	if (!str->ReadU16(language) || !str->ReadU32(count) || !str->ReadU32(offset)) return false;
	if (count >= kOverrideStart) {
		Log(LogLevel::Error, "TLKImporter", "Too many strings, increase OVERRIDE_START.");
		return false;
	}
	std::string one = GetString(1);
	hasEndingNewline = !one.empty() && one.back() == '\n';
	return true;
}

std::string TlkFile::Decode(const char* data, size_t len) const
{
	if (encoding == "UTF-8" || encoding == "utf-8") return std::string(data, len);
	if (encoding == "ISO-8859-1") { // fast path, byte == code point
		std::string out;
		out.reserve(len + len / 8);
		for (size_t i = 0; i < len; ++i) {
			uint8_t c = uint8_t(data[i]);
			if (c < 0x80) {
				out.push_back(char(c));
			} else {
				out.push_back(char(0xC0 | (c >> 6)));
				out.push_back(char(0x80 | (c & 0x3F)));
			}
		}
		return out;
	}
	iconv_t cd = iconv_open("UTF-8", encoding.c_str());
	if (cd == iconv_t(-1)) return std::string(data, len);
	std::string out(len * 4 + 4, '\0');
	char* in = const_cast<char*>(data);
	size_t inLeft = len, outLeft = out.size();
	char* o = &out[0];
	iconv(cd, &in, &inLeft, &o, &outLeft);
	iconv_close(cd);
	out.resize(out.size() - outLeft);
	return out;
}

bool TlkFile::GetEntry(uint32_t strref, TlkEntry& e) const
{
	if (!str || strref >= count) return false;
	if (!str->Seek(18 + size_t(strref) * 0x1A)) return false;
	std::string sound;
	uint32_t strOffset, len;
	if (!str->ReadU16(e.flags) || !str->ReadFixed(sound, 8) || !str->ReadU32(e.volume) ||
	    !str->ReadU32(e.pitch) || !str->ReadU32(strOffset) || !str->ReadU32(len)) return false;
	e.sound = ResRef(sound);
	e.text.clear();
	if (len == 0 || !(e.flags & 1)) return true;
	if (!str->Seek(size_t(strOffset) + offset) || str->Tell() + len > str->Size()) return false;
	e.text = Decode(reinterpret_cast<const char*>(str->Ptr()), len);
	return true;
}

bool TlkFile::HasTagMarks() const
{
	for (uint32_t i = 0; i < count; ++i) {
		uint16_t type = 0;
		if (!str || !str->Seek(18 + size_t(i) * 0x1A) || !str->ReadU16(type)) return false;
		if (type & 4) return true;
	}
	return false;
}

std::string TlkFile::GetString(uint32_t strref, uint32_t flags) const
{
	bool empty = !(flags & STR_ALLOW_ZERO) && strref == 0;
	std::string s;
	uint16_t type = 0;
	if (empty || strref >= kOverrideStart || (strref >= kBioStart && strref <= kBioEnd)) {
		const std::string raw = overrideTLK ? overrideTLK->ResolveAuxString(strref) : std::string();
		s = Decode(raw.data(), raw.size());
	} else {
		TlkEntry e;
		if (!GetEntry(strref, e)) return {};
		type = e.flags;
		s = std::move(e.text);
	}
	if ((flags & STR_RESOLVE_TAGS) || (type & 4)) s = ResolveTags(s);
	if (flags & STR_STRREFON) s = std::to_string(strref) + ": " + s;
	if (hasEndingNewline) {
		while (!s.empty() && s.back() == '\n') s.pop_back();
	}
	return s;
}

std::string TlkFile::ResolveTags(const std::string& source) const
{
	std::string dest;
	const size_t len = source.size();
	for (size_t i = 0; i < len && source[i]; ++i) {
		char ch = source[i];
		if (ch == '<') {
			// GemRB mystrncpy: copy up to '>' (max 32 chars), dropping spaces.
			std::string token;
			size_t j = i + 1, maxlength = std::min<size_t>(32, len);
			while (j < len && source[j] != '>' && maxlength) {
				if (source[j] != ' ') token.push_back(source[j]);
				++j;
				--maxlength;
			}
			i = j;
			std::string resolved;
			if (token == "TM") {
				resolved = "\xE2\x84\xA2"; // u"\x99" in GemRB, i.e. cp1252 trademark
			} else if (resolver) {
				resolver(token, resolved);
			}
			if (resolved.empty()) {
				auto it = tokens.find(token);
				if (it != tokens.end()) resolved = it->second;
			}
			dest += resolved;
		} else if (ch == '%' && i + 1 <= len - 1) {
			if (source[i + 1] != 'd') {
				dest.push_back(ch);
			} else {
				dest += "{}";
				++i;
			}
		} else if (ch == '[') {
			size_t close = source.find(']', i + 1);
			if (close == std::string::npos) break;
			i = close;
		} else {
			dest.push_back(ch);
		}
	}
	return dest;
}


std::string TlkFile::Encode(const std::string& utf8) const
{
	if (encoding == "UTF-8" || encoding == "utf-8") return utf8;
	if (encoding == "ISO-8859-1") {
		std::string out;
		for (size_t i = 0; i < utf8.size(); ++i) {
			const uint8_t c = uint8_t(utf8[i]);
			if (c < 0x80) {
				out.push_back(char(c));
			} else if ((c & 0xE0) == 0xC0 && i + 1 < utf8.size()) {
				const uint32_t cp = ((c & 0x1F) << 6) | (uint8_t(utf8[i + 1]) & 0x3F);
				out.push_back(cp < 0x100 ? char(cp) : '?');
				++i;
			} else {
				// longer sequences have no Latin-1 form
				while (i + 1 < utf8.size() && (uint8_t(utf8[i + 1]) & 0xC0) == 0x80) ++i;
				out.push_back('?');
			}
		}
		return out;
	}
	iconv_t cd = iconv_open(encoding.c_str(), "UTF-8");
	if (cd == iconv_t(-1)) return utf8;
	std::string out(utf8.size() * 4 + 4, '\0');
	char* in = const_cast<char*>(utf8.data());
	size_t inLeft = utf8.size(), outLeft = out.size();
	char* o = &out[0];
	iconv(cd, &in, &inLeft, &o, &outLeft);
	iconv_close(cd);
	out.resize(out.size() - outLeft);
	return out;
}

uint32_t TlkFile::UpdateString(uint32_t strref, const std::string& utf8) const
{
	if (!overrideTLK) return 0xffffffff;
	const uint32_t ret = overrideTLK->UpdateString(strref, Encode(utf8));
	overrideTLK->Flush();
	return ret;
}

uint32_t TlkFile::GetNextStrRef() const
{
	if (!overrideTLK) return 0xffffffff;
	const uint32_t ret = overrideTLK->GetNextStrRef();
	overrideTLK->Flush();
	return ret;
}

StringBlock TlkFile::GetStringBlock(ieStrRef strref, STRING_FLAGS flags) const
{
	bool empty = !(flags & STRING_FLAGS::ALLOW_ZERO) && strref == ieStrRef(0);
	if (empty) {
		return StringBlock();
	}
	TlkEntry e;
	if (!GetEntry(uint32_t(strref), e)) {
		return StringBlock();
	}
	return StringBlock(StringFromUtf8(GetString(uint32_t(strref), uint32_t(flags))), e.sound);
}

void TlkFile::CloseAux() const
{
	overrideTLK.reset();
}

static std::vector<uint8_t> ReadCacheFile(const char* name)
{
	std::ifstream in(PathJoin(core->config.CachePath, name), std::ios::binary);
	if (!in) return {};
	return std::vector<uint8_t>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void TlkFile::OpenAux() const
{
	overrideTLK = std::make_unique<Override>();
	std::vector<uint8_t> hdr = ReadCacheFile("default.toh");
	if (hdr.size() >= 4 && std::memcmp(hdr.data(), "TLK ", 4) != 0) {
		Log(LogLevel::Error, "TLKImporter", "Not a valid TOH file.");
		return;
	}
	if (!hdr.empty()) overrideTLK->Load(std::move(hdr), ReadCacheFile("default.tot"));
}

// ---- GemRB plugins/TLKImporter/TlkOverride.cpp
static constexpr uint32_t SEGMENT_SIZE = 512;
static constexpr uint32_t TOH_HEADER_SIZE = 20;
static constexpr uint32_t ENTRY_SIZE = 28; // EntryType::FileSize
static constexpr uint32_t INVALID_POS = 0xffffffff;

// GetAuxHdr/GetAuxTlk with create: a "TLK " header of 20 bytes, an empty text file
TlkFile::Override::Override()
{
	toh.assign(TOH_HEADER_SIZE, 0);
	std::memcpy(toh.data(), "TLK ", 4);
}

void TlkFile::Override::Load(std::vector<uint8_t> hdr, std::vector<uint8_t> text)
{
	toh = std::move(hdr);
	tot = std::move(text);
	if (toh.size() < TOH_HEADER_SIZE) toh.resize(TOH_HEADER_SIZE, 0);
	AuxCount = Dword(toh, 12);
	FreeOffset = tot.size() >= 4 ? Dword(tot, 0) : INVALID_POS;
	NextStrRef = INVALID_POS;
}

void TlkFile::Override::Flush() const
{
	auto write = [](const char* name, const std::vector<uint8_t>& bytes) {
		std::ofstream out(PathJoin(core->config.CachePath, name), std::ios::binary | std::ios::trunc);
		if (!out) {
			Log(LogLevel::Error, "TLKImporter", "Couldn't write {} in the cache.", name);
			return;
		}
		out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
	};
	write("default.toh", toh);
	write("default.tot", tot);
}

uint32_t TlkFile::Override::Dword(const std::vector<uint8_t>& b, size_t at) const
{
	if (at + 4 > b.size()) return INVALID_POS; // ReadScalar fails past the end
	uint32_t v;
	std::memcpy(&v, b.data() + at, 4);
	return v;
}

void TlkFile::Override::SetDword(std::vector<uint8_t>& b, size_t at, uint32_t v)
{
	if (at + 4 > b.size()) b.resize(at + 4, 0);
	std::memcpy(b.data() + at, &v, 4);
}

// segment layout: free-list link, back pointer, 512 bytes of text, next segment
uint32_t TlkFile::Override::GetLength(uint32_t offset) const
{
	uint32_t length = 0;
	uint32_t tmp = offset;
	char buffer[SEGMENT_SIZE];
	do {
		if (size_t(tmp) + 8 > tot.size()) return 0;
		std::memset(buffer, 0, sizeof(buffer));
		const size_t avail = std::min<size_t>(SEGMENT_SIZE, tot.size() - tmp - 8);
		std::memcpy(buffer, tot.data() + tmp + 8, avail);
		tmp = Dword(tot, size_t(tmp) + 8 + SEGMENT_SIZE);
		if (tmp != INVALID_POS) length += SEGMENT_SIZE;
	} while (tmp != INVALID_POS);
	buffer[SEGMENT_SIZE - 1] = 0;
	return length + uint32_t(std::strlen(buffer));
}

std::string TlkFile::Override::ResolveAuxString(uint32_t strref)
{
	const uint32_t offset = LocateString(strref);
	if (offset == INVALID_POS) return {};
	uint32_t length = GetLength(offset);
	std::string ret;
	uint32_t at = offset;
	while (length) {
		const uint32_t tmp = std::min(length, SEGMENT_SIZE);
		ret.append(reinterpret_cast<const char*>(tot.data()) + at + 8, tmp);
		at = Dword(tot, size_t(at) + 8 + SEGMENT_SIZE);
		length -= tmp;
	}
	return ret;
}

uint32_t TlkFile::Override::UpdateString(uint32_t strref, const std::string& newvalue)
{
	uint32_t memoffset = 0;
	uint32_t offset = LocateString(strref);

	if (offset == INVALID_POS) {
		strref = GetNewStrRef(strref);
		offset = LocateString(strref);
	}

	size_t length = std::min<size_t>(newvalue.length(), 0xffff);

	//set the backpointer of the first string segment
	uint32_t backp = INVALID_POS;

	do {
		//fill the backpointer
		SetDword(tot, size_t(offset) + 4, backp);
		const size_t seglen = std::min<size_t>(SEGMENT_SIZE, length);
		std::memcpy(tot.data() + offset + 8, newvalue.data() + memoffset, seglen);
		// GemRB leaves the rest of the segment as it was, so a shorter rewrite kept the old
		// tail (GetLength reads up to the first NUL); clear it, as a fresh segment is
		std::memset(tot.data() + offset + 8 + seglen, 0, SEGMENT_SIZE - seglen);
		length -= seglen;
		memoffset += uint32_t(seglen);
		backp = offset;
		const size_t nextAt = size_t(offset) + 8 + SEGMENT_SIZE;
		offset = Dword(tot, nextAt);

		//end of string
		if (!length) {
			if (offset != INVALID_POS) {
				const uint32_t freep = offset;
				SetDword(tot, nextAt, INVALID_POS);
				ReleaseSegment(freep);
			}
			break;
		}

		if (offset == INVALID_POS) {
			//no more space, but we need some
			offset = ClaimFreeSegment();
			SetDword(tot, nextAt, offset);
		}
	} while (length);

	return strref;
}

uint32_t TlkFile::Override::ClaimFreeSegment()
{
	uint32_t offset = FreeOffset;
	if (offset == INVALID_POS) {
		offset = uint32_t(tot.size());
	} else {
		FreeOffset = Dword(tot, offset);
	}
	if (tot.size() < size_t(offset) + SEGMENT_SIZE + 12) tot.resize(size_t(offset) + SEGMENT_SIZE + 12, 0);
	SetDword(tot, offset, 0);
	SetDword(tot, size_t(offset) + 4, INVALID_POS);
	std::memset(tot.data() + offset + 8, 0, SEGMENT_SIZE);
	SetDword(tot, size_t(offset) + 8 + SEGMENT_SIZE, INVALID_POS);

	//update free segment pointer
	SetDword(tot, 0, FreeOffset);
	return offset;
}

void TlkFile::Override::ReleaseSegment(uint32_t offset)
{
	// also release linked segments, if any
	do {
		SetDword(tot, offset, FreeOffset);
		FreeOffset = offset;
		offset = Dword(tot, size_t(offset) + 8 + SEGMENT_SIZE);
	} while (offset != INVALID_POS);
	SetDword(tot, 0, FreeOffset);
}

uint32_t TlkFile::Override::GetNextStrRef()
{
	if (NextStrRef == INVALID_POS) {
		// find the largest entry; should be the last - unless we
		// overwrote internal strings, or biographies
		uint32_t last = 0;
		const uint32_t end = uint32_t(kOverrideStart);
		int cnt = int(AuxCount);
		while (--cnt >= 0 && last < end) {
			last = Dword(toh, TOH_HEADER_SIZE + ENTRY_SIZE * cnt);
		}
		NextStrRef = std::max<uint32_t>(end, ++last);
	}
	return NextStrRef++;
}

uint32_t TlkFile::Override::GetNewStrRef(uint32_t strref)
{
	uint32_t newRef;
	if (strref >= uint32_t(kBioStart) && strref <= uint32_t(kBioEnd)) {
		newRef = strref;
	} else {
		newRef = GetNextStrRef();
	}
	const uint32_t offset = ClaimFreeSegment();

	const size_t at = TOH_HEADER_SIZE + size_t(AuxCount) * ENTRY_SIZE;
	if (toh.size() < at + ENTRY_SIZE) toh.resize(at + ENTRY_SIZE, 0);
	SetDword(toh, at, newRef);
	SetDword(toh, at + 4, 0); // flags
	std::memset(toh.data() + at + 8, 0, 8); // sound
	SetDword(toh, at + 16, 0); // volume variance
	SetDword(toh, at + 20, 0); // pitch variance
	SetDword(toh, at + 24, offset);
	AuxCount++;
	SetDword(toh, 12, AuxCount);
	return newRef;
}

uint32_t TlkFile::Override::LocateString(uint32_t strref) const
{
	for (uint32_t i = 0; i < AuxCount; i++) {
		const size_t at = TOH_HEADER_SIZE + size_t(i) * ENTRY_SIZE;
		if (Dword(toh, at) == strref) {
			return Dword(toh, at + 24);
		}
	}
	return INVALID_POS;
}

} // namespace ie
