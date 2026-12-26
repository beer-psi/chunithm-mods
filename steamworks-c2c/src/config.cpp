#include "config.h"

#include <string>

using namespace config;

static std::wstring get_config_path() {
    DWORD n = GetEnvironmentVariableW(L"SEGATOOLS_CONFIG_PATH", nullptr, 0);

    if (n == 0) {
        return L".\\segatools.ini";
    }

    std::wstring result(n, L'\0');
    GetEnvironmentVariableW(L"SEGATOOLS_CONFIG_PATH", result.data(), result.size());

    return result;
}

void config::init() {
    std::wstring config_path = get_config_path();

    vk_overlay = GetPrivateProfileIntW(
        L"steamworks",
        L"overlay",
        VK_INSERT,
        config_path.data());
}
