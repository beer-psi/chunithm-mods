#pragma once

namespace earth {

// TODO: Some of these can have more than 12 bytes WTF
// see projCollab::Party::Client for an example
template <class T>
struct StateMachineMethodSet {
    void (__thiscall *initFunc)(T* self);
    void (__thiscall *updateFunc)(T* self);
    void (__thiscall *exitFunc)(T* self);
};

}; // namespace earth
