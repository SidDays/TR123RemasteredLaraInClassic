#pragma once

#include <Windows.h>

namespace cmo::hooks {

// Replaces an entry in a module's Import Address Table (IAT).
// Returns true if the import was found and patched.
bool HookModuleImport(
    HMODULE module,
    const char* targetDllName,
    const char* targetFuncName,
    void* replacement,
    void** outOriginal);

} // namespace cmo::hooks
