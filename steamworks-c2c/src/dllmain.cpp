#include "safetyhook/easy.hpp"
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
#include <spdlog/spdlog.h>
#include <spdlog/cfg/env.h>
#include <spdlog/sinks/msvc_sink.h>
#include <steam/steam_api.h>

#include "game.h"
#include "gui.h"
#include "virtual-socket.h"
#include "virtual-socket-debug.h"

// Find DispatchMessageA import -> follow the only usage
constexpr auto find_DispatchMessages = &ppp::any<"o[83] EC ?? 53 56 8B 35 ?? ?? ?? ?? 8D 44 24 ?? 6A"_pattern>;
static auto hook_DispatchMessages = SafetyHookInline {};
void detour_DispatchMessages();

// Find string "IsDipSwitchOn" (amdaemon exception) -> follow up call chain
constexpr auto find_IsDipSwitchOn = &ppp::any<"E8 r[?? ?? ?? ??] 84 C0 75 ?? 8B 3D"_pattern>;
static auto hook_IsDipSwitchOn = SafetyHookInline {};
bool __stdcall detour_IsDipSwitchOn(unsigned int index);

// Find string "requestJoin refused because"
constexpr auto find_Host_HandleRequestJoin = &ppp::any<"o[51] 53 8B D9 8D 4C 24 ?? 51"_pattern>;
static auto hook_Host_HandleRequestJoin = SafetyHookInline {};
int __fastcall detour_Host_HandleRequestJoin(
    projCollab::Party::Host* self,
    void* edx,
    int* result,
    void* member,
    projCollab::Party::RequestJoin* requestJoin);

void detour_Client_RecvRecruit_skipGroupIdCheck(SafetyHookContext& ctx);

// Find boost iserializer get_instance() for projCollab::Party::StartRecruit, move up call chain into basic_istringstream
// Signature should land on JNZ instruction after CMP group IDs.
constexpr auto find_Client_RecvStartRecruit_groupIdCheck = &ppp::any<"o[75] ?? 8B 06 8D 8D"_pattern>;
static auto hook_Client_RecvStartRecruit_groupIdCheck = SafetyHookMid {};

// Similar to above, but projCollab::Party::FinishRecruit
constexpr auto find_Client_RecvFinishRecruit_groupIdCheck = &ppp::any<"o[75] ?? 8B 06 8D 4D ?? 51 8B CE FF 90"_pattern>;
static auto hook_Client_RecvFinishRecruit_groupIdCheck = SafetyHookMid {};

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

int __fastcall detour_Host_HandleRequestJoin(
    projCollab::Party::Host* self,
    void* edx,
    int* result,
    void* member,
    projCollab::Party::RequestJoin* requestJoin)
{
    // Fake the groupId so that joins from other matching groups are allowed
    requestJoin->groupId = self->Host_data._recruitInfo.groupId;

    return hook_Host_HandleRequestJoin.fastcall<int>(self, edx, result, member, requestJoin);
}

void detour_Client_RecvRecruit_skipGroupIdCheck(SafetyHookContext& ctx) {
    // movzx ECX, byte ptr [EAX]  ; EAX = Manager.GetGroup()
    // cmp   ECX, [EBP - 0x34]    ; EBP - 0x34: StartRecruit.RecruitInfo.GroupId
    // jnz   ...                  ; where we're at
    // ...                        ; continue checking for group ID
    ctx.eflags |= (1 << 6); // Set ZF=1 so the jump is not taken
}

