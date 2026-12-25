// SPDX-License-Identifier: GPL-2.0-or-later
// Resource-layer checks against a real install. Usage:
//   resource_tests <gamePath> <gemrbDataPath>
#include "../src/core/Log.h"
#include "../src/core/ResourceManager.h"
#include "../src/core/Tables.h"
#include "../src/core/TlkFile.h"

#include <chrono>
#include <cstdio>
#include <string>

using namespace ie;

static int failures = 0;
#define CHECK(cond, msg) \
	do { \
		if (!(cond)) { \
			std::printf("FAIL: %s (%s:%d)\n", msg, __FILE__, __LINE__); \
			++failures; \
		} else { \
			std::printf("ok:   %s\n", msg); \
		} \
	} while (0)

static void TestExplode()
{
	auto v = Explode("a  b c", ' ');
	CHECK(v.size() == 3 && v[0] == "a" && v[1] == "b" && v[2] == "c", "Explode collapses runs of spaces");
	v = Explode("1 two words here", ' ', 1);
	CHECK(v.size() == 2 && v[1] == "two words here", "Explode limit keeps remainder");
	v = Explode("x y ", ' ');
	CHECK(v.size() == 3 && v[2].empty(), "Explode trailing space yields empty element (as GemRB)");
	v = Explode("   ", ' ');
	CHECK(v.empty(), "Explode whitespace-only is empty");
}

