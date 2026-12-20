#include "core/log.h"

#include <Windows.h>
#include <cstdarg>
#include <cstdio>
#include <mutex>

namespace cmo::log {

namespace {

std::mutex g_logMutex;
FILE* g_logFile = nullptr;
bool g_enabled = false;
Level g_maxLevel = Level::Info;

const char* LevelToTag(Level level) {
    switch (level) {
        case Level::Error: return "ERROR";
        case Level::Info:  return "INFO ";
        case Level::Debug: return "DEBUG";
        default:           return "INFO ";
    }
}

} // namespace

void Init(const std::wstring& logFilePath, bool enabled, Level maxLevel) {
    std::lock_guard<std::mutex> lock(g_logMutex);
    g_enabled = enabled;
    g_maxLevel = maxLevel;

    if (g_logFile != nullptr) {
        std::fclose(g_logFile);
        g_logFile = nullptr;
    }

    if (!g_enabled || logFilePath.empty()) {
        return;
    }

    _wfopen_s(&g_logFile, logFilePath.c_str(), L"w");
}

void Shutdown() {
    std::lock_guard<std::mutex> lock(g_logMutex);
    if (g_logFile != nullptr) {
        std::fflush(g_logFile);
        std::fclose(g_logFile);
        g_logFile = nullptr;
    }
    g_enabled = false;
}

void Write(Level level, const char* fmt, ...) {
    std::lock_guard<std::mutex> lock(g_logMutex);
    if (!g_enabled || g_logFile == nullptr) {
        return;
    }
    if (static_cast<int>(level) > static_cast<int>(g_maxLevel)) {
        return;
    }

    SYSTEMTIME st = {};
    GetLocalTime(&st);

    std::fprintf(
        g_logFile,
        "[%02u:%02u:%02u.%03u] [%s] ",
        st.wHour,
        st.wMinute,
        st.wSecond,
        st.wMilliseconds,
        LevelToTag(level));

    va_list args;
    va_start(args, fmt);
    std::vfprintf(g_logFile, fmt, args);
    va_end(args);

    std::fputc('\n', g_logFile);
    std::fflush(g_logFile);
}

} // namespace cmo::log
