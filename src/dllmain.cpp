#include "core/config.h"
#include "core/log.h"
#include "core/version.h"
#include "hooks/dll_hooks.h"
#include "proxy/hid_proxy.h"
#include "runtime/hybrid_trm.h"

#include <Windows.h>
#include <string>

namespace {

HMODULE g_selfModule = nullptr;

std::wstring GetModuleDirectory(HMODULE mod) {
    wchar_t path[MAX_PATH] = {};
    const DWORD len = GetModuleFileNameW(mod, path, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return L".";
    }
    std::wstring full(path, len);
    const auto pos = full.find_last_of(L"\\/");
    return pos != std::wstring::npos ? full.substr(0, pos) : L".";
}

DWORD WINAPI ModInitThread(LPVOID) {
    const std::wstring gameDir = GetModuleDirectory(g_selfModule);
    const cmo::Config cfg = cmo::LoadConfig(gameDir);

    const auto maxLevel = static_cast<cmo::log::Level>(
        cfg.logLevel < 0 ? 0 : (cfg.logLevel > 2 ? 2 : cfg.logLevel));
    cmo::log::Init(gameDir + L"\\RemasteredLaraInClassic.log", cfg.enableLogging, maxLevel);

    CMO_LOG_INFO("RemasteredLaraInClassic v1.0.1 initializing (lighting=%s, outfitMenuInClassic=%d)",
                 cfg.lightingMode.c_str(), cfg.enableOutfitMenuInClassic ? 1 : 0);

    if (!cfg.enabled) {
        CMO_LOG_INFO("Mod disabled via RemasteredLaraInClassic.ini; running in pure pass-through proxy mode.");
        return 0;
    }

    cmo::hooks::SetGameDllLoadedCallback([cfg](HMODULE mod, const std::string& dllName) {
        cmo::runtime::HybridPatchOptions opts;
        opts.enableHybridTrmLara = true;
        opts.useClassicLighting = (cfg.lightingMode == "classic");
        opts.enableOutfitMenuInClassic = cfg.enableOutfitMenuInClassic;
        cmo::runtime::ApplyHybridPatchesToGameDll(mod, dllName.c_str(), opts);
    });

    // Install hooks & loader notification BEFORE hashing tomb123.exe so we never lose a startup race.
    if (!cmo::hooks::InstallGameDllHooks()) {
        CMO_LOG_ERROR("Failed to install LoadLibrary IAT hooks.");
    }

    const cmo::BinaryFingerprint fp = cmo::GetHostBinaryFingerprint();
    CMO_LOG_INFO("Host executable: %s | TimeDateStamp=0x%08X | SizeOfImage=0x%08X",
                 fp.exeName.c_str(), fp.timeDateStamp, fp.sizeOfImage);
    CMO_LOG_INFO("Host SHA-256: %s", fp.sha256.empty() ? "<unavailable>" : fp.sha256.c_str());

    CMO_LOG_INFO("RemasteredLaraInClassic initialization complete.");
    return 0;
}

} // namespace

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        g_selfModule = hinstDLL;
        DisableThreadLibraryCalls(hinstDLL);

        if (!cmo::proxy::InitHidProxy()) {
            return FALSE;
        }

        HANDLE thread = CreateThread(nullptr, 0, ModInitThread, nullptr, 0, nullptr);
        if (thread != nullptr) {
            CloseHandle(thread);
        }
    } else if (fdwReason == DLL_PROCESS_DETACH) {
        cmo::hooks::ShutdownGameDllHooks(lpvReserved != nullptr);
        cmo::log::Shutdown();
        cmo::proxy::ShutdownHidProxy();
    }
    return TRUE;
}
