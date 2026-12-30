#pragma once

#include <cstdint>

namespace earth {

struct StateMachineParamBase;

struct StateMachineParamBaseVTable {
    StateMachineParamBase* (__thiscall *Dtor)(StateMachineParamBase* self, uint8_t freeFlags);
    void (__thiscall *InvokeInitFunc)(StateMachineParamBase* self, int stateIndex);
    void (__thiscall *InvokeUpdateFunc)(StateMachineParamBase* self, int stateIndex);
    void (__thiscall *InvokeExitFunc)(StateMachineParamBase* self, int stateIndex);
};

struct StateMachineParamBase {
    StateMachineParamBaseVTable* VTable;
};

}; // namespace earth
