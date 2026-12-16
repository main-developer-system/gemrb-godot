// SPDX-License-Identifier: GPL-2.0-or-later
// Minimal logging (GemRB core/Logging). The Godot layer installs a sink that
// forwards to print/push_warning/push_error; the default sink writes to stderr.
#pragma once

#include <cstdlib>
#include <format>
#include <functional>
#include <string>

namespace ie {

enum class LogLevel { Fatal, Error, Warning, Message, Combat, Debug };

using LogSink = std::function<void(LogLevel, const std::string& owner, const std::string& msg)>;
void SetLogSink(LogSink sink);
void SetLogLevel(LogLevel maxLevel);
// Logging.h FlushLogs: our sink writes each message as it comes, so there is nothing queued
inline void FlushLogs() {}
void Log(LogLevel level, const std::string& owner, const std::string& msg);
bool LogLevelEnabled(LogLevel level);

// GemRB's formatting Log(level, owner, fmt, args...)
template<typename... ARGS>
	requires(sizeof...(ARGS) > 0)
void Log(LogLevel level, const std::string& owner, std::format_string<ARGS...> fmt, ARGS&&... args)
{
	if (!LogLevelEnabled(level)) return;
	Log(level, owner, std::format(fmt, std::forward<ARGS>(args)...));
}

// GemRB Logging.h error(): log an error and exit
template<typename... ARGS>
[[noreturn]] void error(const char* owner, std::format_string<ARGS...> fmt, ARGS&&... args)
{
	Log(LogLevel::Fatal, owner, std::format(fmt, std::forward<ARGS>(args)...));
	std::exit(1);
}

// GemRB level names
constexpr LogLevel FATAL = LogLevel::Fatal;
constexpr LogLevel ERROR = LogLevel::Error;
constexpr LogLevel WARNING = LogLevel::Warning;
constexpr LogLevel MESSAGE = LogLevel::Message;
constexpr LogLevel COMBAT = LogLevel::Combat;
constexpr LogLevel DEBUG = LogLevel::Debug;

} // namespace ie
