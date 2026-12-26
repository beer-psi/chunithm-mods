#include <cstdint>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace config {
    inline int32_t vk_overlay = VK_INSERT;
    inline std::string logfile = {};

    void init();
}; // namespace config
