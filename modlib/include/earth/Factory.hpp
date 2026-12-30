#pragma once

#include <cstdint>

#include "msvc/std/map.hpp"
#include "FactoryConstructor.hpp"

namespace earth {

template <class Key, class T>
struct Factory;

template <class Key, class T>
struct FactoryVTable {
    void (__thiscall *Dtor)(Factory<Key, T>* self, uint8_t freeFlags);
};

template <class Key, class T>
struct Factory {
    FactoryVTable<Key, T>* VTable;
    msvc::std::map<Key, T*> Instances;
    msvc::std::map<Key, FactoryConstructor<T>> Factories;
};

}; // namespace earth
