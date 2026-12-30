#pragma once

namespace msvc {
namespace std {

template <class T>
struct vector {
    T* First;
    T* Last;
    T* End;
};

}; // namespace msvc::std
}; // namespace msvc
