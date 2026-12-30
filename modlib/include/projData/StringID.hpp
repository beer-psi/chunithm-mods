#pragma once

#include <cstdint>

#include "msvc/std/string.hpp"

namespace projData {

struct StringID {
    int32_t id;
    msvc::std::string str;
    msvc::std::string data;
};

static_assert(sizeof(StringID) == 0x34);

}; // namespace projData
