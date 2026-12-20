#include "hooks/dll_hooks.h"

#include "core/log.h"
#include "hooks/iat_hook.h"

#include <Windows.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_set>

namespace cmo::hooks {

namespace {

using FnLoadLibraryA = HMODULE(WINAPI*)(LPCSTR);
using FnLoadLibraryW = HMODULE(WINAPI*)(LPCWSTR);
using FnLoadLibraryExA = HMODULE(WINAPI*)(LPCSTR, HANDLE, DWORD);
using FnLoadLibraryExW = HMODULE(WINAPI*)(LPCWSTR, HANDLE, DWORD);

FnLoadLibraryA g_origLoadLibraryA = nullptr;
FnLoadLibraryW g_origLoadLibraryW = nullptr;
FnLoadLibraryExA g_origLoadLibraryExA = nullptr;
FnLoadLibraryExW g_origLoadLibraryExW = nullptr;

std::mutex g_stateMutex;
std::unordered_set<HMODULE> g_notifiedModules;
GameDllLoadedCallback g_gameDllCallback;

thread_local bool t_inHook = false;

std::string WideToUtf8(const std::wstring& ws) {
    if (ws.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), static_cast<int>(ws.size()), nullptr, 0, nullptr, nullptr);
    if (size <= 0) return {};
    std::string out(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), static_cast<int>(ws.size()), out.data(), size, nullptr, nullptr);
    return out;
}

std::string BasenameUtf8(LPCWSTR rawPath) {
    if (rawPath == nullptr) return {};
    const std::wstring path(rawPath);
    const auto slash = path.find_last_of(L"\\/");
    return WideToUtf8(slash != std::wstring::npos ? path.substr(slash + 1) : path);
}

std::string BasenameAscii(LPCSTR rawPath) {
    if (rawPath == nullptr) return {};
    const std::string path(rawPath);
    const auto slash = path.find_last_of("\\/");
    return slash != std::string::npos ? path.substr(slash + 1) : path;
}

bool EndsWithInsensitive(const std::string& str, const char* suffix) {
    const std::size_t sufLen = std::strlen(suffix);
    if (str.size() < sufLen) return false;
    for (std::size_t i = 0; i < sufLen; ++i) {
        if (std::toupper(static_cast<unsigned char>(str[str.size() - sufLen + i])) !=
            std::toupper(static_cast<unsigned char>(suffix[i]))) {
            return false;
        }
    }
    return true;
}

bool IsGameDllName(const std::string& name) {
    return EndsWithInsensitive(name, "TOMB1.DLL") ||
           EndsWithInsensitive(name, "TOMB2.DLL") ||
           EndsWithInsensitive(name, "TOMB3.DLL");
}

void NotifyGameModule(HMODULE mod, const std::string& label) {
    if (mod == nullptr) return;
    GameDllLoadedCallback cbCopy;
    {
        std::lock_guard<std::mutex> lock(g_stateMutex);
        if (g_notifiedModules.count(mod) > 0) return;
        g_notifiedModules.insert(mod);
        cbCopy = g_gameDllCallback;
    }
    if (cbCopy) {
        cbCopy(mod, label);
    }
}

HMODULE WINAPI Hook_LoadLibraryA(LPCSTR lpLibFileName) {
    HMODULE mod = g_origLoadLibraryA(lpLibFileName);
    if (!t_inHook && mod != nullptr && lpLibFileName != nullptr) {
        const std::string base = BasenameAscii(lpLibFileName);
        if (IsGameDllName(base)) {
            t_inHook = true;
            NotifyGameModule(mod, base);
            t_inHook = false;
        }
    }
    return mod;
}

HMODULE WINAPI Hook_LoadLibraryW(LPCWSTR lpLibFileName) {
    HMODULE mod = g_origLoadLibraryW(lpLibFileName);
    if (!t_inHook && mod != nullptr && lpLibFileName != nullptr) {
        const std::string base = BasenameUtf8(lpLibFileName);
        if (IsGameDllName(base)) {
            t_inHook = true;
            NotifyGameModule(mod, base);
            t_inHook = false;
        }
    }
    return mod;
}