DWORD WINAPI load_mod(void* handle) {
    if (handle != nullptr && handle != INVALID_HANDLE_VALUE) {
        WaitForSingleObject(handle, 1000);
        CloseHandle(handle);
    }

    spdlog::set_default_logger(
        spdlog::create<spdlog::sinks::msvc_sink_mt>("steamworks-c2c"));

#ifdef NDEBUG
    // SPDLOG_LEVEL=steamworks-c2c=debug
    spdlog::cfg::load_env_levels();
#else
    spdlog::set_level(spdlog::level::trace);
#endif

    spdlog::info("steamworks-c2c v{}", META_PROJECT_VERSION);

    // TODO: Should not fail if there is another mod that started SteamAPI before us
    SteamErrMsg steamErrMsg;
    if (SteamAPI_InitEx(&steamErrMsg) != k_ESteamAPIInitResult_OK) {
        spdlog::error("Failed to initialize Steam API: {}", steamErrMsg);
        return -1;
    }

    MODULEINFO module_info;
    if (!GetModuleInformation(GetCurrentProcess(), GetModuleHandleA(nullptr), &module_info, sizeof(MODULEINFO))) {
        spdlog::error("Could not get process module information: 0x{:X}", GetLastError());
        return -1;
    }

    const auto module_span = std::span<char const>((char*)module_info.lpBaseOfDll, module_info.SizeOfImage);
    auto match_DispatchMessages = find_DispatchMessages(module_span, (uintptr_t)module_info.lpBaseOfDll);
    auto match_IsDipSwitchOn = find_IsDipSwitchOn(module_span, (uintptr_t)module_info.lpBaseOfDll);
    auto match_Host_HandleRequestJoin = find_Host_HandleRequestJoin(module_span, (uintptr_t)module_info.lpBaseOfDll);
    auto match_Client_RecvStartRecruit_groupIdCheck = find_Client_RecvStartRecruit_groupIdCheck(module_span, (uintptr_t)module_info.lpBaseOfDll);
    auto match_Client_RecvFinishRecruit_groupIdCheck = find_Client_RecvFinishRecruit_groupIdCheck(module_span, (uintptr_t)module_info.lpBaseOfDll);

    if (!match_DispatchMessages
        || !match_IsDipSwitchOn
        || !match_Host_HandleRequestJoin
        || !match_Client_RecvStartRecruit_groupIdCheck
        || !match_Client_RecvFinishRecruit_groupIdCheck
    ) {
        spdlog::error("Could not find signatures");
        return -1;
    }

    spdlog::debug("found message queue dispatch function at 0x{:X}", std::get<1>(*match_DispatchMessages));
    spdlog::debug("found IsDipSwitchOn wrapper function at 0x{:X}", std::get<1>(*match_IsDipSwitchOn));
    spdlog::debug("found projCollab::Party::Host::HandleRequestJoin at 0x{:X}", std::get<1>(*match_Host_HandleRequestJoin));
    spdlog::debug("found projCollab::Party::Client::RecvStartRecruit group ID check at 0x{:X}", std::get<1>(*match_Client_RecvStartRecruit_groupIdCheck));
    spdlog::debug("found projCollab::Party::Client::RecvFinishRecruit group ID check at 0x{:X}", std::get<1>(*match_Client_RecvFinishRecruit_groupIdCheck));

    hook_DispatchMessages = safetyhook::create_inline(std::get<1>(*match_DispatchMessages), detour_DispatchMessages);
    hook_IsDipSwitchOn = safetyhook::create_inline(std::get<1>(*match_IsDipSwitchOn), detour_IsDipSwitchOn);
    hook_Host_HandleRequestJoin = safetyhook::create_inline(std::get<1>(*match_Host_HandleRequestJoin), detour_Host_HandleRequestJoin);
    hook_Client_RecvStartRecruit_groupIdCheck = safetyhook::create_mid(std::get<1>(*match_Client_RecvStartRecruit_groupIdCheck), detour_Client_RecvRecruit_skipGroupIdCheck);
    hook_Client_RecvFinishRecruit_groupIdCheck = safetyhook::create_mid(std::get<1>(*match_Client_RecvFinishRecruit_groupIdCheck), detour_Client_RecvRecruit_skipGroupIdCheck);

    if (!virtual_socket_init(nullptr, &module_info) || !gui_init(nullptr, &module_info)) {
        spdlog::error("Could not initialize subsystems");
        return -1;
    }

    spdlog::info("steamworks-c2c loaded successfully.");

    //virtual_socket_debug_init(nullptr);

    return 0;
}

void unload_mod() {
    gui_dtor(nullptr);
    //virtual_socket_debug_dtor(nullptr);
    virtual_socket_dtor(nullptr);
    hook_Client_RecvFinishRecruit_groupIdCheck.reset();
    hook_Client_RecvStartRecruit_groupIdCheck.reset();
    hook_Host_HandleRequestJoin.reset();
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
