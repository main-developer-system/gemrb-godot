// SPDX-License-Identifier: GPL-2.0-or-later
#include "Log.h"

#include <cstdio>

namespace ie {

namespace {
LogLevel gMax = LogLevel::Message;
const char* kNames[] = { "FATAL", "ERROR", "WARNING", "MESSAGE", "COMBAT", "DEBUG" };
LogSink gSink = [](LogLevel l, const std::string& owner, const std::string& msg) {
	std::fprintf(stderr, "[%s/%s]: %s\n", owner.c_str(), kNames[int(l)], msg.c_str());
};
} // namespace

void SetLogSink(LogSink sink) { gSink = std::move(sink); }
void SetLogLevel(LogLevel maxLevel) { gMax = maxLevel; }

bool LogLevelEnabled(LogLevel level) { return int(level) <= int(gMax) && gSink; }

void Log(LogLevel level, const std::string& owner, const std::string& msg)
{
	if (int(level) > int(gMax) || !gSink) return;
	gSink(level, owner, msg);
}

} // namespace ie
