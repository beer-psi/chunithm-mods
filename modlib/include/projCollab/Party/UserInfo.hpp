#pragma once

#include <cstdint>

namespace projCollab {
namespace Party {

struct UserInfo {
    uint8_t _padding[0x50];
    int32_t musicId;
    uint8_t _padding2[0x7C];
};
static_assert(sizeof(UserInfo) == 0xD0);

}; // namespace projCollab::Party
}; // namespace projCollab
