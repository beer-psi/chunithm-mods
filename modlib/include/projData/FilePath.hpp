#pragma once

#include "msvc/std/string.hpp"

namespace projData {

struct FilePath {
    msvc::std::string path;
};

static_assert(sizeof(FilePath) == 0x18);

}; // namespace projData