int main(int argc, char** argv)
{
	if (argc < 3) {
		std::printf("usage: %s <gamePath> <gemrbDataPath>\n", argv[0]);
		return 2;
	}
	SetLogLevel(LogLevel::Warning);
	TestExplode();

	ResourceConfig cfg;
	cfg.gamePath = argv[1];
	cfg.gemrbDataPath = argv[2];
	cfg.gameType = "bg2";
	ResourceManager rm;
	auto t0 = std::chrono::steady_clock::now();
	bool ok = rm.Init(cfg);
	auto t1 = std::chrono::steady_clock::now();
	CHECK(ok, "ResourceManager::Init with chitin.key");
	if (!ok) return 1;
	std::printf("      init took %.2f ms, %zu sources\n",
		    std::chrono::duration<double, std::milli>(t1 - t0).count(), rm.Sources().size());
	for (const auto& s : rm.Sources()) std::printf("      source: %s\n", s->Description().c_str());

	const KeySource* key = rm.Key();
	size_t found = 0;
	for (const auto& b : key->Bifs()) found += !b.path.empty();
	std::printf("      key: %zu bifs (%zu on disk), %zu resources\n", key->Bifs().size(), found, key->ResourceCount());
	CHECK(key->Bifs().size() == 111, "key lists 111 bifs");

	// Every resource whose BIF is present must open and slice within bounds.
	size_t opened = 0, missingBif = 0, failed = 0, bytes = 0;
	t0 = std::chrono::steady_clock::now();
	for (const auto& [k, loc] : key->Resources()) {
		uint32_t bif = loc >> 20;
		if (bif >= key->Bifs().size() || key->Bifs()[bif].path.empty()) {
			++missingBif;
			continue;
		}
		auto s = const_cast<KeySource*>(key)->Get(k.ref, k.type);
		if (s) {
			++opened;
			bytes += s->Size();
		} else {
			++failed;
		}
	}
	t1 = std::chrono::steady_clock::now();
	std::printf("      opened %zu resources (%.1f MB) in %.1f ms; %zu in absent bifs; %zu failed\n", opened,
		    bytes / 1048576.0, std::chrono::duration<double, std::milli>(t1 - t0).count(), missingBif, failed);
	CHECK(failed == 0, "every resource in a present BIF opens");

	// 2DA
	auto s = rm.Get(ResRef("XPLEVEL"), RES_2DA);
	CHECK(s != nullptr, "xplevel.2da found");
	if (s) {
		Table2DA t;
		t.Open(*s);
		std::printf("      xplevel: %u rows, %u cols, default '%s', from %s\n", t.GetRowCount(), t.GetColNamesCount(),
			    t.QueryDefault().c_str(), rm.SourceOf(ResRef("XPLEVEL"), RES_2DA).c_str());
		CHECK(t.GetRowCount() > 5 && t.GetColNamesCount() > 10, "xplevel has rows and level columns");
		CHECK(t.QueryField("MAGE", "2") == "2500", "xplevel MAGE level 2 = 2500 XP");
		CHECK(t.QueryField("NOPE", "2") == t.QueryDefault(), "missing row returns default");
	}

	// IDS
	s = rm.Get(ResRef("EA"), RES_IDS);
	CHECK(s != nullptr, "ea.ids found");
	if (s) {
		IdsTable ids;
		ids.Open(*s);
		std::printf("      ea.ids: %zu symbols\n", ids.GetSize());
		CHECK(ids.GetValue("PC") == 2, "EA PC = 2");
		CHECK(ids.GetValue("enemy") == 255, "EA ENEMY = 255 (case-insensitive)");
		CHECK(ids.GetValue(2) == "pc", "EA 2 -> pc (lowercased)");
	}

	// TLK
	TlkFile tlk;
	std::string tlkPath = ResolveCasePath(cfg.gamePath, "dialog.tlk");
	ok = tlk.Open(DataStream::OpenFile(tlkPath));
	CHECK(ok, "dialog.tlk opens");
	if (ok) {
		std::printf("      dialog.tlk: %u strings, language %u\n", tlk.Count(), tlk.Language());
		std::string s1 = tlk.GetString(1);
		std::printf("      strref 1: \"%s\"\n", s1.substr(0, 80).c_str());
		CHECK(!s1.empty(), "strref 1 has text");
		CHECK(tlk.GetString(0).empty(), "strref 0 is empty without ALLOW_ZERO");
		// GemRB CTlkOverride: custom strings (user journal notes, map notes)
		const uint32_t ref1 = tlk.UpdateString(tlk.GetNextStrRef(), "A note \xC3\xA9t\xC3\xA9");
		CHECK(ref1 >= 450000 && tlk.GetString(ref1) == "A note \xC3\xA9t\xC3\xA9", "custom string round-trips through the override table");
		std::string longText(1300, 'x');
		longText += "end";
		const uint32_t ref2 = tlk.UpdateString(tlk.GetNextStrRef(), longText);
		CHECK(ref2 == ref1 + 2 && tlk.GetString(ref2) == longText, "a custom string over three segments");
		tlk.UpdateString(ref2, "short");
		CHECK(tlk.GetString(ref2) == "short" && tlk.GetString(ref1) == "A note \xC3\xA9t\xC3\xA9", "rewriting a string frees its extra segments");
		const uint32_t ref3 = tlk.UpdateString(tlk.GetNextStrRef(), std::string(700, 'y'));
		CHECK(tlk.GetString(ref3) == std::string(700, 'y') && tlk.GetString(ref2) == "short", "freed segments are reused");
		tlk.Tokens()["CHARNAME"] = "Ylva";
		CHECK(tlk.ResolveTags("Hi <CHARNAME>, %d gold [VOICE01]!") == "Hi Ylva, {} gold !", "ResolveTags tokens/%d/voice");
		size_t nonEmpty = 0;
		t0 = std::chrono::steady_clock::now();
		for (uint32_t i = 0; i < tlk.Count(); ++i) nonEmpty += !tlk.GetString(i, STR_ALLOW_ZERO).empty();
		t1 = std::chrono::steady_clock::now();
		std::printf("      decoded all strings: %zu non-empty in %.1f ms\n", nonEmpty,
			    std::chrono::duration<double, std::milli>(t1 - t0).count());
	}

	std::printf("\n%s (%d failures)\n", failures ? "FAILED" : "ALL PASSED", failures);
	return failures ? 1 : 0;
}
