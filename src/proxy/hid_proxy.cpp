#include "proxy/hid_proxy.h"

#include <Windows.h>
#include <array>
#include <cstddef>
#include <cwchar>

namespace {

constexpr std::size_t kHidExportCount = 47;

constexpr std::array<const char*, kHidExportCount> kHidExportNames = {
    "HidD_FlushQueue",
    "HidD_FreePreparsedData",
    "HidD_GetAttributes",
    "HidD_GetConfiguration",
    "HidD_GetFeature",
    "HidD_GetHidGuid",
    "HidD_GetIndexedString",
    "HidD_GetInputReport",
    "HidD_GetManufacturerString",
    "HidD_GetMsGenreDescriptor",
    "HidD_GetNumInputBuffers",
    "HidD_GetPhysicalDescriptor",
    "HidD_GetPreparsedData",
    "HidD_GetProductString",
    "HidD_GetSerialNumberString",
    "HidD_Hello",
    "HidD_SetConfiguration",
    "HidD_SetFeature",
    "HidD_SetNumInputBuffers",
    "HidD_SetOutputReport",
    "HidP_GetButtonArray",
    "HidP_GetButtonCaps",
    "HidP_GetCaps",
    "HidP_GetData",
    "HidP_GetExtendedAttributes",
    "HidP_GetLinkCollectionNodes",
    "HidP_GetScaledUsageValue",
    "HidP_GetSpecificButtonCaps",
    "HidP_GetSpecificValueCaps",
    "HidP_GetUsageValue",
    "HidP_GetUsageValueArray",
    "HidP_GetUsages",
    "HidP_GetUsagesEx",
    "HidP_GetValueCaps",
    "HidP_GetVersionInternal",
    "HidP_InitializeReportForID",
    "HidP_MaxDataListLength",
    "HidP_MaxUsageListLength",
    "HidP_SetButtonArray",
    "HidP_SetData",
    "HidP_SetScaledUsageValue",
    "HidP_SetUsageValue",
    "HidP_SetUsageValueArray",
    "HidP_SetUsages",
    "HidP_TranslateUsagesToI8042ScanCodes",
    "HidP_UnsetUsages",
    "HidP_UsageListDifference",
};

HMODULE g_realHidModule = nullptr;

// Safe fallback stub if a newer Windows export is absent on an older OS/Wine build.
INT_PTR WINAPI MissingHidExportStub() {
    SetLastError(ERROR_PROC_NOT_FOUND);
    return 0;
}

} // namespace

extern "C" {
FARPROC g_hid_procs[kHidExportCount] = {};
}

namespace cmo::proxy {

bool InitHidProxy() {
    if (g_realHidModule != nullptr) {
        return true;
    }

    wchar_t sysDir[MAX_PATH] = {};
    const UINT len = GetSystemDirectoryW(sysDir, MAX_PATH);
    if (len == 0 || len >= MAX_PATH - 16) {
        return false;
    }

    wchar_t hidPath[MAX_PATH] = {};
    if (wcscpy_s(hidPath, MAX_PATH, sysDir) != 0 ||
        wcscat_s(hidPath, MAX_PATH, L"\\hid.dll") != 0) {
        return false;
    }

    g_realHidModule = LoadLibraryW(hidPath);
    if (g_realHidModule == nullptr) {
        return false;
    }

    for (std::size_t i = 0; i < kHidExportCount; ++i) {
        FARPROC proc = GetProcAddress(g_realHidModule, kHidExportNames[i]);
        g_hid_procs[i] = proc != nullptr ? proc : reinterpret_cast<FARPROC>(&MissingHidExportStub);
    }

    return true;
}

void ShutdownHidProxy() {
    if (g_realHidModule != nullptr) {
        FreeLibrary(g_realHidModule);
        g_realHidModule = nullptr;
    }
    for (std::size_t i = 0; i < kHidExportCount; ++i) {
        g_hid_procs[i] = nullptr;
    }
}

} // namespace cmo::proxy
