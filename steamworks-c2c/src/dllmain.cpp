#include "spdlog/common.h"
#include "spdlog/logger.h"
#include <memory>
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
#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/msvc_sink.h>
#include <steam/steam_api.h>

#include "chuni.h"
#include "config.h"
#include "gui.h"
#include "virtual-socket.h"
#include "virtual-socket-debug.h"

using namespace chuni;

void detour_DispatchMessages();
int __fastcall detour_Host_HandleRequestJoin(
    projCollab::Party::Host* self,
    void* edx,
    int* result,
    void* member,
    projCollab::Party::RequestJoin* requestJoin);
void detour_Client_RecvRecruit_skipGroupIdCheck(SafetyHookContext& ctx);

static auto hook_DispatchMessages = SafetyHookInline {};
static auto hook_Host_HandleRequestJoin = SafetyHookInline {};
static auto hook_Client_RecvStartRecruit_groupIdCheck = SafetyHookMid {};
static auto hook_Client_RecvFinishRecruit_groupIdCheck = SafetyHookMid {};
static auto hook_Client_State_Connect_updateFunc_timeoutCheck = SafetyHookMid {};

void detour_DispatchMessages() {
    SteamAPI_RunCallbacks();
    virtual_socket_run_callbacks();
    hook_DispatchMessages.call();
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

void detour_Client_State_Connect_updateFunc_timeoutCheck(SafetyHookContext& ctx) {
    // cmp   EAX, 0x3c            ; EAX: number of frames since last state change
    // jbe   ...                  ; where we're at
    // ...                        ; code for timeout
    int32_t connect_timeout_frames = config::connect_timeout * 60;

    if (ctx.eax < connect_timeout_frames) {
        ctx.eflags |= (1 << 0); // CF = 1
    } else if (ctx.eax == connect_timeout_frames) {
        ctx.eflags |= (1 << 6); // ZF = 1
    }
}

DWORD WINAPI load_mod(HINSTANCE hinstDLL, void* thread_handle) {
    if (thread_handle != nullptr && thread_handle != INVALID_HANDLE_VALUE) {
        WaitForSingleObject(thread_handle, 1000);
        CloseHandle(thread_handle);
    }

    config::init();

    auto msvc_sink = std::make_shared<spdlog::sinks::msvc_sink_mt>(false);
    auto logger = std::make_shared<spdlog::logger>("steamworks-c2c", msvc_sink);

    if (config::logfile.size() > 0) {
        logger->sinks().push_back(
            std::move(
                std::make_shared<spdlog::sinks::basic_file_sink_mt>(config::logfile, true)));
    }

    logger->set_pattern("%Y-%m-%d %H:%M:%S %-5l [%n] %v");

    spdlog::set_default_logger(logger);

#ifdef NDEBUG
    // SPDLOG_LEVEL=steamworks-c2c=debug
    spdlog::cfg::load_env_levels();
#else
    spdlog::set_level(spdlog::level::trace);
#endif

    spdlog::info("steamworks-c2c v{} ({}, {}) loaded at 0x{:08X}",
        META_PROJECT_VERSION, __DATE__, __TIME__, (uintptr_t)hinstDLL);

    MODULEINFO module_info;
    if (!GetModuleInformation(GetCurrentProcess(), GetModuleHandleA(nullptr), &module_info, sizeof(MODULEINFO))) {
        spdlog::error("Could not get process module information: 0x{:X}", GetLastError());
        return -1;
    }

    if (spdlog::get_level() <= spdlog::level::debug) {
        uint32_t time_date_stamp = 0;
        uint32_t address_of_entry_point = 0;
        PIMAGE_DOS_HEADER dos = (PIMAGE_DOS_HEADER)module_info.lpBaseOfDll;
        if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
            PIMAGE_NT_HEADERS nt = (PIMAGE_NT_HEADERS)((uintptr_t)module_info.lpBaseOfDll + dos->e_lfanew);

            if (nt->Signature == IMAGE_NT_SIGNATURE) {
                time_date_stamp = nt->FileHeader.TimeDateStamp;
                address_of_entry_point = nt->OptionalHeader.AddressOfEntryPoint;
            } else {
                spdlog::warn("Game executable has invalid NT headers?");
            }
        } else {
            spdlog::warn("Game executable has invalid DOS header?");
        }

        spdlog::debug("Initializing addresses for TimeDateStamp=0x{:08X} AddressOfEntryPoint=0x{:08X}",
            time_date_stamp, address_of_entry_point);
    }

    const auto chusanAppRegion = std::span<char const>(
        (char*)module_info.lpBaseOfDll, module_info.SizeOfImage);
    if (!chuni::init(chusanAppRegion)) {
        return -1;
    }

    // TODO: Should not fail if there is another mod that started SteamAPI before us
    SteamErrMsg steamErrMsg;
    if (SteamAPI_InitEx(&steamErrMsg) != k_ESteamAPIInitResult_OK) {
        spdlog::error("Failed to initialize Steam API: {}", steamErrMsg);
        return -1;
    }

    hook_DispatchMessages = safetyhook::create_inline(
        hook_DispatchMessages_address, &detour_DispatchMessages);
    hook_Host_HandleRequestJoin = safetyhook::create_inline(
        hook_Host_HandleRequestJoin_address, &detour_Host_HandleRequestJoin);
    hook_Client_RecvStartRecruit_groupIdCheck = safetyhook::create_mid(
        hook_Client_RecvStartRecruit_groupIdCheck_address,
        detour_Client_RecvRecruit_skipGroupIdCheck);
    hook_Client_RecvFinishRecruit_groupIdCheck = safetyhook::create_mid(
        hook_Client_RecvFinishRecruit_groupIdCheck_address,
        detour_Client_RecvRecruit_skipGroupIdCheck);
    hook_Client_State_Connect_updateFunc_timeoutCheck = safetyhook::create_mid(
        hook_Client_State_Connect_updateFunc_timeoutCheck_address,
        detour_Client_State_Connect_updateFunc_timeoutCheck);

    spdlog::debug("enabling hooks");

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
    hook_Client_State_Connect_updateFunc_timeoutCheck.reset();
    hook_Client_RecvFinishRecruit_groupIdCheck.reset();
    hook_Client_RecvStartRecruit_groupIdCheck.reset();
    hook_Host_HandleRequestJoin.reset();
    hook_DispatchMessages.reset();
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

    HANDLE current_thread = nullptr;
    BOOL result = DuplicateHandle(
        GetCurrentProcess(), GetCurrentThread(),
        GetCurrentProcess(), &current_thread,
        SYNCHRONIZE, FALSE, 0);

    if (result) {
        std::thread t(load_mod, hinstDLL, current_thread);
        t.detach();
    } else {
        load_mod(hinstDLL, nullptr);
    }

    return TRUE;
}
