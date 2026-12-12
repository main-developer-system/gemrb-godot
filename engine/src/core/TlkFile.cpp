// SPDX-License-Identifier: GPL-2.0-or-later
#include "TlkFile.h"

#include "Log.h"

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

std::string TlkFile::GetString(uint32_t strref, uint32_t flags) const
{
	bool empty = !(flags & STR_ALLOW_ZERO) && strref == 0;
	std::string s;
	uint16_t type = 0;
	if (empty || strref >= kOverrideStart || (strref >= kBioStart && strref <= kBioEnd)) {
		// TODO(port): CTlkOverride (toh/tot custom strings) — saves and biographies.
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

} // namespace ie
