#include "core/config.h"

#include <Windows.h>
#include <algorithm>
#include <cctype>

namespace cmo {

namespace {

std::string ReadIniString(const std::wstring& path, const wchar_t* section, const wchar_t* key, const wchar_t* defVal) {
    wchar_t buf[512] = {};
    GetPrivateProfileStringW(section, key, defVal, buf, static_cast<DWORD>(std::size(buf)), path.c_str());

    const int len = WideCharToMultiByte(CP_UTF8, 0, buf, -1, nullptr, 0, nullptr, nullptr);
    if (len <= 1) {
        return {};
    }
    std::string out(static_cast<std::size_t>(len - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, buf, -1, out.data(), len - 1, nullptr, nullptr);

    while (!out.empty() && std::isspace(static_cast<unsigned char>(out.back()))) {
        out.pop_back();
    }
    const auto first = std::find_if_not(out.begin(), out.end(), [](unsigned char c) { return std::isspace(c); });
    out.erase(out.begin(), first);
    return out;
}

bool ReadIniBool(const std::wstring& path, const wchar_t* section, const wchar_t* key, bool defVal) {
    return GetPrivateProfileIntW(section, key, defVal ? 1 : 0, path.c_str()) != 0;
}

int ReadIniInt(const std::wstring& path, const wchar_t* section, const wchar_t* key, int defVal) {
    return static_cast<int>(GetPrivateProfileIntW(section, key, defVal, path.c_str()));
}

} // namespace

Config LoadConfig(const std::wstring& gameDir) {
    Config cfg;
    const std::wstring iniPath = gameDir + L"\\RemasteredLaraInClassic.ini";

    cfg.enabled = ReadIniBool(iniPath, L"General", L"Enabled", cfg.enabled);
    cfg.lightingMode = ReadIniString(iniPath, L"General", L"LightingMode", L"classic");
    std::transform(cfg.lightingMode.begin(), cfg.lightingMode.end(), cfg.lightingMode.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (cfg.lightingMode != "classic" && cfg.lightingMode != "remastered") {
        cfg.lightingMode = "classic";
    }
    cfg.enableOutfitMenuInClassic = ReadIniBool(iniPath, L"General", L"EnableOutfitMenuInClassic", cfg.enableOutfitMenuInClassic);
    cfg.enableLogging = ReadIniBool(iniPath, L"General", L"EnableLogging", cfg.enableLogging);
    cfg.logLevel = ReadIniInt(iniPath, L"General", L"LogLevel", cfg.logLevel);

    return cfg;
}

} // namespace cmo
