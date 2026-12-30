#pragma once

#include "msvc/std/vector.hpp"

#include "StateMachineBase.hpp"
#include "StateMachineParamBase.hpp"

namespace earth {

struct StateMachine;

struct StateMachineVTable {
    void (__thiscall *UpdateState)(StateMachine* self);
    void (__thiscall *vf2)(StateMachine* self, int a1);
    StateMachine* (__thiscall *Dtor)(StateMachine* self, uint8_t freeFlags);

    // A state can have a child state machine attached to it, which will be executed
    // after the parent state machine. The default implementation is to query the
    // Factory instance in StateMachineBase.
    StateMachineBase* (__thiscall *CreateChildStateMachine)(StateMachine* self);

    void (__thiscall *InvokeCurrentStateInitFunc)(StateMachine* self);
    void (__thiscall *InvokeCurrentStateUpdateFunc)(StateMachine* self);
    void (__thiscall *InvokeCurrentStateExitFunc)(StateMachine* self);

    // If self->StateMachineBase.NextState > -1:
    // - Calls the exitFunc for the current state.
    // - Set self->StateMachineBase.CurrentState = self->StateMachineBase.NextState
    //       self->StateMachineBase.Unk0C = 0
    //       self->StateMachineBase.NextState = -1
    // - Calls the initFunc for the next state (now the current state).
    // - Attaches the child state machine for this state by querying CreateChildStateMachine.
    void (__thiscall *TransitionToNextState)(StateMachine* self);
};

// State machines know how many states they have because it's templated.
struct StateMachine {
    union {
        StateMachineVTable* VTable;
        StateMachineBase StateMachineBase;
    };

    // Implemented in game as a boost::ptr_vector<earth::StateMachineParamBase>.
    msvc::std::vector<StateMachineParamBase*> Params;

    // A StateMachine can have multiple StateMachineParam<T, N> attached to them.
    // By default, StateMachine->InvokeCurrentState{Init,Update,Exit}Func will only
    // execute the last param in the vector. However, the last param can choose to
    // set this within the handler, which will make it continue with the second-to-last
    // param (at the same state ID), then so on, until a handler does not set this
    // flag anymore.
    bool InvokeNextParam;

    // If this is set to true, StateMachine.UpdateState becomes a no-op.
    bool HasExited;

    // seems to just be some data attached to the state machine? this is not
    // necessarily the same type as the templated type, e.g. PlayMusic uses
    // it for some other game object.
    void* Context;
};

static_assert(offsetof(StateMachine, Params) == 0x58);
static_assert(offsetof(StateMachine, InvokeNextParam) == 0x64);
static_assert(offsetof(StateMachine, HasExited) == 0x65);
static_assert(offsetof(StateMachine, Context) == 0x68);

static_assert(sizeof(StateMachine) == 0x6C);

}; // namespace earth
