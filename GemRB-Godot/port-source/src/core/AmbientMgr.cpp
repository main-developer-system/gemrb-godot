// SPDX-FileCopyrightText: 2004 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "AmbientMgr.h"

#include "Ambient.h"
#include "GameData.h"
#include "SpatialMonitor.h"
#include "Game.h"
#include "Interface.h"
#include "Log.h"
#include "RNG.h"

#include <cstdlib>

namespace ie {

void AmbientMgr::Reset()
{
	ambients.clear();
	AmbientsSet(ambients);
}

void AmbientMgr::UpdateVolume()
{
	SetVolume(core->GetAudioSettings().GetAmbientVolume());
}

void AmbientMgr::SetVolume(unsigned short volume)
{
	for (auto& source : ambientSources) {
		source.SetVolume(volume);
	}
}

void AmbientMgr::AmbientsSet(const std::vector<Ambient*>& a)
{
	ambientSources.clear();
	ambientSources.reserve(a.size());

	for (auto& source : a) {
		ambientSources.emplace_back(source, bufferCache);
	}
}

void AmbientMgr::RemoveAmbients(const std::vector<Ambient*>& oldAmbients)
{
	// manually deleting ambientSources as regenerating them causes a several second pause
	for (auto it = ambientSources.begin(); it != ambientSources.end();) {
		bool deleted = false;
		for (const auto& ambient : oldAmbients) {
			if (it->GetAmbient() == ambient) {
				it = ambientSources.erase(it);
				deleted = true;
				break;
			}
		}
		if (!deleted) ++it;
	}

	for (auto it = ambients.begin(); it != ambients.end();) {
		bool deleted = false;
		for (const auto& ambient : oldAmbients) {
			if (*it == ambient) {
				// memory freeing is left to the user if needed
				it = ambients.erase(it);
				deleted = true;
				break;
			}
		}
		if (!deleted) ++it;
	}
}


void AmbientMgr::SetAmbients(const std::vector<Ambient*>& a)
{
	ambients = a;
	AmbientsSet(ambients);
	Activate();
}

void AmbientMgr::Activate(StringView name)
{
	for (const auto& ambient : ambients) {
		if (ambient->GetName() == name) {
			ambient->SetActive();
			break;
		}
	}
	nextTick = 0;
}

void AmbientMgr::Activate()
{
	active = true;
	nextTick = 0;
}

void AmbientMgr::Deactivate(StringView name)
{
	for (const auto& ambient : ambients) {
		if (ambient->GetName() == name) {
			ambient->SetInactive();
			break;
		}
	}
	nextTick = 0;
}

void AmbientMgr::Deactivate()
{
	active = false;
	HardStop();
}

bool AmbientMgr::IsActive(StringView name) const
{
	for (const auto& ambient : ambients) {
		if (ambient->GetName() == name) {
			return ambient->GetFlags() & IE_AMBI_ENABLED;
		}
	}
	return false;
}

void AmbientMgr::HardStop()
{
	for (auto& source : ambientSources) {
		source.HardStop();
	}
}

void AmbientMgr::Update()
{
	const tick_t time = GetMilliseconds();
	if (time < nextTick) return;
	nextTick = time + Tick(time);
}

tick_t AmbientMgr::Tick(tick_t ticks)
{
	tick_t delay = 60000; // wait one minute if all sources are off

	if (!active) {
		return delay;
	}

	auto pos = core->GetAudioDrv()->GetListenerPosition();

	const Game* game = core->GetGame();
	ieDword timeslice = 0;
	if (game) {
		timeslice = SCHEDULE_MASK(game->GameTime);
	}

	for (auto& source : ambientSources) {
		tick_t newdelay = source.Tick(ticks, { pos.x, pos.y }, timeslice);
		if (newdelay < delay) delay = newdelay;
	}
	return delay;
}

// AmbientSource implementation
//
tick_t AmbientMgr::AmbientSource::Tick(tick_t ticks, Point listener, ieDword timeslice)
{
	// if we are out of sounds do nothing
	if (ambient->sounds.empty()) {
		return std::numeric_limits<tick_t>::max();
	}

	if (!(ambient->GetFlags() & IE_AMBI_ENABLED) || !(ambient->GetAppearance() & timeslice)) {
		// disabled

		if (source && !source->HasFinishedPlaying()) {
			source->Stop();
		}
		return std::numeric_limits<tick_t>::max();
	}

	tick_t interval = ambient->GetInterval();
	if (lastticks == 0) {
		// initialize
		lastticks = ticks;
		if (interval > 0) {
			nextdelay = ambient->GetTotalInterval();
		}
	}

	if (lastticks + nextdelay > ticks) { // keep waiting
		return lastticks + nextdelay - ticks;
	}

	lastticks = ticks;

	if (ambient->GetFlags() & IE_AMBI_RANDOM) {
		nextref = RAND<size_t>(0, ambient->sounds.size() - 1);
	} else if (++nextref >= ambient->sounds.size()) {
		nextref = 0;
	}

	if (interval > 0) {
		nextdelay = ambient->GetTotalInterval();
	} else {
		// let's wait a second by default if anything goes wrong
		nextdelay = 1000;
	}

	if (!(ambient->GetFlags() & IE_AMBI_MAIN) && !IsHeard(listener)) { // we are out of range
		// release stream if we're inactive for a while
		if (source && !source->HasFinishedPlaying()) {
			source->Stop();
		}
		return nextdelay;
	}

	if (source && !source->HasFinishedPlaying()) {
		return nextdelay;
	}

	auto& settings = core->GetAudioSettings();
	auto volume = settings.GetAmbientVolume();
	auto loop = (ambient->GetFlags() & IE_AMBI_LOOPING) > 0;
	auto ambientGain = ambient->GetTotalGain();

	auto config =
		ambient->GetFlags() & IE_AMBI_MAIN ? settings.ConfigPresetMainAmbient(ambientGain, loop) : settings.ConfigPresetPointAmbient(ambientGain, ambient->GetOrigin(), ambient->radius, loop);
	gain = config.channelVolume;

	if (!source) {
		// we need to allocate a stream
		source = core->GetAudioDrv()->CreatePlaybackSource(config);

		if (!source) {
			// Try again later
			return nextdelay;
		}

		auto game = core->GetGame();
		core->GetAudioSpatialMonitor().AddHandleToMonitor(source, game->CurrentArea);
	} else if (ambient->gainVariance != 0) {
		SetVolume(volume);
	}
	if (ambient->pitchVariance != 0) {
		source->SetPitch(ambient->GetTotalPitch());
	}

	tick_t length = Enqueue(config);

	if (interval == 0) { // continuous ambient
		nextdelay = length;
	}

	return nextdelay;
}

BufferCacheEntry AmbientMgr::AmbientSource::GetBuffer(ResRef resource, const AudioPlaybackConfig& config) const
{
	auto entry = bufferCache.get().Lookup(resource.c_str());
	if (entry) {
		return *entry;
	}

	ResourceHolder<SoundMgr> acm = core->gamedata->GetResourceHolder<SoundMgr>(resource);
	if (!acm) {
		return {};
	}

	auto length = acm->GetLengthMs();
	auto handle = core->GetAudioDrv()->LoadSound(std::move(acm), config);
	if (!handle) {
		return {};
	}

	bufferCache.get().SetAt(resource.c_str(), std::move(handle), length);

	return *bufferCache.get().Lookup(resource.c_str());
}

// enqueues a random sound and returns its length
tick_t AmbientMgr::AmbientSource::Enqueue(const AudioPlaybackConfig& config)
{
	auto cacheEntry = GetBuffer(ambient->sounds[nextref], config);
	if (!cacheEntry.handle) {
		return -1;
	}

	source->Enqueue(cacheEntry.handle);
	static const bool debug = std::getenv("GEMRB_SOUND_DEBUG") != nullptr;
	if (debug) {
		Log(LogLevel::Message, "Ambient", "{}: {} at {}.{}{}, radius {}, volume {}, {} ms", ambient->GetName(), ambient->sounds[nextref], config.position.x, config.position.y, config.spatial ? "" : " (whole area)", config.muteDistance, config.channelVolume * config.masterVolume / 100, cacheEntry.length);
	}

	return cacheEntry.length;
}

bool AmbientMgr::AmbientSource::IsHeard(const Point& listener) const
{
	return Distance(listener, ambient->GetOrigin()) <= ambient->GetRadius();
}

void AmbientMgr::AmbientSource::HardStop()
{
	if (source) {
		source->Stop();
		source.reset();
	}
}

void AmbientMgr::AmbientSource::SetVolume(unsigned short volume)
{
	if (source) {
		source->SetVolume(volume * gain / 100);
	}
}

}
