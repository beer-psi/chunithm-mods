#pragma once

#include <cstdint>

#include "StateMachineMethodSet.hpp"
#include "StateMachineParamBase.hpp"

namespace earth {

template <class T, size_t N>
struct StateMachineParam;

template <class T, size_t N>
struct StateMachineParamVtbl {
    StateMachineParam<T, N>* (__thiscall *Dtor)(StateMachineParam<T, N>* self, uint8_t freeFlags);
    void (__thiscall *InvokeInitFunc)(StateMachineParam<T, N>* self, int stateIndex);
    void (__thiscall *InvokeUpdateFunc)(StateMachineParam<T, N>* self, int stateIndex);
    void (__thiscall *InvokeExitFunc)(StateMachineParam<T, N>* self, int stateIndex);
};

// This is one common implemention, but not entirely correct, because StateMachineMethodSet might have
// some extra nonsense in it. StateMachine will only invoke functions through the virtual methods.
template <class T, size_t N>
struct StateMachineParam {
    union {
        StateMachineParamVtbl<T, N> VTable;
        StateMachineParamBase StateMachineParamBase;
    };
    StateMachineMethodSet<T> MethodSets[N];
    T* Context;
};

}; // namespace earth
