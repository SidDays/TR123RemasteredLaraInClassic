#pragma once

#include <Windows.h>
#include <functional>
#include <string>

namespace cmo::hooks {

using GameDllLoadedCallback = std::function<void(HMODULE module, const std::string& dllName)>;

// Installs LoadLibrary* IAT hooks on tomb123.exe to detect tomb1.dll / tomb2.dll / tomb3.dll loads,
// and immediately invokes the callback for any game DLL already loaded.
bool InstallGameDllHooks();

void SetGameDllLoadedCallback(GameDllLoadedCallback cb);

} // namespace cmo::hooks
