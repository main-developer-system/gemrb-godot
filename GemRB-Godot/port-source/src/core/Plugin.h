// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Plugin.h, PluginMgr.h: the importer base classes. GemRB loads importers as
// plugins by resource class id; the port links them in and MakePluginHolder picks the
// one class each id names (specialised next to each importer).
#pragma once

#include "DataStream.h"

#include <memory>
#include <type_traits>

namespace ie {

class Plugin {
public:
	virtual ~Plugin() = default;
};

template<typename T>
using PluginHolder = std::shared_ptr<T>;

class ImporterBase : public Plugin {
protected:
	DataStream* str = nullptr;
	virtual bool Import(DataStream* stream) = 0;

public:
	bool Open(DataStream* stream) noexcept
	{
		delete str;
		str = stream;
		if (!str) return false;
		return Import(str);
	}

	~ImporterBase() override
	{
		delete str;
	}
};

// PluginMgr::GetPlugin / MakePluginHolder<T>(classID)
template<class T>
PluginHolder<T> MakePluginHolder(int classID);

// PluginMgr.h GetImporter: a fresh importer for the class id, opened on str when given
// (GemRB's ImporterPlugin::GetImporter; the importer then owns str, and str is deleted
// when there is no importer or it fails to open it).
template<typename T>
PluginHolder<T> GetImporter(int classID)
{
	return MakePluginHolder<T>(classID);
}

template<typename T>
PluginHolder<T> GetImporter(int classID, DataStream* str)
{
	if (!str) return nullptr;
	auto plugin = MakePluginHolder<T>(classID);
	if (!plugin) {
		delete str;
		return nullptr;
	}
	if (!plugin->Open(str)) return nullptr;
	return plugin;
}

} // namespace ie
