#pragma once

namespace msvc {
namespace std {

template <class T>
struct vector {
    T* first;
    T* last;
    T* end;
};

}; // namespace msvc::std
}; // namespace msvc
