#include <optional>
#include <span>

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winuser.h>
#include <psapi.h>

#include <ppp.h>
#include <safetyhook.hpp>
#include <steam/steam_api.h>

#include "gui.h"
#include "virtual-socket.h"
#include "virtual-socket-debug.h"

constexpr auto find_DispatchMessages = &ppp::any<"o[83] EC ?? 53 56 8B 35 ?? ?? ?? ?? 8D 44 24 ?? 6A"_pattern>;
static auto hook_DispatchMessages = SafetyHookInline {};
void detour_DispatchMessages();

constexpr auto find_IsDipSwitchOn = &ppp::any<"E8 r[?? ?? ?? ??] 84 C0 75 ?? 8B 3D"_pattern>;
static auto hook_IsDipSwitchOn = SafetyHookInline {};
bool __stdcall detour_IsDipSwitchOn(unsigned int index);

void detour_DispatchMessages() {
    SteamAPI_RunCallbacks();
    virtual_socket_run_callbacks();
    hook_DispatchMessages.call();
}

bool __stdcall detour_IsDipSwitchOn(unsigned int index) {
    if (index == 0) { // server/client dipswitch, always force server
        return true;
    }
    return hook_IsDipSwitchOn.stdcall<bool>(index);
}

DWORD WINAPI load_mod(void* handle) {
    if (handle != nullptr && handle != INVALID_HANDLE_VALUE) {
        WaitForSingleObject(handle, 1000);
        CloseHandle(handle);
    }

    // TODO: Should not fail if there is another mod that started SteamAPI before us
    SteamErrMsg steamErrMsg;
    if (SteamAPI_InitEx(&steamErrMsg) != k_ESteamAPIInitResult_OK) {
        MessageBoxA(nullptr, steamErrMsg, "Failed to initialize Steam API", MB_OK | MB_ICONERROR);
        return -1;
    }

    MODULEINFO module_info;
    if (!GetModuleInformation(GetCurrentProcess(), GetModuleHandleA(nullptr), &module_info, sizeof(MODULEINFO))) {
        return -1;
    }

    const auto module_span = std::span<char const>((char*)module_info.lpBaseOfDll, module_info.SizeOfImage);
    auto match_DispatchMessages = find_DispatchMessages(module_span, (uintptr_t)module_info.lpBaseOfDll);
    auto match_IsDipSwitchOn = find_IsDipSwitchOn(module_span, (uintptr_t)module_info.lpBaseOfDll);

    if (!match_DispatchMessages || !match_IsDipSwitchOn) {
        MessageBoxA(nullptr, "Could not match signatures", nullptr, MB_OK | MB_ICONERROR);
        return -1;
    }

    hook_DispatchMessages = safetyhook::create_inline(std::get<1>(*match_DispatchMessages), detour_DispatchMessages);
    hook_IsDipSwitchOn = safetyhook::create_inline(std::get<1>(*match_IsDipSwitchOn), detour_IsDipSwitchOn);

    if (!virtual_socket_init(nullptr, &module_info)
        || !gui_init(nullptr, &module_info)) {
            MessageBoxA(nullptr, "Virtual socket/GUI subsystem failed to initialize", nullptr, MB_OK | MB_ICONERROR);
        return -1;
    }

    //virtual_socket_debug_init(nullptr);

    return 0;
}

void unload_mod() {
    gui_dtor(nullptr);
    //virtual_socket_debug_dtor(nullptr);
    virtual_socket_dtor(nullptr);
    hook_DispatchMessages.reset();
    hook_IsDipSwitchOn.reset();
    SteamAPI_Shutdown();
}

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpReserved) {
    if (fdwReason == DLL_PROCESS_DETACH) {
        unload_mod();
        return TRUE;
    }

    if (fdwReason != DLL_PROCESS_ATTACH) {
        return TRUE;
    }

    DisableThreadLibraryCalls(hinstDLL);

    HANDLE currentThread = nullptr;
    BOOL result = DuplicateHandle(
        GetCurrentProcess(), GetCurrentThread(),
        GetCurrentProcess(), &currentThread,
        SYNCHRONIZE, FALSE, 0);

    if (result) {
        CreateThread(NULL, 0, load_mod, currentThread, 0, NULL);
    } else {
        load_mod(nullptr);
    }

    return TRUE;
}
