#include "core/version.h"

#include <Windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>

namespace cmo {

namespace {

std::string BytesToHex(const std::uint8_t* data, std::size_t len) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(len * 2);
    for (std::size_t i = 0; i < len; ++i) {
        out.push_back(kHex[(data[i] >> 4) & 0xF]);
        out.push_back(kHex[data[i] & 0xF]);
    }
    return out;
}

std::string ComputeFileSha256(const std::wstring& filePath) {
    std::ifstream file(filePath, std::ios::binary);
    if (!file) {
        return {};
    }

    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_HASH_HANDLE hHash = nullptr;
    if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, 0))) {
        return {};
    }

    DWORD hashObjSize = 0;
    DWORD cbData = 0;
    DWORD hashLen = 0;
    std::string result;

    if (BCRYPT_SUCCESS(BCryptGetProperty(hAlg, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&hashObjSize),
                                         sizeof(hashObjSize), &cbData, 0)) &&
        BCRYPT_SUCCESS(BCryptGetProperty(hAlg, BCRYPT_HASH_LENGTH, reinterpret_cast<PUCHAR>(&hashLen),
                                         sizeof(hashLen), &cbData, 0))) {
        std::vector<std::uint8_t> hashObj(hashObjSize);
        std::vector<std::uint8_t> hashBuf(hashLen);

        if (BCRYPT_SUCCESS(BCryptCreateHash(hAlg, &hHash, hashObj.data(), hashObjSize, nullptr, 0, 0))) {
            std::vector<char> chunk(64 * 1024);
            bool ok = true;
            while (file) {
                file.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
                const auto readCount = static_cast<ULONG>(file.gcount());
                if (readCount > 0) {
                    if (!BCRYPT_SUCCESS(BCryptHashData(hHash, reinterpret_cast<PUCHAR>(chunk.data()), readCount, 0))) {
                        ok = false;
                        break;
                    }
                }
            }
            if (ok && BCRYPT_SUCCESS(BCryptFinishHash(hHash, hashBuf.data(), hashLen, 0))) {
                result = BytesToHex(hashBuf.data(), hashBuf.size());
            }
            BCryptDestroyHash(hHash);
        }
    }

    BCryptCloseAlgorithmProvider(hAlg, 0);
    return result;
}

std::string ToLowerAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string WideToUtf8(const std::wstring& ws) {
    if (ws.empty()) {
        return {};
    }
    const int size = WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), static_cast<int>(ws.size()), nullptr, 0, nullptr, nullptr);
    if (size <= 0) {
        return {};
    }
    std::string out(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), static_cast<int>(ws.size()), out.data(), size, nullptr, nullptr);
    return out;
}

std::uint64_t ParseHexOrDec(const std::string& str) {
    if (str.empty()) {
        return 0;
    }
    try {
        return std::stoull(str, nullptr, 0);
    } catch (...) {
        return 0;
    }
}

std::string ReadIniKey(const std::wstring& iniPath, const std::wstring& section, const wchar_t* key) {
    wchar_t buf[512] = {};
    GetPrivateProfileStringW(section.c_str(), key, L"", buf, static_cast<DWORD>(std::size(buf)), iniPath.c_str());
    return WideToUtf8(buf);
}

struct AobByte {
    std::uint8_t value = 0;
    bool wildcard = false;
};

std::vector<AobByte> ParseAobPattern(const std::string& patternStr) {
    std::vector<AobByte> pattern;
    std::istringstream iss(patternStr);
    std::string token;
    while (iss >> token) {
        if (token == "?" || token == "??") {
            pattern.push_back({0, true});
        } else {
            try {
                const auto val = std::stoul(token, nullptr, 16);
                pattern.push_back({static_cast<std::uint8_t>(val & 0xFF), false});
            } catch (...) {
                return {};
            }
        }
    }
    return pattern;
}

std::uintptr_t ScanModuleForAob(HMODULE mod, const std::vector<AobByte>& pattern) {
    if (mod == nullptr || pattern.empty()) {
        return 0;
    }
    const auto base = reinterpret_cast<const std::uint8_t*>(mod);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        return 0;
    }
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        return 0;
    }

    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if ((sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) == 0) {
            continue;
        }
        const std::uint8_t* start = base + sec->VirtualAddress;
        const std::size_t size = sec->Misc.VirtualSize;
        if (size < pattern.size()) {
            continue;
        }
        const std::size_t limit = size - pattern.size();
        for (std::size_t off = 0; off <= limit; ++off) {
            bool match = true;
            for (std::size_t j = 0; j < pattern.size(); ++j) {
                if (!pattern[j].wildcard && start[off + j] != pattern[j].value) {
                    match = false;
                    break;
                }
            }
            if (match) {
                return reinterpret_cast<std::uintptr_t>(start + off);
            }
        }
    }
    return 0;
}

} // namespace

