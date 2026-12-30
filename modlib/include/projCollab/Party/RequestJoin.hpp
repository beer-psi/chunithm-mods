#pragma once

#include <cstdint>

#include "UserInfo.hpp"

namespace projCollab {
namespace Party {

struct RequestJoin {
    UserInfo userInfo;
    uint32_t groupId;
    uint32_t eventModeId;
};
static_assert(sizeof(RequestJoin) == 0xD8);

}; // namespace projCollab::Party
}; // namespace projCollab
