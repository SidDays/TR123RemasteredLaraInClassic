#pragma once

#include <string>

namespace cmo {

struct Config {
    bool enabled = true;
    std::string lightingMode = "classic"; // "classic" | "remastered"
    bool enableOutfitMenuInClassic = true;
    bool enableLogging = true;
    int logLevel = 1; // 0 = Error, 1 = Info, 2 = Debug
};

// Loads RemasteredLaraInClassic.ini from the directory containing hid.dll.
// Missing keys fall back to safe defaults.
Config LoadConfig(const std::wstring& gameDir);

} // namespace cmo
