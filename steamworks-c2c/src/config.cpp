#include "config.h"

#include <string>

using namespace config;

static std::string get_config_path() {
    DWORD n = GetEnvironmentVariableA("SEGATOOLS_CONFIG_PATH", nullptr, 0);

    if (n == 0) {
        return ".\\segatools.ini";
    }

    std::string result(n, L'\0');
    GetEnvironmentVariableA("SEGATOOLS_CONFIG_PATH", result.data(), result.size());

    return result;
}

void config::init() {
    std::string config_path = get_config_path();

    vk_overlay = GetPrivateProfileIntA(
        "steamworks",
        "overlay",
        VK_INSERT,
        config_path.data());
    connect_timeout = GetPrivateProfileIntA(
        "steamworks",
        "connect_timeout",
        10,
        config_path.data());

    logfile.resize(32, L'\0');
    while (true) {
        DWORD n = GetPrivateProfileStringA(
            "steamworks",
            "logfile",
            "",
            logfile.data(),
            logfile.size(),
            config_path.data());

        // If neither lpAppName nor lpKeyName is NULL and the supplied destination buffer
        // is too small to hold the requested string, the string is truncated and followed
        // by a null character, and the return value is equal to nSize minus one.
        if (n != logfile.size() - 1) {
            logfile.resize(n);
            break;
        }

        logfile.resize(logfile.size() * 2, L'\0');
    }
}
