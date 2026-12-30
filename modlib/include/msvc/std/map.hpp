#pragma once

#include <cstdint>

#include "pair.hpp"

namespace msvc {
namespace std {


template <class T>
struct _Tree_node {
    _Tree_node<T>* left;
    _Tree_node<T>* parent;
    _Tree_node<T>* right;
    uint8_t color;
    bool isnil;
    T value;
};

template <class Key, class T>
struct map {
    _Tree_node<pair<Key, T>>* head;
    size_t size;
};

}; // namespace msvc::std
}; // namespace msvc
