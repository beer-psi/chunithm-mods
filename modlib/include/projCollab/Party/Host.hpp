#pragma once

#include "earth/StateMachine.hpp"
#include "Member.hpp"
#include "RecruitInfo.hpp"

namespace projCollab {
namespace Party {

struct Host {
    union {
        void* vftable;
        earth::StateMachine StateMachine;
    };
    uint8_t __listenSocket[0x24]; // ListenSocket
    uint8_t __broadcastSocket[0xC4]; // BroadcastSocket
    msvc::std::vector<Member> _memberList;
    RecruitInfo _recruitInfo;
    uint8_t _padding[0x1E5];
};

static_assert(sizeof(Host) == 0x440);
static_assert(offsetof(Host, _recruitInfo) == 0x160);

}; // namespace projCollab::Party
}; // namespace projCollab
