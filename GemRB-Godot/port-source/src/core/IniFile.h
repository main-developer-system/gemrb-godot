// SPDX-License-Identifier: GPL-2.0-or-later
// INI files (GemRB plugins/INIImporter + core/DataFileMgr KeyValueGroup).
// Sections and keys are case-insensitive; a later duplicate key overwrites.
#pragma once

#include "DataStream.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace ie {

class IniFile {
public:
	struct Section {
		std::string name;
		std::unordered_map<std::string, std::string> values; // lowercased key
		std::vector<std::string> keyOrder;                   // original spelling, insertion order
		const std::string* Get(const std::string& key) const;
	};

	bool Open(DataStream& str);
	const Section* Find(const std::string& tag) const;
	const std::vector<Section>& Sections() const { return sections; }

	std::string GetString(const std::string& tag, const std::string& key, const std::string& def = {}) const;
	int GetInt(const std::string& tag, const std::string& key, int def) const;      // atoi
	float GetFloat(const std::string& tag, const std::string& key, float def) const; // atof
	bool GetBool(const std::string& tag, const std::string& key, bool def) const;    // true/false or atoi != 0

private:
	std::vector<Section> sections;
};

} // namespace ie
