#pragma once

#include "msvc/std/vector.hpp"

#include "StateMachineBase.hpp"
#include "StateMachineParamBase.hpp"

namespace earth {

// earth::StateMachine
struct StateMachine;

struct StateMachineVTable {
    void (__thiscall *vf1)(StateMachine* self);
    void (__thiscall *vf2)(StateMachine* self, int a1);
    StateMachine* (__thiscall *Dtor)(StateMachine* self, uint8_t freeFlags);

    void* vf4;

    void (__thiscall *InvokeCurrentStateInitFunc)(StateMachine* self);
    void (__thiscall *InvokeCurrentStateUpdateFunc)(StateMachine* self);
    void (__thiscall *InvokeCurrentStateExitFunc)(StateMachine* self);

    // If self->StateMachineBase.NextState > -1:
    // - Calls the exitFunc for the current state.
    // - Set self->StateMachineBase.CurrentState = self->StateMachineBase.NextState
    //       self->StateMachineBase.Unk0C = 0
    //       self->StateMachineBase.NextState = -1
    // - Calls the initFunc for the next state (now the current state).
    // - Does some other nonsense, not too sure.
    void (__thiscall *UpdateState)(StateMachine* self);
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

    // seems to just be some data attached to the state machine? this is not
    // necessarily the same type as the templated type, e.g. PlayMusic uses
    // it for some other game object.
    void* Context;
};

}; // namespace earth