HMODULE WINAPI Hook_LoadLibraryExA(LPCSTR lpLibFileName, HANDLE hFile, DWORD dwFlags) {
    HMODULE mod = g_origLoadLibraryExA(lpLibFileName, hFile, dwFlags);
    if (!t_inHook && mod != nullptr && lpLibFileName != nullptr) {
        const std::string base = BasenameAscii(lpLibFileName);
        if (IsGameDllName(base)) {
            t_inHook = true;
            NotifyGameModule(mod, base);
            t_inHook = false;
        }
    }
    return mod;
}

HMODULE WINAPI Hook_LoadLibraryExW(LPCWSTR lpLibFileName, HANDLE hFile, DWORD dwFlags) {
    HMODULE mod = g_origLoadLibraryExW(lpLibFileName, hFile, dwFlags);
    if (!t_inHook && mod != nullptr && lpLibFileName != nullptr) {
        const std::string base = BasenameUtf8(lpLibFileName);
        if (IsGameDllName(base)) {
            t_inHook = true;
            NotifyGameModule(mod, base);
            t_inHook = false;
        }
    }
    return mod;
}

} // namespace

bool InstallGameDllHooks() {
    HMODULE exeMod = GetModuleHandleW(nullptr);
    if (exeMod == nullptr) return false;

    HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    if (k32 != nullptr) {
        g_origLoadLibraryA = reinterpret_cast<FnLoadLibraryA>(GetProcAddress(k32, "LoadLibraryA"));
        g_origLoadLibraryW = reinterpret_cast<FnLoadLibraryW>(GetProcAddress(k32, "LoadLibraryW"));
        g_origLoadLibraryExA = reinterpret_cast<FnLoadLibraryExA>(GetProcAddress(k32, "LoadLibraryExA"));
        g_origLoadLibraryExW = reinterpret_cast<FnLoadLibraryExW>(GetProcAddress(k32, "LoadLibraryExW"));
    }

    int libHooks = 0;
    libHooks += HookModuleImport(exeMod, "KERNEL32.dll", "LoadLibraryA", reinterpret_cast<void*>(&Hook_LoadLibraryA),
                                 reinterpret_cast<void**>(&g_origLoadLibraryA)) ? 1 : 0;
    libHooks += HookModuleImport(exeMod, "KERNEL32.dll", "LoadLibraryW", reinterpret_cast<void*>(&Hook_LoadLibraryW),
                                 reinterpret_cast<void**>(&g_origLoadLibraryW)) ? 1 : 0;
    libHooks += HookModuleImport(exeMod, "KERNEL32.dll", "LoadLibraryExA", reinterpret_cast<void*>(&Hook_LoadLibraryExA),
                                 reinterpret_cast<void**>(&g_origLoadLibraryExA)) ? 1 : 0;
    libHooks += HookModuleImport(exeMod, "KERNEL32.dll", "LoadLibraryExW", reinterpret_cast<void*>(&Hook_LoadLibraryExW),
                                 reinterpret_cast<void**>(&g_origLoadLibraryExW)) ? 1 : 0;
    CMO_LOG_INFO("[Hooks] Installed %d LoadLibrary IAT hooks in tomb123.exe", libHooks);

    for (const wchar_t* dll : {L"tomb1.dll", L"tomb2.dll", L"tomb3.dll"}) {
        if (HMODULE mod = GetModuleHandleW(dll); mod != nullptr) {
            NotifyGameModule(mod, WideToUtf8(dll));
        }
    }

    return true;
}

void SetGameDllLoadedCallback(GameDllLoadedCallback cb) {
    std::lock_guard<std::mutex> lock(g_stateMutex);
    g_gameDllCallback = std::move(cb);
}

} // namespace cmo::hooks
