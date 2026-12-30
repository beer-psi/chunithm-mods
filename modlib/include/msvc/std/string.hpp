#pragma once

namespace msvc {
namespace std {

template <class CharT>
struct basic_string {
    union {
        CharT _data[16 / sizeof(CharT)];
        CharT* _ptr;
    };
    size_t _length;
    size_t _capacity;

    CharT* data() {
        if (_capacity > 16 / sizeof(CharT) - 1) {
            return _ptr;
        } else {
            return (CharT*)&_data;
        }
    }
};

using string = basic_string<char>;

}; // namespace msvc::std
}; // namespace msvc
