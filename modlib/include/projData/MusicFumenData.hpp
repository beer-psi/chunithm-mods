#pragma once

#include <cstddef>
#include <cstdint>

#include "msvc/std/string.hpp"

#include "FilePath.hpp"

namespace projData {

struct MusicFumenData {
    uint8_t type;
    bool enable;
    FilePath file;
    uint32_t level;
    uint32_t levelDecimal;
    msvc::std::string notesDesigner;
    int32_t defaultBpm;
};

static_assert(offsetof(MusicFumenData, type) == 0);
static_assert(offsetof(MusicFumenData, enable) == 0x01);
static_assert(offsetof(MusicFumenData, file) == 0x04);
static_assert(offsetof(MusicFumenData, level) == 0x1C);
static_assert(offsetof(MusicFumenData, levelDecimal) == 0x20);
static_assert(offsetof(MusicFumenData, notesDesigner) == 0x24);
static_assert(offsetof(MusicFumenData, defaultBpm) == 0x3C);

static_assert(sizeof(MusicFumenData) == 0x40);

}; // namespace projData
