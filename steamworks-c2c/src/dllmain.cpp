#include "spdlog/common.h"
#include <span>

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winuser.h>
#include <psapi.h>

#include <safetyhook.hpp>
#include <spdlog/spdlog.h>
#include <spdlog/cfg/env.h>
#include <spdlog/sinks/msvc_sink.h>
#include <steam/steam_api.h>

#include "chuni.h"
#include "config.h"
#include "gui.h"
#include "virtual-socket.h"
#include "virtual-socket-debug.h"

using namespace chuni;

void detour_DispatchMessages();
bool __stdcall detour_IsDipSwitchOn(unsigned int index);
int __fastcall detour_Host_HandleRequestJoin(
    projCollab::Party::Host* self,
    void* edx,
    int* result,
    void* member,
    projCollab::Party::RequestJoin* requestJoin);
void detour_Client_RecvRecruit_skipGroupIdCheck(SafetyHookContext& ctx);

static auto hook_DispatchMessages = SafetyHookInline {};
static auto hook_IsDipSwitchOn = SafetyHookInline {};
static auto hook_Host_HandleRequestJoin = SafetyHookInline {};
static auto hook_Client_RecvStartRecruit_groupIdCheck = SafetyHookMid {};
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
    config::init();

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

    const auto chusanAppRegion = std::span<char const>(
        (char*)module_info.lpBaseOfDll, module_info.SizeOfImage);
    if (!chuni::init(chusanAppRegion)) {
        return -1;
    }

    hook_DispatchMessages = safetyhook::create_inline(
        hook_DispatchMessages_address, &detour_DispatchMessages);
    hook_IsDipSwitchOn = safetyhook::create_inline(
        hook_IsDipSwitchOn_address, &detour_IsDipSwitchOn);
    hook_Host_HandleRequestJoin = safetyhook::create_inline(
        hook_Host_HandleRequestJoin_address, &detour_Host_HandleRequestJoin);
    hook_Client_RecvStartRecruit_groupIdCheck = safetyhook::create_mid(
        hook_Client_RecvStartRecruit_groupIdCheck_address,
        detour_Client_RecvRecruit_skipGroupIdCheck);
    hook_Client_RecvFinishRecruit_groupIdCheck = safetyhook::create_mid(
        hook_Client_RecvFinishRecruit_groupIdCheck_address,
        detour_Client_RecvRecruit_skipGroupIdCheck);

    if (!virtual_socket_init(nullptr, &module_info) || !gui_init(nullptr, &module_info)) {
        spdlog::error("Could not initialize subsystems");
        return -1;
    }

    if (spdlog::get_level() == spdlog::level::trace)
        virtual_socket_debug_init(nullptr);

    spdlog::info("steamworks-c2c loaded successfully");

    return 0;
}

void unload_mod() {
    virtual_socket_debug_dtor(nullptr);
    gui_dtor(nullptr);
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
