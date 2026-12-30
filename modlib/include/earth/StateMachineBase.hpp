#pragma once

#include <cstddef>
#include <cstdint>

#include "boost/smart_ptr/scoped_ptr.hpp"
#include "msvc/std/string.hpp"
#include "msvc/std/vector.hpp"
#include "Factory.hpp"

namespace earth {

// earth::StateMachineBase
struct StateMachineBase;

struct StateMachineBaseVTable {
    // Virtual method implemented by concrete earth::StateMachine implementations.
    void (__thiscall *UpdateState)(StateMachineBase* self);

    // A setter for StateMachineBase.Unk08.
    void (__thiscall *vf2)(StateMachineBase* self, int a1);

    StateMachineBase* (__thiscall *Dtor)(StateMachineBase* self, uint8_t freeFlags);
};

struct StateMachineBase {
    StateMachineBaseVTable* VTable;

    int32_t Unk04;
    int32_t Unk08;

    // Number of frames this state has been active for.
    int32_t StateFrame;

    int32_t CurrentState;
    int32_t NextState;
    int32_t StateCount;

    // The name of the state machine itself.
    msvc::std::string Name;

    // The name of the states.
    msvc::std::vector<msvc::std::string> StateNames;

    // The child state machine currently attached to this state machine. It will
    // be updated after the main state machine.
    boost::scoped_ptr<StateMachineBase> ChildStateMachine;

    Factory<int, StateMachineBase> ChildStateMachineFactory;
};

static_assert(offsetof(StateMachineBase, Unk04) == 0x04);
static_assert(offsetof(StateMachineBase, Unk08) == 0x08);
static_assert(offsetof(StateMachineBase, StateFrame) == 0x0C);
static_assert(offsetof(StateMachineBase, CurrentState) == 0x10);
static_assert(offsetof(StateMachineBase, NextState) == 0x14);
static_assert(offsetof(StateMachineBase, StateCount) == 0x18);
static_assert(offsetof(StateMachineBase, Name) == 0x1C);
static_assert(offsetof(StateMachineBase, StateNames) == 0x34);
static_assert(offsetof(StateMachineBase, ChildStateMachine) == 0x40);
static_assert(offsetof(StateMachineBase, ChildStateMachineFactory) == 0x44);
static_assert(sizeof(StateMachineBase) == 0x58);

}; // namespace earth
