#include "hooks/iat_hook.h"

#include <cstdint>
#include <cstring>

namespace cmo::hooks {

bool HookModuleImport(
    HMODULE module,
    const char* targetDllName,
    const char* targetFuncName,
    void* replacement,
    void** outOriginal) {
    if (module == nullptr || targetDllName == nullptr || targetFuncName == nullptr || replacement == nullptr) {
        return false;
    }

    auto* base = reinterpret_cast<std::uint8_t*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        return false;
    }
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        return false;
    }

    const auto& importDir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (importDir.VirtualAddress == 0 || importDir.Size == 0) {
        return false;
    }

    const auto* importDesc = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + importDir.VirtualAddress);
    for (; importDesc->Name != 0; ++importDesc) {
        const char* dllName = reinterpret_cast<const char*>(base + importDesc->Name);
        if (_stricmp(dllName, targetDllName) != 0) {
            continue;
        }

        auto* origFirstThunk = reinterpret_cast<const IMAGE_THUNK_DATA64*>(
            base + (importDesc->OriginalFirstThunk != 0 ? importDesc->OriginalFirstThunk : importDesc->FirstThunk));
        auto* firstThunk = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + importDesc->FirstThunk);

        for (; origFirstThunk->u1.AddressOfData != 0; ++origFirstThunk, ++firstThunk) {
            if (IMAGE_SNAP_BY_ORDINAL64(origFirstThunk->u1.Ordinal)) {
                continue;
            }
            const auto* importByName =
                reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + origFirstThunk->u1.AddressOfData);
            if (std::strcmp(reinterpret_cast<const char*>(importByName->Name), targetFuncName) != 0) {
                continue;
            }

            DWORD oldProtect = 0;
            if (!VirtualProtect(&firstThunk->u1.Function, sizeof(firstThunk->u1.Function), PAGE_READWRITE, &oldProtect)) {
                return false;
            }

            if (outOriginal != nullptr && *outOriginal == nullptr) {
                *outOriginal = reinterpret_cast<void*>(firstThunk->u1.Function);
            }
            firstThunk->u1.Function = reinterpret_cast<ULONGLONG>(replacement);

            DWORD dummy = 0;
            VirtualProtect(&firstThunk->u1.Function, sizeof(firstThunk->u1.Function), oldProtect, &dummy);
            return true;
        }
    }

    return false;
}

} // namespace cmo::hooks
