#pragma once

namespace earth {

template <class T>
struct FactoryConstructor;

template <class T>
struct FactoryConstructorVTable {
    void (__thiscall *vf1)(FactoryConstructor<T>* self);
    T* (__thiscall *Create)(FactoryConstructor<T> *self);
};

// In game, the actual class is FactoryConstructor<T, BaseT = T>, which creates
// an object of type T and casts it to an object of type BaseT.
//
// TODO: This seems to have some extra data attached to it? The node allocator
// for std::map<int, FactoryConstructor> seems to imply that each node is
// 0x24 bytes, but inside concrete state machine constructors you will usually only
// see 4 bytes being allocated for the vtable.
template <class T>
struct FactoryConstructor {
    FactoryConstructorVTable<T>* VTable;
};

}; // namespace earth
