// SPDX-License-Identifier: GPL-2.0-or-later
// Minimal logging (GemRB core/Logging). The Godot layer installs a sink that
// forwards to print/push_warning/push_error; the default sink writes to stderr.
#pragma once

#include <functional>
#include <string>

namespace ie {

enum class LogLevel { Fatal, Error, Warning, Message, Combat, Debug };

using LogSink = std::function<void(LogLevel, const std::string& owner, const std::string& msg)>;
void SetLogSink(LogSink sink);
void SetLogLevel(LogLevel maxLevel);
void Log(LogLevel level, const std::string& owner, const std::string& msg);

} // namespace ie