BinaryFingerprint GetHostBinaryFingerprint() {
    BinaryFingerprint fp;
    HMODULE exeMod = GetModuleHandleW(nullptr);
    if (exeMod == nullptr) {
        return fp;
    }

    wchar_t exePath[MAX_PATH] = {};
    if (GetModuleFileNameW(exeMod, exePath, MAX_PATH) > 0) {
        std::wstring full(exePath);
        const auto pos = full.find_last_of(L"\\/");
        fp.exeName = WideToUtf8(pos != std::wstring::npos ? full.substr(pos + 1) : full);
        fp.sha256 = ComputeFileSha256(full);
    }

    const auto* base = reinterpret_cast<const std::uint8_t*>(exeMod);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        if (nt->Signature == IMAGE_NT_SIGNATURE) {
            fp.timeDateStamp = nt->FileHeader.TimeDateStamp;
            fp.sizeOfImage = nt->OptionalHeader.SizeOfImage;
        }
    }

    return fp;
}

ResolvedOffsets ResolveGameOffsets(const std::wstring& gameDir, const BinaryFingerprint& fp) {
    ResolvedOffsets out;
    HMODULE exeMod = GetModuleHandleW(nullptr);
    if (exeMod == nullptr) {
        return out;
    }
    const auto exeBase = reinterpret_cast<std::uintptr_t>(exeMod);
    const std::wstring iniPath = gameDir + L"\\versions.ini";

    // Tier 1: Exact match in versions.ini (SHA-256 first, then PE TimeDateStamp + SizeOfImage).
    std::vector<wchar_t> secBuf(16 * 1024, L'\0');
    const DWORD chars = GetPrivateProfileSectionNamesW(secBuf.data(), static_cast<DWORD>(secBuf.size()), iniPath.c_str());
    if (chars > 0) {
        const std::string targetSha = ToLowerAscii(fp.sha256);
        const wchar_t* p = secBuf.data();
        while (*p != L'\0') {
            std::wstring sec(p);
            p += sec.size() + 1;

            if (sec == L"AOB") {
                continue;
            }

            const std::string iniSha = ToLowerAscii(ReadIniKey(iniPath, sec, L"SHA256"));
            const auto iniTs = static_cast<std::uint32_t>(ParseHexOrDec(ReadIniKey(iniPath, sec, L"TimeDateStamp")));
            const auto iniSz = static_cast<std::uint32_t>(ParseHexOrDec(ReadIniKey(iniPath, sec, L"SizeOfImage")));
            const auto outfitRva = static_cast<std::uintptr_t>(ParseHexOrDec(ReadIniKey(iniPath, sec, L"OutfitIdRva")));

            if (outfitRva == 0) {
                continue;
            }

            if (!targetSha.empty() && !iniSha.empty() && iniSha == targetSha) {
                out.source = ResolvedOffsets::Source::VersionsIniExact;
                out.matchedPatchName = WideToUtf8(sec);
                out.outfitIdAddress = exeBase + outfitRva;
                return out;
            }

            if (out.source == ResolvedOffsets::Source::None &&
                fp.timeDateStamp != 0 && iniTs == fp.timeDateStamp &&
                fp.sizeOfImage != 0 && iniSz == fp.sizeOfImage) {
                out.source = ResolvedOffsets::Source::VersionsIniPeHeader;
                out.matchedPatchName = WideToUtf8(sec);
                out.outfitIdAddress = exeBase + outfitRva;
            }
        }
    }

    if (out.source != ResolvedOffsets::Source::None) {
        return out;
    }

    // Tier 2: AOB pattern scan from [AOB] in versions.ini.
    const std::string patStr = ReadIniKey(iniPath, L"AOB", L"OutfitIdPattern");
    if (!patStr.empty()) {
        const auto pattern = ParseAobPattern(patStr);
        const auto ripOff = static_cast<std::size_t>(ParseHexOrDec(ReadIniKey(iniPath, L"AOB", L"OutfitIdRipOffset")));
        const auto instLen = static_cast<std::size_t>(ParseHexOrDec(ReadIniKey(iniPath, L"AOB", L"OutfitIdInstLen")));
        if (!pattern.empty() && instLen > ripOff) {
            const std::uintptr_t hit = ScanModuleForAob(exeMod, pattern);
            if (hit != 0) {
                const auto disp = *reinterpret_cast<const std::int32_t*>(hit + ripOff);
                out.source = ResolvedOffsets::Source::AobScan;
                out.matchedPatchName = "AOB";
                out.outfitIdAddress = hit + instLen + disp;
                return out;
            }
        }
    }

    // Tier 3: Graceful fallback (Source::None).
    return out;
}

} // namespace cmo
