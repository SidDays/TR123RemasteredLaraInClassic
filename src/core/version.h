#pragma once

#include <cstdint>
#include <string>

namespace cmo {

struct BinaryFingerprint {
    std::string exeName;
    std::uint32_t timeDateStamp = 0;
    std::uint32_t sizeOfImage = 0;
    std::string sha256;
};

struct ResolvedOffsets {
    enum class Source {
        None,
        VersionsIniExact,
        VersionsIniPeHeader,
        AobScan,
    };

    Source source = Source::None;
    std::string matchedPatchName;
    std::uintptr_t outfitIdAddress = 0;
};

// Computes PE header metadata and SHA-256 of the host process executable.
BinaryFingerprint GetHostBinaryFingerprint();

// Resolves game-version-dependent offsets using versions.ini and AOB scanning.
ResolvedOffsets ResolveGameOffsets(const std::wstring& gameDir, const BinaryFingerprint& fp);

} // namespace cmo
