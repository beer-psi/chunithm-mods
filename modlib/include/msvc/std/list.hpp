#pragma once

namespace msvc {
namespace std {

template <class T>
struct list_node {
    list_node<T>* next;
    list_node<T>* previous;
    T value;
};

template <class T>
struct list {
    list_node<T>* head;
    size_t size;
};

}; // namespace msvc::std
}; // namespace msvc
