#include "runtime/hybrid_trm.h"

#include "core/log.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <unordered_set>

namespace cmo::runtime {

namespace {

using FnCalcLighting = std::uint64_t (*)(
    std::uint64_t a1, std::uint64_t a2, std::uint64_t a3,
    std::uint64_t a4, std::uint64_t a5, std::uint64_t a6);

struct LightingHookSlot {
    std::uint8_t** contextPtr = nullptr;       // Points to g_context global inside tombX.dll
    FnCalcLighting origFn = nullptr;
    bool useClassicLighting = true;
    bool isTr3 = false;
    std::uint8_t** laraItemGlobalPtr = nullptr; // TR3 only: &g_lara_item
    const std::int32_t* lsAdderPtr = nullptr;   // TR1/TR2 Classic lighting intensity (0=2x, 4096=1x, 8192=0x)
    const std::int32_t* tr3AmbientR = nullptr;  // TR3 Classic ambient R (0..255)
    const std::int32_t* tr3AmbientG = nullptr;  // TR3 Classic ambient G (0..255)
    const std::int32_t* tr3AmbientB = nullptr;  // TR3 Classic ambient B (0..255)
    std::uint32_t itemAmbientOff = 0xE4;        // Offset of float ambient[6][4] in ITEM_INFO
};

constexpr std::size_t kMaxSlots = 4;
std::array<LightingHookSlot, kMaxSlots> g_slots{};
std::size_t g_nextSlot = 0;

void WriteClassicLightingToItem(
    std::uint8_t* laraItem,
    const LightingHookSlot& slot) {
    // Subtle 6-axis ambient bias (+X, -X, +Y=down, -Y=up, +Z, -Z) so Lara has even 3D form
    // without harsh contrast. Note: the .TRM shader scales `l` by ~2.0, so 0.50 is neutral (1.0x).
    constexpr float kAxisBias[6] = {1.00f, 0.94f, 0.86f, 1.08f, 1.02f, 0.92f};
    constexpr float kAxes[6][3] = {
        { 1.0f,  0.0f,  0.0f},
        {-1.0f,  0.0f,  0.0f},
        { 0.0f,  1.0f,  0.0f},
        { 0.0f, -1.0f,  0.0f},
        { 0.0f,  0.0f,  1.0f},
        { 0.0f,  0.0f, -1.0f},
    };

    float baseR = 0.50f;
    float baseG = 0.50f;
    float baseB = 0.50f;

    float sunR = 0.0f;
    float sunG = 0.0f;
    float sunB = 0.0f;
    float sunDir[3] = {0.0f, -1.0f, 0.0f};
    bool hasSun = false;

    if (slot.isTr3 && slot.tr3AmbientR != nullptr && slot.tr3AmbientG != nullptr && slot.tr3AmbientB != nullptr) {
        // TR3 Classic RGB (0..255): map to .TRM shader scale where ~0.50 is neutral.
        baseR = static_cast<float>(*slot.tr3AmbientR) / 255.0f * 0.48f;
        baseG = static_cast<float>(*slot.tr3AmbientG) / 255.0f * 0.48f;
        baseB = static_cast<float>(*slot.tr3AmbientB) / 255.0f * 0.48f;

        // Read TR3 Classic ITEM_LIGHT struct at laraItem + 0x80 for colored sun & dynamic point lights.
        const std::uint8_t* il = laraItem + 0x80;
        const std::uint8_t ilFlags = il[0];
        if ((ilFlags & 1u) != 0) {
            std::int32_t sx = 0, sy = 0, sz = 0;
            std::memcpy(&sx, il + 0x04, 4);
            std::memcpy(&sy, il + 0x08, 4);
            std::memcpy(&sz, il + 0x0C, 4);
            const float len = std::sqrt(
                static_cast<float>(sx) * static_cast<float>(sx) +
                static_cast<float>(sy) * static_cast<float>(sy) +
                static_cast<float>(sz) * static_cast<float>(sz));
            if (len > 1.0f) {
                sunDir[0] = static_cast<float>(sx) / len;
                sunDir[1] = static_cast<float>(sy) / len;
                sunDir[2] = static_cast<float>(sz) / len;
                sunR = static_cast<float>(il[0x1C]) / 255.0f * 0.32f;
                sunG = static_cast<float>(il[0x1D]) / 255.0f * 0.32f;
                sunB = static_cast<float>(il[0x1E]) / 255.0f * 0.32f;
                hasSun = true;
            }
        }
        if ((ilFlags & 2u) != 0) {
            // Dynamic / closest point light (flares, gunfire, torches, colored room bulbs).
            baseR += static_cast<float>(il[0x38]) / 255.0f * 0.35f;
            baseG += static_cast<float>(il[0x39]) / 255.0f * 0.35f;
            baseB += static_cast<float>(il[0x3A]) / 255.0f * 0.35f;
        }
    } else if (slot.lsAdderPtr != nullptr) {
        // TR1 & TR2 Classic: ls_adder = 0 (2x bright -> 1.0), 4096 (1x neutral -> 0.50), 8192 (black -> 0.03).
        const float shade = std::clamp((8192.0f - static_cast<float>(*slot.lsAdderPtr)) / 8192.0f, 0.03f, 1.0f);
        baseR = shade;
        baseG = shade;
        baseB = shade;
    }

    auto* ambient = reinterpret_cast<float*>(laraItem + slot.itemAmbientOff);
    for (int i = 0; i < 6; ++i) {
        float r = baseR * kAxisBias[i];
        float g = baseG * kAxisBias[i];
        float b = baseB * kAxisBias[i];
        if (hasSun) {
            const float ndotl = std::max(0.0f,
                kAxes[i][0] * sunDir[0] + kAxes[i][1] * sunDir[1] + kAxes[i][2] * sunDir[2]);
            const float w = 0.35f + 0.65f * ndotl;
            r += sunR * w;
            g += sunG * w;
            b += sunB * w;
        }
        ambient[i * 4 + 0] = std::clamp(r, 0.02f, 1.15f);
        ambient[i * 4 + 1] = std::clamp(g, 0.02f, 1.15f);
        ambient[i * 4 + 2] = std::clamp(b, 0.02f, 1.15f);
        ambient[i * 4 + 3] = 1.0f;
    }

    // Attenuate Remastered point lights proportionally to Classic brightness so dark Classic rooms
    // stay dark while lit rooms retain gentle directional 3D shading.
    const float classicLum = std::clamp((baseR + baseG + baseB) / 3.0f, 0.0f, 1.0f);
    const float ptScale = 0.15f * std::clamp(classicLum / 0.50f, 0.0f, 1.0f);
    constexpr std::uint32_t kLightColOffsets[4] = {0x15C, 0x184, 0x1AC, 0x1D4};
    for (std::uint32_t off : kLightColOffsets) {
        auto* col = reinterpret_cast<float*>(laraItem + off);
        col[0] = std::clamp(col[0] * ptScale, 0.0f, 0.25f);
        col[1] = std::clamp(col[1] * ptScale, 0.0f, 0.25f);
        col[2] = std::clamp(col[2] * ptScale, 0.0f, 0.25f);
    }
}

template <std::size_t SlotIdx>
std::uint64_t LightingWrapper(
    std::uint64_t a1, std::uint64_t a2, std::uint64_t a3,
    std::uint64_t a4, std::uint64_t a5, std::uint64_t a6) {
    const auto& slot = g_slots[SlotIdx];
    std::uint32_t* flagsPtr = nullptr;
    std::uint32_t savedFlags = 0;

    if (slot.contextPtr != nullptr && *slot.contextPtr != nullptr) {
        flagsPtr = reinterpret_cast<std::uint32_t*>(*slot.contextPtr + 0x854);
        savedFlags = *flagsPtr;
    }

    // Already in Remastered mode: run completely untouched.
    if (flagsPtr == nullptr || (savedFlags & 1u) != 0) {
        return slot.origFn(a1, a2, a3, a4, a5, a6);
    }

    // Always run Remastered lighting pass first so all internal .TRM shader/item fields
    // are initialized on frame 1 (prevents pitch-black Lara on cold Classic level loads).
    *flagsPtr = savedFlags | 1u;
    std::uint64_t ret = slot.origFn(a1, a2, a3, a4, a5, a6);
    *flagsPtr = savedFlags;

    // Classic mode with Classic-matched lighting bridge: run genuine Classic lighting and
    // remap lara_item's .TRM ambient/light fields to match Classic room brightness & tint.
    const bool canUseClassicBridge =
        slot.useClassicLighting &&
        ((slot.isTr3 && slot.laraItemGlobalPtr != nullptr && slot.tr3AmbientR != nullptr) ||
         (!slot.isTr3 && slot.lsAdderPtr != nullptr));

    if (canUseClassicBridge) {
        ret = slot.origFn(a1, a2, a3, a4, a5, a6);
        std::uint8_t* laraItem = slot.isTr3
            ? *slot.laraItemGlobalPtr
            : reinterpret_cast<std::uint8_t*>(a1);
        if (laraItem != nullptr) {
            WriteClassicLightingToItem(laraItem, slot);
        }
    }

    return ret;
}

constexpr std::array<FnCalcLighting, kMaxSlots> kWrappers = {
    &LightingWrapper<0>,
    &LightingWrapper<1>,
    &LightingWrapper<2>,
    &LightingWrapper<3>,
};

std::mutex g_patchMutex;
std::unordered_set<HMODULE> g_patchedDlls;

bool PatchBytes(std::uint8_t* addr, const std::uint8_t* bytes, std::size_t len) {
    DWORD oldProtect = 0;
    if (!VirtualProtect(addr, len, PAGE_EXECUTE_READWRITE, &oldProtect)) {
        return false;
    }
    std::memcpy(addr, bytes, len);
    FlushInstructionCache(GetCurrentProcess(), addr, len);
    DWORD dummy = 0;
    VirtualProtect(addr, len, oldProtect, &dummy);
    return true;
}

bool GetTextSection(HMODULE mod, std::uint8_t*& outStart, std::size_t& outSize) {
    auto* base = reinterpret_cast<std::uint8_t*>(mod);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;

    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if ((sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) != 0 && sec->Misc.VirtualSize >= 64) {
            outStart = base + sec->VirtualAddress;
            outSize = sec->Misc.VirtualSize;
            return true;
        }
    }
    return false;
}

// Allocates a 16-byte RX relay stub within +/- 1.5 GB of `nearAddr` so a 5-byte E8 CALL can reach it.
std::uint8_t* AllocRelayNear(std::uintptr_t nearAddr, void* targetFn) {
    constexpr std::uintptr_t kStep = 0x10000; // 64 KB allocation granularity
    constexpr std::uintptr_t kMaxDist = 0x60000000; // 1.5 GB

    std::uint8_t* mem = nullptr;
    for (std::uintptr_t dist = kStep; dist < kMaxDist && mem == nullptr; dist += kStep) {
        const std::uintptr_t hi = (nearAddr + dist) & ~(kStep - 1);
        mem = static_cast<std::uint8_t*>(
            VirtualAlloc(reinterpret_cast<void*>(hi), 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (mem != nullptr) break;

        if (nearAddr > dist + kStep) {
            const std::uintptr_t lo = (nearAddr - dist) & ~(kStep - 1);
            mem = static_cast<std::uint8_t*>(
                VirtualAlloc(reinterpret_cast<void*>(lo), 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        }
    }

    if (mem == nullptr) {
        return nullptr;
    }

    // mov rax, imm64 ; jmp rax (12 bytes)
    mem[0] = 0x48;
    mem[1] = 0xB8;
    const auto fnAddr = reinterpret_cast<std::uintptr_t>(targetFn);
    std::memcpy(mem + 2, &fnAddr, sizeof(fnAddr));
    mem[10] = 0xFF;
    mem[11] = 0xE0;
    FlushInstructionCache(GetCurrentProcess(), mem, 16);
    return mem;
}

// Locates &g_context from a preceding `mov reg, qword ptr [rip+disp32]` (48/4C 8B xx disp32) before `aobAddr`.
std::uint8_t** FindContextPtrBefore(const std::uint8_t* aobAddr) {
    for (int back = 7; back <= 32; ++back) {
        const std::uint8_t* p = aobAddr - back;
        if ((p[0] == 0x48 || p[0] == 0x4C) && p[1] == 0x8B && ((p[2] & 0xC7) == 0x05)) {
            std::int32_t disp = 0;
            std::memcpy(&disp, p + 3, 4);
            const auto target = reinterpret_cast<std::uintptr_t>(p + 7) + static_cast<std::intptr_t>(disp);
            return reinterpret_cast<std::uint8_t**>(target);
        }
    }
    return nullptr;
}

// Walks backward to the function start (after 0xCC padding) before `aobAddr`.
const std::uint8_t* FindFunctionStartBefore(const std::uint8_t* textStart, const std::uint8_t* aobAddr) {
    const std::uint8_t* limit = (aobAddr - textStart > 0x80) ? (aobAddr - 0x80) : textStart;
    for (const std::uint8_t* p = aobAddr - 2; p >= limit; --p) {
        if (p[0] == 0xCC && p[1] == 0xCC) {
            const std::uint8_t* fn = p + 2;
            while (fn < aobAddr && *fn == 0xCC) ++fn;
            return fn;
        }
    }
    return nullptr;
}

// Auto-extracts ls_adder global pointer via AOB: 89 3D ?? ?? ?? ?? 89 05 ?? ?? ?? ?? 48 83 C4 48
const std::int32_t* FindLsAdderGlobal(const std::uint8_t* textStart, std::size_t textSize) {
    for (std::size_t i = 0; i + 16 <= textSize; ++i) {
        const std::uint8_t* p = textStart + i;
        if (p[0] == 0x89 && p[1] == 0x3D && p[6] == 0x89 && p[7] == 0x05 &&
            p[12] == 0x48 && p[13] == 0x83 && p[14] == 0xC4 && p[15] == 0x48) {
            std::int32_t disp = 0;
            std::memcpy(&disp, p + 8, 4);
            const auto target = reinterpret_cast<std::uintptr_t>(p + 12) + static_cast<std::intptr_t>(disp);
            return reinterpret_cast<const std::int32_t*>(target);
        }
    }
    return nullptr;
}

// Auto-extracts TR3 Classic ambient RGB pointers via AOB:
// 41 0F B6 C1 89 05 <B> 89 05 <G> 89 05 <R>
bool FindTr3AmbientRgbGlobals(
    const std::uint8_t* textStart,
    std::size_t textSize,
    const std::int32_t*& outR,
    const std::int32_t*& outG,
    const std::int32_t*& outB) {
    for (std::size_t i = 0; i + 22 <= textSize; ++i) {
        const std::uint8_t* p = textStart + i;
        if (p[0] == 0x41 && p[1] == 0x0F && p[2] == 0xB6 && p[3] == 0xC1 &&
            p[4] == 0x89 && p[5] == 0x05 &&
            p[10] == 0x89 && p[11] == 0x05 &&
            p[16] == 0x89 && p[17] == 0x05) {
            std::int32_t dB = 0, dG = 0, dR = 0;
            std::memcpy(&dB, p + 6, 4);
            std::memcpy(&dG, p + 12, 4);
            std::memcpy(&dR, p + 18, 4);
            outB = reinterpret_cast<const std::int32_t*>(
                reinterpret_cast<std::uintptr_t>(p + 10) + static_cast<std::intptr_t>(dB));
            outG = reinterpret_cast<const std::int32_t*>(
                reinterpret_cast<std::uintptr_t>(p + 16) + static_cast<std::intptr_t>(dG));
            outR = reinterpret_cast<const std::int32_t*>(
                reinterpret_cast<std::uintptr_t>(p + 22) + static_cast<std::intptr_t>(dR));
            return true;
        }
    }
    return false;
}

// Auto-verifies item->ambient[6] offset (0xE4) via AOB:
// 4C 8D 81 <off32> 48 8B 05 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ??
std::uint32_t FindItemAmbientOffset(const std::uint8_t* textStart, std::size_t textSize) {
    for (std::size_t i = 0; i + 21 <= textSize; ++i) {
        const std::uint8_t* p = textStart + i;
        if (p[0] == 0x4C && p[1] == 0x8D && p[2] == 0x81 &&
            p[7] == 0x48 && p[8] == 0x8B && p[9] == 0x05 &&
            p[14] == 0x48 && p[15] == 0x8D && p[16] == 0x15) {
            std::uint32_t off = 0;
            std::memcpy(&off, p + 3, 4);
            if (off >= 0x80 && off <= 0x400) {
                return off;
            }
        }
    }
    return 0xE4;
}

// In TR3, CalculateLaraLighting starts with `mov rcx, [rip+disp32]` (48 8B 0D disp32) loading g_lara_item.
std::uint8_t** FindTr3LaraItemGlobal(const std::uint8_t* calcLightOrig) {
    for (std::size_t i = 0; i < 40; ++i) {
        const std::uint8_t* p = calcLightOrig + i;
        if (p[0] == 0x48 && p[1] == 0x8B && p[2] == 0x0D) {
            std::int32_t disp = 0;
            std::memcpy(&disp, p + 3, 4);
            const auto target = reinterpret_cast<std::uintptr_t>(p + 7) + static_cast<std::intptr_t>(disp);
            return reinterpret_cast<std::uint8_t**>(target);
        }
    }
    return nullptr;
}

void HookLaraLightingCall(
    HMODULE gameDll,
    const char* dllLabel,
    std::uint8_t* textStart,
    std::size_t textSize,
    const std::uint8_t* drawLaraTrmAob,
    bool useClassicLighting) {
    std::uint8_t** ctxPtr = FindContextPtrBefore(drawLaraTrmAob);
    const std::uint8_t* drawLaraTrmFn = FindFunctionStartBefore(textStart, drawLaraTrmAob);
    if (ctxPtr == nullptr || drawLaraTrmFn == nullptr) {
        CMO_LOG_ERROR("[Hybrid] Could not resolve g_context or DrawLaraTRM entry in %s", dllLabel);
        return;
    }

    // Find the unique E8 CALL to drawLaraTrmFn inside DrawLara.
    std::uint8_t* callToDrawLaraTrm = nullptr;
    for (std::size_t i = 0; i + 5 <= textSize; ++i) {
        if (textStart[i] == 0xE8) {
            std::int32_t disp = 0;
            std::memcpy(&disp, textStart + i + 1, 4);
            const std::uint8_t* target = textStart + i + 5 + static_cast<std::intptr_t>(disp);
            if (target == drawLaraTrmFn) {
                callToDrawLaraTrm = textStart + i;
                break;
            }
        }
    }
    if (callToDrawLaraTrm == nullptr) {
        CMO_LOG_ERROR("[Hybrid] Could not find CALL to DrawLaraTRM in %s", dllLabel);
        return;
    }

    // Locate CalculateLaraLighting CALL before callToDrawLaraTrm:
    // - In TR3, CalculateLaraLighting is at callToDrawLaraTrm - 0x08 (preceded by phd_RotYXZ CALL at -0x0D).
    // - In TR1/TR2, CalculateObjectLighting is at callToDrawLaraTrm - 0x3D (in range -0x35..-0x41).
    std::uint8_t* calcLightCall = nullptr;
    std::uint8_t* calcLightOrig = nullptr;
    bool isTr3 = false;

    if (callToDrawLaraTrm - 0x0D >= textStart &&
        callToDrawLaraTrm[-0x0D] == 0xE8 &&
        callToDrawLaraTrm[-0x08] == 0xE8) {
        std::uint8_t* cand = callToDrawLaraTrm - 0x08;
        std::int32_t disp = 0;
        std::memcpy(&disp, cand + 1, 4);
        std::uint8_t* target = cand + 5 + static_cast<std::intptr_t>(disp);
        if (target >= textStart && target < textStart + textSize) {
            calcLightCall = cand;
            calcLightOrig = target;
            isTr3 = true;
        }
    }

    if (calcLightCall == nullptr) {
        for (int back = 0x35; back <= 0x41; ++back) {
            if (callToDrawLaraTrm - back < textStart) break;
            std::uint8_t* cand = callToDrawLaraTrm - back;
            if (cand[0] == 0xE8) {
                std::int32_t disp = 0;
                std::memcpy(&disp, cand + 1, 4);
                std::uint8_t* target = cand + 5 + static_cast<std::intptr_t>(disp);
                if (target >= textStart && target < textStart + textSize) {
                    calcLightCall = cand;
                    calcLightOrig = target;
                    break;
                }
            }
        }
    }
    if (calcLightCall == nullptr || calcLightOrig == nullptr) {
        CMO_LOG_ERROR("[Hybrid] Could not find CalculateObjectLighting CALL before DrawLaraTRM in %s", dllLabel);
        return;
    }

    if (g_nextSlot >= kMaxSlots) {
        return;
    }
    const std::size_t slotIdx = g_nextSlot++;
    auto& slot = g_slots[slotIdx];
    slot.contextPtr = ctxPtr;
    slot.origFn = reinterpret_cast<FnCalcLighting>(calcLightOrig);
    slot.useClassicLighting = useClassicLighting;
    slot.isTr3 = isTr3;
    slot.itemAmbientOff = FindItemAmbientOffset(textStart, textSize);
    slot.lsAdderPtr = FindLsAdderGlobal(textStart, textSize);
    if (isTr3) {
        slot.laraItemGlobalPtr = FindTr3LaraItemGlobal(calcLightOrig);
        FindTr3AmbientRgbGlobals(textStart, textSize, slot.tr3AmbientR, slot.tr3AmbientG, slot.tr3AmbientB);
    }

    std::uint8_t* relay = AllocRelayNear(
        reinterpret_cast<std::uintptr_t>(calcLightCall),
        reinterpret_cast<void*>(kWrappers[slotIdx]));
    if (relay == nullptr) {
        CMO_LOG_ERROR("[Hybrid] Failed to allocate near relay for %s", dllLabel);
        return;
    }

    const std::intptr_t relDisp =
        reinterpret_cast<std::intptr_t>(relay) - reinterpret_cast<std::intptr_t>(calcLightCall + 5);
    if (relDisp < INT32_MIN || relDisp > INT32_MAX) {
        CMO_LOG_ERROR("[Hybrid] Relay out of rel32 range for %s", dllLabel);
        return;
    }

    std::uint8_t newCall[5];
    newCall[0] = 0xE8;
    const auto rel32 = static_cast<std::int32_t>(relDisp);
    std::memcpy(newCall + 1, &rel32, 4);

    if (PatchBytes(calcLightCall, newCall, sizeof(newCall))) {
        const auto dllBase = reinterpret_cast<std::uintptr_t>(gameDll);
        const bool classicReady =
            slot.useClassicLighting &&
            ((slot.isTr3 && slot.laraItemGlobalPtr != nullptr && slot.tr3AmbientR != nullptr) ||
             (!slot.isTr3 && slot.lsAdderPtr != nullptr));
        CMO_LOG_INFO("[Hybrid] Hooked DrawLara lighting CALL in %s at +0x%llX (orig=+0x%llX, bridge=%s, ambientOff=0x%X)",
                     dllLabel,
                     static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(calcLightCall) - dllBase),
                     static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(calcLightOrig) - dllBase),
                     classicReady ? (slot.isTr3 ? "classic_rgb" : "classic_ls") : "remastered",
                     slot.itemAmbientOff);
    }
}

} // namespace

void ApplyHybridPatchesToGameDll(HMODULE gameDll, const char* dllLabel, const HybridPatchOptions& opts) {
    if (gameDll == nullptr || (!opts.enableHybridTrmLara && !opts.enableOutfitMenuInClassic)) {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(g_patchMutex);
        if (g_patchedDlls.count(gameDll) > 0) {
            return;
        }
        g_patchedDlls.insert(gameDll);
    }

    std::uint8_t* textStart = nullptr;
    std::size_t textSize = 0;
    if (!GetTextSection(gameDll, textStart, textSize)) {
        CMO_LOG_ERROR("[Hybrid] Could not locate .text section in %s", dllLabel);
        return;
    }

    const auto dllBase = reinterpret_cast<std::uintptr_t>(gameDll);

    // Patch 1: DrawLara & DrawHair Classic-mode branch
    // AOB: F6 [80..87] 54 08 00 00 01 0F 84 ?? ?? ?? ?? [48|49|4C|4D] 63 [80..BF] 48 03 00 00
    if (opts.enableHybridTrmLara && textSize >= 20) {
        int drawPatched = 0;
        const std::uint8_t* lastHit = nullptr;
        const std::uint8_t nops6[6] = {0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
        for (std::size_t i = 0; i + 20 <= textSize; ++i) {
            const std::uint8_t* p = textStart + i;
            if (p[0] == 0xF6 && (p[1] >= 0x80 && p[1] <= 0x87) &&
                p[2] == 0x54 && p[3] == 0x08 && p[4] == 0x00 && p[5] == 0x00 && p[6] == 0x01 &&
                p[7] == 0x0F && p[8] == 0x84 &&
                (p[13] == 0x48 || p[13] == 0x49 || p[13] == 0x4C || p[13] == 0x4D) &&
                p[14] == 0x63 && (p[15] >= 0x80 && p[15] <= 0xBF) &&
                p[16] == 0x48 && p[17] == 0x03 && p[18] == 0x00 && p[19] == 0x00) {
                std::uint8_t* jeAddr = textStart + i + 7;
                if (PatchBytes(jeAddr, nops6, sizeof(nops6))) {
                    ++drawPatched;
                    lastHit = p; // 2nd hit is always DrawLaraTRM across TR1, TR2, and TR3
                    CMO_LOG_INFO("[Hybrid] Patched TRM DrawLara/DrawHair branch in %s at +0x%llX",
                                 dllLabel,
                                 static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(jeAddr) - dllBase));
                }
            }
        }
        if (drawPatched == 0) {
            CMO_LOG_ERROR("[Hybrid] DrawLara/DrawHair AOB not found in %s (safe fallback: untouched)", dllLabel);
        } else if (lastHit != nullptr) {
            // Patch 1b: Wrap DrawLara's CalculateLaraLighting call to bridge Classic lighting (or Remastered fallback)
            HookLaraLightingCall(gameDll, dllLabel, textStart, textSize, lastHit, opts.useClassicLighting);
        }

        // Patch 1c: DrawHairTRM init/collision Classic-mode branch
        // AOB: F6 [80..87] 54 08 00 00 01 0F 84 ?? ?? ?? ?? 48 89 6C 24 30 48 89 74 24 38
        for (std::size_t i = 0; i + 23 <= textSize; ++i) {
            const std::uint8_t* p = textStart + i;
            if (p[0] == 0xF6 && (p[1] >= 0x80 && p[1] <= 0x87) &&
                p[2] == 0x54 && p[3] == 0x08 && p[4] == 0x00 && p[5] == 0x00 && p[6] == 0x01 &&
                p[7] == 0x0F && p[8] == 0x84 &&
                p[13] == 0x48 && p[14] == 0x89 && p[15] == 0x6C && p[16] == 0x24 && p[17] == 0x30 &&
                p[18] == 0x48 && p[19] == 0x89 && p[20] == 0x74 && p[21] == 0x24 && p[22] == 0x38) {
                std::uint8_t* jeAddr = textStart + i + 7;
                if (PatchBytes(jeAddr, nops6, sizeof(nops6))) {
                    CMO_LOG_INFO("[Hybrid] Patched TRM DrawHair init branch in %s at +0x%llX",
                                 dllLabel,
                                 static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(jeAddr) - dllBase));
                }
            }
        }

        // Patch 1d: Hair root position helper (short `je` before outfit ID check)
        // AOB: F6 [80..87] 54 08 00 00 01 74 ?? [48|49|4C|4D] 63 [80..BF] 48 03 00 00
        const std::uint8_t nops2[2] = {0x90, 0x90};
        for (std::size_t i = 0; i + 16 <= textSize; ++i) {
            const std::uint8_t* p = textStart + i;
            if (p[0] == 0xF6 && (p[1] >= 0x80 && p[1] <= 0x87) &&
                p[2] == 0x54 && p[3] == 0x08 && p[4] == 0x00 && p[5] == 0x00 && p[6] == 0x01 &&
                p[7] == 0x74 &&
                (p[9] == 0x48 || p[9] == 0x49 || p[9] == 0x4C || p[9] == 0x4D) &&
                p[10] == 0x63 && (p[11] >= 0x80 && p[11] <= 0xBF) &&
                p[12] == 0x48 && p[13] == 0x03 && p[14] == 0x00 && p[15] == 0x00) {
                std::uint8_t* jeAddr = textStart + i + 7;
                if (PatchBytes(jeAddr, nops2, sizeof(nops2))) {
                    CMO_LOG_INFO("[Hybrid] Patched TRM Hair root helper in %s at +0x%llX",
                                 dllLabel,
                                 static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(jeAddr) - dllBase));
                }
            }
        }

        // Patch 1e: DrawHairTRM actual draw gate (enables matching .TRM braid in Classic mode across TR1, TR2, TR3)
        // AOB: 48 85 C0 74 ?? F6 [80..87] 54 08 00 00 01 74 11 48 8D 0D ?? ?? ?? ?? E8
        for (std::size_t i = 0; i + 22 <= textSize; ++i) {
            const std::uint8_t* p = textStart + i;
            if (p[0] == 0x48 && p[1] == 0x85 && p[2] == 0xC0 && p[3] == 0x74 &&
                p[5] == 0xF6 && (p[6] >= 0x80 && p[6] <= 0x87) &&
                p[7] == 0x54 && p[8] == 0x08 && p[9] == 0x00 && p[10] == 0x00 && p[11] == 0x01 &&
                p[12] == 0x74 && p[13] == 0x11 &&
                p[14] == 0x48 && p[15] == 0x8D && p[16] == 0x0D && p[21] == 0xE8) {
                std::uint8_t* jeAddr = textStart + i + 12;
                if (PatchBytes(jeAddr, nops2, sizeof(nops2))) {
                    CMO_LOG_INFO("[Hybrid] Patched TRM Hair draw gate in %s at +0x%llX",
                                 dllLabel,
                                 static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(jeAddr) - dllBase));
                }
            }
        }
    }

    // Patch 2: Un-grey the Outfit menu & Photo Mode Outfit row while in Classic graphics mode
    if (opts.enableOutfitMenuInClassic && textSize >= 30) {
        int menuPatched = 0;
        const std::uint8_t jmpShort[2] = {0xEB, 0x03};
        const std::uint8_t nops2[2] = {0x90, 0x90};
        for (std::size_t i = 0; i + 8 <= textSize; ++i) {
            const std::uint8_t* p = textStart + i;
            if (p[0] == 0x84 && (p[1] >= 0x80 && p[1] <= 0xBF) &&
                p[2] == 0x54 && p[3] == 0x08 && p[4] == 0x00 && p[5] == 0x00 &&
                p[6] == 0x75 && p[7] == 0x03) {
                std::uint8_t* jneAddr = textStart + i + 6;
                if (PatchBytes(jneAddr, jmpShort, sizeof(jmpShort))) {
                    ++menuPatched;
                    CMO_LOG_INFO("[Hybrid] Unlocked Outfit menu in Classic mode in %s at +0x%llX",
                                 dllLabel,
                                 static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(jneAddr) - dllBase));
                }
            }
        }
        // Pause Menu Outfit row white text (all 1..41 supported in hybrid_trm)
        // Steam AOB (6-byte `and [reg], ~0x4000`):       F6 [80..87] 54 08 00 00 01 74 14 81 [20..27] FF BF FF FF
        // Epic AOB  (7-byte REX.B `and [r8..r15], ~0x4000`): F6 [80..87] 54 08 00 00 01 74 15 41 81 [20..27] FF BF FF FF
        for (std::size_t i = 0; i + 24 <= textSize; ++i) {
            std::uint8_t* p = textStart + i;
            if (p[0] != 0xF6 || p[1] < 0x80 || p[1] > 0x87 ||
                p[2] != 0x54 || p[3] != 0x08 || p[4] != 0x00 || p[5] != 0x00 || p[6] != 0x01 ||
                p[7] != 0x74) {
                continue;
            }
            const bool isSteamForm =
                (p[8] == 0x14 && p[9] == 0x81 && (p[10] >= 0x20 && p[10] <= 0x27) &&
                 p[11] == 0xFF && p[12] == 0xBF && p[13] == 0xFF && p[14] == 0xFF);
            const bool isEpicForm =
                (p[8] == 0x15 && p[9] == 0x41 && p[10] == 0x81 && (p[11] >= 0x20 && p[11] <= 0x27) &&
                 p[12] == 0xFF && p[13] == 0xBF && p[14] == 0xFF && p[15] == 0xFF);
            if (isSteamForm || isEpicForm) {
                if (PatchBytes(p + 7, nops2, sizeof(nops2))) {
                    CMO_LOG_INFO("[Hybrid] Un-greyed Pause Menu Outfit row in %s at +0x%llX",
                                 dllLabel,
                                 static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(p + 7) - dllBase));
                }
                break;
            }
        }
        // Photo Mode Outfit row white text (all 1..41 supported in hybrid_trm)
        const std::uint8_t jmpWhite[2] = {0xEB, 0x1D};
        for (std::size_t i = 0; i + 30 <= textSize; ++i) {
            std::uint8_t* p = textStart + i;
            if (p[0] == 0xF6 && (p[1] >= 0x80 && p[1] <= 0x87) &&
                p[2] == 0x54 && p[3] == 0x08 && p[4] == 0x00 && p[5] == 0x00 && p[6] == 0x01 &&
                p[7] == 0x75 && p[8] == 0x1D &&
                p[17] == 0xFF && p[18] == 0xC0 && p[19] == 0x3B && p[20] == 0x05 &&
                p[25] == 0x74 && p[26] == 0x0B) {
                if (PatchBytes(p + 7, jmpWhite, sizeof(jmpWhite))) {
                    CMO_LOG_INFO("[Hybrid] Un-greyed Photo Mode Outfit row in %s at +0x%llX",
                                 dllLabel,
                                 static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(p + 7) - dllBase));
                }
                break;
            }
        }
        if (menuPatched == 0) {
            CMO_LOG_ERROR("[Hybrid] Outfit menu Classic-mode AOB not found in %s", dllLabel);
        }
    }
}

} // namespace cmo::runtime
