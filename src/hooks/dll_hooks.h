#pragma once

#include <Windows.h>
#include <functional>
#include <string>

namespace cmo::hooks {

using GameDllLoadedCallback = std::function<void(HMODULE module, const std::string& dllName)>;

// Installs LoadLibrary* IAT hooks on tomb123.exe plus ntdll LdrRegisterDllNotification and a
// lightweight fallback watcher so tomb1/2/3.dll loads are always detected even when overlays
// (e.g. Epic Online Services) rewrite the host IAT.
bool InstallGameDllHooks();

// Signals the background watcher thread to stop and unregisters loader notifications when safe.
void ShutdownGameDllHooks(bool processTerminating);

void SetGameDllLoadedCallback(GameDllLoadedCallback cb);

} // namespace cmo::hooks
