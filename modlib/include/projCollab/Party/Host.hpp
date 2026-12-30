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
    uint8_t _padding1[0x04];
    int32_t unk70;
    uint8_t __listenSocket[0x24]; // ListenSocket
    uint8_t __broadcastSocket[0xC4]; // BroadcastSocket
    msvc::std::vector<Member> _memberList;
    RecruitInfo _recruitInfo;
    uint8_t _padding2[0x1DD];
};

static_assert(offsetof(Host, __listenSocket) == 0x74);
static_assert(offsetof(Host, __broadcastSocket) == 0x98);
static_assert(offsetof(Host, _memberList) == 0x15C);
static_assert(offsetof(Host, _recruitInfo) == 0x168);

static_assert(sizeof(Host) == 0x440);

}; // namespace projCollab::Party
}; // namespace projCollab
