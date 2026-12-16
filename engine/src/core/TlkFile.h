// SPDX-License-Identifier: GPL-2.0-or-later
// dialog.tlk string table (GemRB plugins/TLKImporter). Token resolution needs live game
// state (speaker, party, stats); it goes through a TokenResolver installed by the game
// layer later. Until then only the token dictionary and fixed tokens are resolved.
#pragma once

#include "DataStream.h"
#include "ResRef.h"

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>

namespace ie {

enum StringFlags : uint32_t {
	STR_NONE = 0,
	STR_STRREFON = 1, // GemRB core/StringMgr.h STRING_FLAGS values
	STR_SOUND = 2,
	STR_SPEECH = 4,
	STR_ALLOW_ZERO = 8,
	STR_RESOLVE_TAGS = 16,
	STR_STRREFOFF = 256,
};

struct TlkEntry {
	uint16_t flags = 0; // 1 text, 2 sound, 4 tokens
	ResRef sound;
	uint32_t volume = 0, pitch = 0;
	std::string text; // UTF-8
};

class TlkFile {
public:
	// encoding: iconv name; GemRB default is ISO-8859-1, EE games UTF-8.
	bool Open(std::unique_ptr<DataStream> stream, std::string encoding = "ISO-8859-1");
	uint32_t Count() const { return count; }
	uint16_t Language() const { return language; }

	bool GetEntry(uint32_t strref, TlkEntry& out) const;
	// GemRB TLKImporter::GetString minus sound playback (the caller plays entry.sound).
	std::string GetString(uint32_t strref, uint32_t flags = STR_NONE) const;
	// GemRB TLKImporter::ResolveTags: <TOKEN>, %d -> {}, strip [voice directives].
	std::string ResolveTags(const std::string& source) const;

	// Game-state tokens (CHARNAME, GABBER, gender tokens...). Return true if handled.
	using TokenResolver = std::function<bool(const std::string& token, std::string& out)>;
	void SetTokenResolver(TokenResolver r) { resolver = std::move(r); }
	std::unordered_map<std::string, std::string>& Tokens() { return tokens; } // SetToken dictionary

	// text in the table's encoding to UTF-8 (GemRB StringFromTLK uses the same encoding)
	std::string Decode(const char* data, size_t len) const;

private:
	std::unique_ptr<DataStream> str;
	std::string encoding;
	uint16_t language = 0;
	uint32_t count = 0, offset = 0;
	bool hasEndingNewline = false;
	TokenResolver resolver;
	std::unordered_map<std::string, std::string> tokens;
};

} // namespace ie
