#pragma once

#include <cstdint>
#include <cstddef>

#include "UserInfo.hpp"

namespace projCollab {
namespace Party {

struct RecruitInfo {
    UserInfo userInfo;
    int32_t musicId;
    int32_t groupId;
    int32_t eventModeId;
    uint8_t _padding[0x1C];
};

static_assert(sizeof(RecruitInfo) == 0xF8);
static_assert(offsetof(RecruitInfo, groupId) == 0xD4);

}; // namespace projCollab::Party
}; // namespace projCollab
