#pragma once

#include <cstddef>

#include "msvc/std/vector.hpp"

#include "FilePath.hpp"
#include "MusicFumenData.hpp"
#include "StringID.hpp"

namespace projData {

struct MusicData {
    StringID releaseTagName;
    bool disableFlag;
    int32_t exType;
    StringID name;
    msvc::std::string sortName;
    StringID artistName;
    msvc::std::vector<StringID> genreNames;
    StringID worksName;
    StringID labelName;
    FilePath jaketFile;
    bool firstLock;
    bool enableUltima;
    bool isGiftMusic;
    int32_t releaseDate;
    int32_t priority;
    StringID cueFileName;
    StringID worldsEndTagName;
    int32_t starDifType;
    StringID stageName;
    msvc::std::vector<MusicFumenData> fumens;
    msvc::std::string dataName;
};

static_assert(offsetof(MusicData, releaseTagName) == 0);
static_assert(offsetof(MusicData, disableFlag) == 0x34);
static_assert(offsetof(MusicData, exType) == 0x38);
static_assert(offsetof(MusicData, name) == 0x3C);
static_assert(offsetof(MusicData, sortName) == 0x70);
static_assert(offsetof(MusicData, artistName) == 0x88);
static_assert(offsetof(MusicData, genreNames) == 0xBC);
static_assert(offsetof(MusicData, worksName) == 0xC8);
static_assert(offsetof(MusicData, labelName) == 0xFC);
static_assert(offsetof(MusicData, jaketFile) == 0x130);
static_assert(offsetof(MusicData, firstLock) == 0x148);
static_assert(offsetof(MusicData, enableUltima) == 0x149);
static_assert(offsetof(MusicData, isGiftMusic) == 0x14A);
static_assert(offsetof(MusicData, releaseDate) == 0x14C);
static_assert(offsetof(MusicData, priority) == 0x150);
static_assert(offsetof(MusicData, cueFileName) == 0x154);
static_assert(offsetof(MusicData, worldsEndTagName) == 0x188);
static_assert(offsetof(MusicData, starDifType) == 0x1BC);
static_assert(offsetof(MusicData, stageName) == 0x1C0);
static_assert(offsetof(MusicData, fumens) == 0x1F4);
static_assert(offsetof(MusicData, dataName) == 0x200);

static_assert(sizeof(MusicData) == 0x218);

}; // namespace projData
