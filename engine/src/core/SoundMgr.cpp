// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB finds its sound readers through the plugin manager: ACMReader takes .acm and .wav
// (Interplay's WAVC), WavPCMReader takes plain .wav. OGGReader (the Enhanced Editions) is
// not ported: it needs the Vorbis library.
#include "SoundMgr.h"

#include "ACMReader.h"
#include "GameData.h"
#include "Interface.h"
#include "Log.h"
#include "VFS.h"
#include "WAVReader.h"

namespace ie {

ResourceHolder<SoundMgr> GameData::SoundHolder(const std::string& name, bool silent) const
{
	if (name.find(PathDelimiter) != std::string::npos) return OpenSoundFile(PathJoin(core->config.GamePath, "sounds", name));
	const auto open = [&](uint16_t type, std::shared_ptr<SoundMgr> reader) {
		auto s = rm.Get(ResRef(name), type);
		return s && reader->Open(s.release()) ? reader : nullptr;
	};
	if (auto r = open(IE_ACM_CLASS_ID, std::make_shared<ACMReader>())) return r;
	if (auto r = open(IE_WAV_CLASS_ID, std::make_shared<ACMReader>())) return r;
	if (auto r = open(IE_WAV_CLASS_ID, std::make_shared<WavPCMReader>())) return r;
	if (!silent) Log(LogLevel::Warning, "ResourceManager", "Couldn't find or read sound '{}'.", name);
	return nullptr;
}

bool GameData::SoundExists(const std::string& name) const
{
	if (name.find(PathDelimiter) != std::string::npos) return OpenSoundFile(PathJoin(core->config.GamePath, "sounds", name)) != nullptr;
	return rm.Exists(ResRef(name), IE_WAV_CLASS_ID);
}

std::shared_ptr<SoundMgr> OpenSoundFile(const path_t& path)
{
	const auto open = [&](const char* ext, std::shared_ptr<SoundMgr> reader) {
		const size_t slash = path.find_last_of('/');
		const std::string file = ResolveCasePath(path.substr(0, slash), path.substr(slash + 1) + ext);
		auto s = file.empty() ? nullptr : DataStream::OpenFile(file);
		return s && reader->Open(s.release()) ? reader : nullptr;
	};
	if (auto r = open(".acm", std::make_shared<ACMReader>())) return r;
	if (auto r = open(".wav", std::make_shared<ACMReader>())) return r;
	if (auto r = open(".wav", std::make_shared<WavPCMReader>())) return r;
	return nullptr;
}

}
