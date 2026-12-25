// SPDX-License-Identifier: GPL-2.0-or-later
#include "Log.h"

#include <cstdio>
#include <cstdlib>

namespace ie {

namespace {
// GemRB's -l option: IE_LOG_LEVEL=<0..5> in the environment (4 shows the combat log)
LogLevel InitialLevel()
{
	const char* env = std::getenv("IE_LOG_LEVEL");
	if (env && *env >= '0' && *env <= '5') return LogLevel(*env - '0');
	return LogLevel::Message;
}
LogLevel gMax = InitialLevel();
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
