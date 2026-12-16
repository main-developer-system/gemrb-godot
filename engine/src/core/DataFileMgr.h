// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB DataFileMgr.h: INI files read by key. GemRB's INIImporter plugin is our IniFile
// (IniFile.h), which this wraps with GemRB's interface.
#ifndef DATAFILEMGR_H
#define DATAFILEMGR_H

#include "Common.h"
#include "IniFile.h"
#include "Plugin.h"
#include "SClassID.h"

#include <memory>
#include <string>
#include <string_view>

namespace ie {

class DataFileMgr : public Plugin {
public:
	bool Open(std::unique_ptr<DataStream> stream)
	{
		if (!stream) return false;
		return ini.Open(*stream);
	}
	size_t GetTagsCount() const { return ini.Sections().size(); }
	std::string GetKeyAsString(const auto& Tag, const auto& Key, std::string_view Default = {}) const
	{
		return ini.GetString(Str(Tag), Str(Key), std::string(Default));
	}
	int GetKeyAsInt(const auto& Tag, const auto& Key, int Default) const
	{
		return ini.GetInt(Str(Tag), Str(Key), Default);
	}
	float GetKeyAsFloat(const auto& Tag, const auto& Key, float Default) const
	{
		return ini.GetFloat(Str(Tag), Str(Key), Default);
	}
	bool GetKeyAsBool(const auto& Tag, const auto& Key, bool Default) const
	{
		return ini.GetBool(Str(Tag), Str(Key), Default);
	}

private:
	// GemRB passes StringViews; tags and keys come as views and as fixed strings
	static std::string Str(std::string_view s) { return std::string(s); }
	template<typename S>
		requires requires(const S& s) { s.view(); }
	static std::string Str(const S& s) { return std::string(s.view()); }

	IniFile ini;
};

// PluginMgr: the INI class id makes a DataFileMgr
template<>
inline PluginHolder<DataFileMgr> MakePluginHolder<DataFileMgr>(int classID)
{
	if (classID != IE_INI_CLASS_ID) return nullptr;
	return std::make_shared<DataFileMgr>();
}

} // namespace ie

#endif
