#pragma once

#include <cstdint>

namespace projSys {

struct VersionInfo {
    char Name[64];
    uint8_t VerMajor;
    uint8_t VerMinor;
    uint8_t VerRelease;
    // some other nonsense after this i don't particularly care about
    uint8_t _padding[13];
};
static_assert(sizeof(VersionInfo) == 0x50);

}; // namespace projSys
