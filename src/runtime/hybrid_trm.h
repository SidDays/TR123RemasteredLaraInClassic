#pragma once

#include <Windows.h>

namespace cmo::runtime {

struct HybridPatchOptions {
    bool enableHybridTrmLara = true;
    bool useClassicLighting = true;
    bool enableOutfitMenuInClassic = true;
};

// Scans a loaded game DLL (tomb1.dll, tomb2.dll, or tomb3.dll) using update-resilient AOB patterns
// to enable .TRM Lara/Hair rendering in Classic mode and un-grey the Outfit menu in Classic mode.
void ApplyHybridPatchesToGameDll(HMODULE gameDll, const char* dllLabel, const HybridPatchOptions& opts);

} // namespace cmo::runtime
