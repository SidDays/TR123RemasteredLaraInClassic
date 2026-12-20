#pragma once

namespace cmo::proxy {

// Loads the real System32\hid.dll and resolves all 47 forwarded exports.
// Safe to call from DllMain(DLL_PROCESS_ATTACH) only if done carefully;
// must be initialized before any forwarded export is invoked.
bool InitHidProxy();

// Unloads the real System32\hid.dll if loaded.
void ShutdownHidProxy();

} // namespace cmo::proxy
