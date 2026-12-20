#pragma once

#include <string>

namespace cmo::log {

enum class Level : int {
    Error = 0,
    Info = 1,
    Debug = 2,
};

void Init(const std::wstring& logFilePath, bool enabled, Level maxLevel);
void Shutdown();

void Write(Level level, const char* fmt, ...);

inline void Error(const char* fmt, ...) {
    // Forwarded via macro below; prefer CMO_LOG_* macros.
    (void)fmt;
}

} // namespace cmo::log

#define CMO_LOG_ERROR(fmt, ...) ::cmo::log::Write(::cmo::log::Level::Error, fmt, ##__VA_ARGS__)
#define CMO_LOG_INFO(fmt, ...)  ::cmo::log::Write(::cmo::log::Level::Info,  fmt, ##__VA_ARGS__)
#define CMO_LOG_DEBUG(fmt, ...) ::cmo::log::Write(::cmo::log::Level::Debug, fmt, ##__VA_ARGS__)
