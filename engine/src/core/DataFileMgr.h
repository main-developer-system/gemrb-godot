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

// what GetKeyAsString answers. GemRB's StringView is null when neither the key nor a
// default exists, which its callers test; this keeps that apart from an empty value.
struct IniText : public std::string {
	IniText() = default;
	IniText(std::string s, bool set)
		: std::string(std::move(s)), isSet(set) {}
	explicit operator bool() const noexcept { return isSet; }

private:
	bool isSet = false;
};

class DataFileMgr : public Plugin {
public:
	using KeyValueGroup = IniFile::Section;
	const KeyValueGroup* find(const auto& Tag) const { return ini.Find(Str(Tag)); }
	bool Open(std::unique_ptr<DataStream> stream)
	{
		if (!stream) return false;
		return ini.Open(*stream);
	}
	size_t GetTagsCount() const { return ini.Sections().size(); }
	IniText GetKeyAsString(const auto& Tag, const auto& Key, std::string_view Default = {}) const
	{
		const KeyValueGroup* group = find(Tag);
		const std::string* value = group ? group->Get(Str(Key)) : nullptr;
		if (value) return { *value, true };
		return { std::string(Default), Default.data() != nullptr };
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
