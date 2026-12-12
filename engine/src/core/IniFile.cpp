// SPDX-License-Identifier: GPL-2.0-or-later
#include "IniFile.h"

#include "Log.h"
#include "Tables.h"

#include <cstdlib>

namespace ie {

static std::string Lower(std::string s)
{
	for (auto& c : s) {
		if (c >= 'A' && c <= 'Z') c = char(c + 32);
	}
	return s;
}

const std::string* IniFile::Section::Get(const std::string& key) const
{
	auto it = values.find(Lower(key));
	return it == values.end() ? nullptr : &it->second;
}

// GemRB KeyValueGroup::AddLine. Returns false for a line without '='.
static bool AddLine(IniFile::Section& sec, const std::string& line)
{
	size_t eq = line.find('=');
	if (eq == std::string::npos) return false;
	size_t keyStart = line.find_first_not_of(' ');
	if (keyStart == std::string::npos) return true;
	std::string key = line.substr(keyStart, eq - keyStart);
	size_t keyEnd = key.find_last_not_of(" \n\t\r");
	key = keyEnd == std::string::npos ? std::string() : key.substr(0, keyEnd + 1);
	size_t valueStart = line.find_first_not_of(' ', eq + 1);
	if (valueStart == std::string::npos) return true;
	size_t valueEnd = line.find_last_not_of(' ');
	if (valueEnd == std::string::npos) return true;
	std::string lk = Lower(key);
	if (!sec.values.count(lk)) sec.keyOrder.push_back(key);
	sec.values[lk] = line.substr(valueStart, valueEnd - valueStart + 1);
	return true;
}

bool IniFile::Open(DataStream& str)
{
	std::string line;
	bool startedSection = false;
	while (str.ReadLine(line)) {
		if (line.empty() || line[0] == ';') continue;
		if (line[0] == '[') {
			auto pos = line.find(']');
			std::string tag = line.substr(1, pos == std::string::npos ? std::string::npos : pos - 1);
			if (startedSection) {
				// GemRB drops a section that got no key lines (pst ar0502.ini garbage)
				Log(LogLevel::Warning, "INIImporter", "Skipping empty section in '" + str.filename + "', entry: '" + sections.back().name + "'");
				sections.pop_back();
			}
			startedSection = true;
			sections.push_back(Section { std::move(tag), {}, {} });
			continue;
		}
		if (sections.empty()) continue;
		if (AddLine(sections.back(), line)) {
			startedSection = false;
		} else {
			Log(LogLevel::Error, "INIImporter", "Bad Line in file: " + str.filename + ", Section: [" + sections.back().name + "], Entry: '" + line + "'");
		}
	}
	return true;
}

const IniFile::Section* IniFile::Find(const std::string& tag) const
{
	for (const auto& s : sections) {
		if (EqualsNoCase(s.name, tag)) return &s; // first match, as GemRB's find_if
	}
	return nullptr;
}

std::string IniFile::GetString(const std::string& tag, const std::string& key, const std::string& def) const
{
	const Section* s = Find(tag);
	const std::string* v = s ? s->Get(key) : nullptr;
	return v ? *v : def;
}

int IniFile::GetInt(const std::string& tag, const std::string& key, int def) const
{
	const Section* s = Find(tag);
	const std::string* v = s ? s->Get(key) : nullptr;
	return v ? std::atoi(v->c_str()) : def;
}

float IniFile::GetFloat(const std::string& tag, const std::string& key, float def) const
{
	const Section* s = Find(tag);
	const std::string* v = s ? s->Get(key) : nullptr;
	return v ? float(std::atof(v->c_str())) : def;
}

bool IniFile::GetBool(const std::string& tag, const std::string& key, bool def) const
{
	const Section* s = Find(tag);
	const std::string* v = s ? s->Get(key) : nullptr;
	if (!v) return def;
	if (EqualsNoCase(*v, "true")) return true;
	if (EqualsNoCase(*v, "false")) return false;
	return std::atoi(v->c_str()) != 0;
}

} // namespace ie
