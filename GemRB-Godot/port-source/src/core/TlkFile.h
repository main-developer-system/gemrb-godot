// SPDX-License-Identifier: GPL-2.0-or-later
// dialog.tlk string table (GemRB plugins/TLKImporter). Token resolution needs live game
// state (speaker, party, stats); it goes through a TokenResolver installed by the game
// layer later. Until then only the token dictionary and fixed tokens are resolved.
#pragma once

#include "DataStream.h"
#include "ResRef.h"
#include "StringMgr.h"
#include "ie_types.h"

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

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
	// whether any entry carries the "has tokens" mark (type bit 4)
	bool HasTagMarks() const;
	std::string GetString(uint32_t strref, uint32_t flags = STR_NONE) const;
	// GemRB TLKImporter::ResolveTags: <TOKEN>, %d -> {}, strip [voice directives].
	std::string ResolveTags(const std::string& source) const;

	// Game-state tokens (CHARNAME, GABBER, gender tokens...). Return true if handled.
	using TokenResolver = std::function<bool(const std::string& token, std::string& out)>;
	void SetTokenResolver(TokenResolver r) { resolver = std::move(r); }
	std::unordered_map<std::string, std::string>& Tokens() { return tokens; } // SetToken dictionary

	// text in the table's encoding to UTF-8 (GemRB StringFromTLK uses the same encoding)
	std::string Decode(const char* data, size_t len) const;
	// UTF-8 to the table's encoding (GemRB TLKStringFromString)
	std::string Encode(const std::string& utf8) const;

	// GemRB TLKImporter::UpdateString and GetNextStrRef: custom strings (user journal
	// entries, map notes, biographies) in the override table (CTlkOverride)
	uint32_t UpdateString(uint32_t strref, const std::string& utf8) const;
	uint32_t GetNextStrRef() const;
	// GemRB TLKImporter::GetStringBlock: the text and the entry's sound
	StringBlock GetStringBlock(ieStrRef strref, STRING_FLAGS flags = STRING_FLAGS::NONE) const;
	// GemRB TLKImporter::CloseAux / OpenAux: the override table is dropped when a game is
	// loaded, then reopened from the cache, where the loaded save put its default.toh/.tot
	void CloseAux() const;
	void OpenAux() const;

	// GemRB CTlkOverride: default.toh (headers) and default.tot (512-byte segments). GemRB keeps
	// them as files in its cache, which it empties at startup and copies into saves; here they
	// are the same bytes in memory until saving is ported (save games carry them)
	class Override {
	public:
		Override();
		// CTlkOverride::Init: the files from the cache, if there are any
		void Load(std::vector<uint8_t> hdr, std::vector<uint8_t> text);
		// GemRB writes these files in the cache as it changes them: they are written
		// after each change, so CompressSave puts them in the save
		void Flush() const;
		std::string ResolveAuxString(uint32_t strref);
		uint32_t UpdateString(uint32_t strref, const std::string& value);
		uint32_t GetNextStrRef();
		std::vector<uint8_t> toh, tot;

	private:
		uint32_t AuxCount = 0;
		uint32_t FreeOffset = 0xffffffff;
		uint32_t NextStrRef = 0xffffffff;
		uint32_t GetNewStrRef(uint32_t strref);
		uint32_t LocateString(uint32_t strref) const;
		uint32_t ClaimFreeSegment();
		void ReleaseSegment(uint32_t offset);
		uint32_t GetLength(uint32_t offset) const;
		uint32_t Dword(const std::vector<uint8_t>& b, size_t at) const;
		void SetDword(std::vector<uint8_t>& b, size_t at, uint32_t v);
	};

private:
	mutable std::unique_ptr<Override> overrideTLK = std::make_unique<Override>();
	std::unique_ptr<DataStream> str;
	std::string encoding;
	uint16_t language = 0;
	uint32_t count = 0, offset = 0;
	bool hasEndingNewline = false;
	TokenResolver resolver;
	std::unordered_map<std::string, std::string> tokens;
};

} // namespace ie
