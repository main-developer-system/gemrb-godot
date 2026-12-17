// SPDX-License-Identifier: GPL-2.0-or-later
#include "ResourceSource.h"

#include <fstream>
#include <sys/stat.h>

#include "Log.h"

#include <dirent.h>
#include <sys/stat.h>
#include <zlib.h>

namespace ie {

static std::string Lower(std::string s)
{
	for (auto& c : s) {
		if (c >= 'A' && c <= 'Z') c = char(c + 32);
	}
	return s;
}

static bool IsFile(const std::string& p)
{
	struct stat st {};
	return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

std::string ResolveCasePath(const std::string& base, const std::string& relative)
{
	std::string cur = base;
	size_t start = 0;
	while (start <= relative.size()) {
		size_t slash = relative.find('/', start);
		std::string part = relative.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
		start = slash == std::string::npos ? relative.size() + 1 : slash + 1;
		if (part.empty()) continue;
		std::string direct = cur + "/" + part;
		struct stat st {};
		if (stat(direct.c_str(), &st) == 0) {
			cur = direct;
			continue;
		}
		DIR* d = opendir(cur.c_str());
		if (!d) return {};
		std::string want = Lower(part), found;
		while (dirent* e = readdir(d)) {
			if (Lower(e->d_name) == want) {
				found = e->d_name;
				break;
			}
		}
		closedir(d);
		if (found.empty()) return {};
		cur += "/" + found;
	}
	return cur;
}

// ---------------------------------------------------------------- DirectorySource

bool DirectorySource::Open(const std::string& path, std::string desc)
{
	description = std::move(desc);
	root = path;
	DIR* d = opendir(path.c_str());
	if (!d) return false;
	while (dirent* e = readdir(d)) {
		std::string name = e->d_name;
		if (name == "." || name == "..") continue;
		files.emplace(Lower(name), name);
	}
	closedir(d);
	return true;
}

bool DirectorySource::OpenLive(const std::string& path, std::string desc)
{
	description = std::move(desc);
	root = path;
	live = true;
	struct stat st {};
	return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool DirectorySource::Has(const ResRef& ref, uint16_t type) const
{
	if (live) {
		struct stat st {};
		return stat((root + "/" + ref.Str() + "." + TypeExt(type)).c_str(), &st) == 0 && S_ISREG(st.st_mode);
	}
	return files.count(ref.Str() + "." + TypeExt(type)) != 0;
}

std::unique_ptr<DataStream> DirectorySource::Get(const ResRef& ref, uint16_t type)
{
	if (live) {
		const std::string name = ref.Str() + "." + TypeExt(type);
		std::ifstream f(root + "/" + name, std::ios::binary);
		if (!f) return nullptr;
		std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
		size_t len = bytes.size();
		return std::make_unique<DataStream>(OwnBytes(std::move(bytes)), 0, len, name);
	}
	auto it = files.find(ref.Str() + "." + TypeExt(type));
	if (it == files.end()) return nullptr;
	auto s = DataStream::OpenFile(root + "/" + it->second);
	if (s) s->filename = it->first;
	return s;
}

// ---------------------------------------------------------------- BifArchive

static bool Inflate(const uint8_t* src, size_t srcLen, std::string& out, size_t expected)
{
	size_t before = out.size();
	out.resize(before + expected);
	uLongf destLen = uLongf(expected);
	int rc = uncompress(reinterpret_cast<Bytef*>(&out[before]), &destLen, src, uLong(srcLen));
	out.resize(before + destLen);
	return rc == Z_OK;
}

bool BifArchive::Open(const std::string& path, const std::string& /*cacheDir*/)
{
	auto file = DataStream::OpenFile(path);
	if (!file) return false;
	char sig[8];
	if (!file->Read(sig, 8)) return false;

	if (std::memcmp(sig, "BIFFV1  ", 8) == 0) {
		file->Seek(0);
		stream = std::move(file);
	} else if (std::memcmp(sig, "BIF V1.0", 8) == 0) {
		// GemRB BIFImporter::DecompressBIF: one zlib stream behind a filename header.
		uint32_t fnlen, declen, complen;
		if (!file->ReadU32(fnlen) || !file->Skip(fnlen) || !file->ReadU32(declen) || !file->ReadU32(complen)) return false;
		if (file->Tell() + complen > file->Size()) return false;
		std::string out;
		if (!Inflate(file->Ptr(), complen, out, declen)) return false;
		size_t n = out.size();
		stream = std::make_unique<DataStream>(OwnBytes(std::move(out)), 0, n, file->filename);
	} else if (std::memcmp(sig, "BIFCV1.0", 8) == 0) {
		// GemRB BIFImporter::DecompressBIFC: a sequence of zlib blocks.
		uint32_t total;
		if (!file->ReadU32(total)) return false;
		std::string out;
		out.reserve(total);
		while (out.size() < total) {
			uint32_t declen, complen;
			if (!file->ReadU32(declen) || !file->ReadU32(complen)) return false;
			if (file->Tell() + complen > file->Size()) return false;
			if (!Inflate(file->Ptr(), complen, out, declen)) return false;
			file->Skip(complen);
		}
		size_t n = out.size();
		stream = std::make_unique<DataStream>(OwnBytes(std::move(out)), 0, n, file->filename);
	} else {
		return false;
	}

	if (!stream->Read(sig, 8) || std::memcmp(sig, "BIFFV1  ", 8) != 0) return false;
	uint32_t fcount, tcount, foffset;
	if (!stream->ReadU32(fcount) || !stream->ReadU32(tcount) || !stream->ReadU32(foffset)) return false;
	if (!stream->Seek(foffset)) return false;
	if (fcount == 0 && tcount == 0) return false;
	files.resize(fcount);
	tilesets.resize(tcount);
	uint16_t unknown;
	for (auto& f : files) {
		if (!stream->ReadU32(f.locator) || !stream->ReadU32(f.offset) || !stream->ReadU32(f.size) ||
		    !stream->ReadU16(f.type) || !stream->ReadU16(unknown)) return false;
	}
	for (auto& t : tilesets) {
		if (!stream->ReadU32(t.locator) || !stream->ReadU32(t.offset) || !stream->ReadU32(t.count) ||
		    !stream->ReadU32(t.tileSize) || !stream->ReadU16(t.type) || !stream->ReadU16(unknown)) return false;
	}
	return true;
}

std::unique_ptr<DataStream> BifArchive::Get(uint32_t locator, uint16_t type) const
{
	// GemRB BIFImporter::GetStream: tilesets match bits 14-19, files match bits 0-13.
	// A TIS out of a BIF is headerless raw tile data; the TIS reader handles that.
	if (type == RES_TIS) {
		uint32_t want = locator & 0xFC000;
		for (const auto& t : tilesets) {
			if ((t.locator & 0xFC000) == want) return stream->Slice(t.offset, size_t(t.tileSize) * t.count);
		}
	} else {
		uint32_t want = locator & 0x3FFF;
		for (const auto& f : files) {
			if ((f.locator & 0x3FFF) == want) return stream->Slice(f.offset, f.size);
		}
	}
	return nullptr;
}

// ---------------------------------------------------------------- KeySource

static std::string FindBif(const std::string& name, const std::vector<std::string>& roots)
{
	// GemRB KEYImporter::FindBIF: try each root, as .bif then as .cbf.
	std::string cbf = name;
	auto dot = cbf.find_last_of('.');
	cbf = (dot == std::string::npos ? cbf : cbf.substr(0, dot)) + ".cbf";
	for (const auto& root : roots) {
		for (const std::string* candidate : { &name, const_cast<const std::string*>(&cbf) }) {
			std::string p = ResolveCasePath(root, *candidate);
			if (!p.empty() && IsFile(p)) return p;
		}
	}
	return {};
}

bool KeySource::Open(const std::string& keyPath, const std::string& gamePath,
		     const std::vector<std::string>& extraPaths, const std::string& cacheDir)
{
	description = "chitin.key";
	cache = cacheDir;
	auto f = DataStream::OpenFile(keyPath);
	if (!f) {
		Log(LogLevel::Error, "KEYImporter", "Cannot open " + keyPath);
		return false;
	}
	char sig[8];
	if (!f->Read(sig, 8) || std::memcmp(sig, "KEY V1  ", 8) != 0) {
		Log(LogLevel::Error, "KEYImporter", "File has an Invalid Signature.");
		return false;
	}
	uint32_t bifCount, resCount, bifOffset, resOffset;
	if (!f->ReadU32(bifCount) || !f->ReadU32(resCount) || !f->ReadU32(bifOffset) || !f->ReadU32(resOffset)) return false;

	std::vector<std::string> roots { gamePath, gamePath + "/data" };
	roots.insert(roots.end(), extraPaths.begin(), extraPaths.end());

	bifs.resize(bifCount);
	opened.resize(bifCount);
	for (uint32_t i = 0; i < bifCount; ++i) {
		BifEntry& be = bifs[i];
		uint32_t len, nameOffset;
		uint16_t nameLen;
		if (!f->Seek(bifOffset + 12 * i) || !f->ReadU32(len) || !f->ReadU32(nameOffset) ||
		    !f->ReadU16(nameLen) || !f->ReadU16(be.locator)) return false;
		if (!f->Seek(nameOffset) || !f->ReadFixed(be.name, nameLen)) return false;
		if (!be.name.empty() && be.name[0] == '\\') be.name.erase(0, 1); // IWD ToTL
		for (auto& c : be.name) {
			if (c == '\\' || c == ':') c = '/'; // some Mac versions use ':'
		}
		be.path = FindBif(be.name, roots);
	}

	if (!f->Seek(resOffset)) return false;
	resources.reserve(resCount);
	for (uint32_t i = 0; i < resCount; ++i) {
		std::string name;
		uint16_t type;
		uint32_t locator;
		if (!f->ReadFixed(name, 8) || !f->ReadU16(type) || !f->ReadU32(locator)) return false;
		ResRef ref(name);
		if (!ref.IsEmpty()) resources.emplace(ResKey { ref, type }, locator); // first entry wins
	}
	return true;
}

bool KeySource::Has(const ResRef& ref, uint16_t type) const
{
	return resources.count(ResKey { ref, type }) != 0;
}

std::unique_ptr<DataStream> KeySource::Get(const ResRef& ref, uint16_t type)
{
	if (type == 0) return nullptr;
	auto it = resources.find(ResKey { ref, type });
	if (it == resources.end()) return nullptr;
	uint32_t locator = it->second;
	uint32_t bifnum = (locator & 0xFFF00000) >> 20;
	if (bifnum >= bifs.size()) return nullptr; // BIFF-less keyed games (demos)
	if (bifs[bifnum].path.empty()) {
		Log(LogLevel::Debug, "KEYImporter", "Cannot find " + bifs[bifnum].name + "... Resource unavailable.");
		return nullptr;
	}
	if (!opened[bifnum]) {
		auto bif = std::make_unique<BifArchive>();
		if (!bif->Open(bifs[bifnum].path, cache)) {
			Log(LogLevel::Error, "KEYImporter", "Cannot open archive " + bifs[bifnum].path);
			return nullptr;
		}
		opened[bifnum] = std::move(bif);
	}
	auto s = opened[bifnum]->Get(locator, type);
	if (s) s->filename = ref.Str() + "." + TypeExt(type);
	return s;
}

} // namespace ie
