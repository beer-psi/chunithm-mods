#include "steam/isteamtimeline.h"
#include <chrono>
#include <format>
#include <memory>
#include <span>
#include <string>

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

#include "msvc/std/list.hpp"
#include "earth/StateMachineBase.hpp"
#include "projData/MusicData.hpp"
#include "projData/UserPlaylog.hpp"

#include "chuni.h"

using namespace chuni;
using namespace std::chrono_literals;

using clock_type = std::chrono::system_clock;

static std::string format_difficulty(projData::MusicData* music, uint8_t difficulty) {
    switch (difficulty) {
    case 0:
        return "BASIC";
    case 1:
        return "ADVANCED";
    case 2:
        return "EXPERT";
    case 3:
        return "MASTER";
    case 4:
        return "ULTIMA";
    case 5: {
        std::string base = music->worldsEndTagName.str.data();

        for (int i = 0; i < music->starDifType / 2 + 1; i++) {
            base += "☆";
        }

        return base;
    }
    default:
        return "???";
    }
}

static std::chrono::time_point<clock_type> g_StartTime = {};
static auto hook_PlayMusic_State_Load_initFunc = SafetyHookInline {};
static auto hook_PlayMusicResultAllObject_State_2_initFunc = SafetyHookInline {};
static auto hook_Play_State_PlayMusicResult_updateFunc = SafetyHookInline {};

static void __fastcall detour_projGame_PlayMusic_State_Load_initFunc(void* self) {
    hook_PlayMusic_State_Load_initFunc.fastcall(self);

    void* key = UserDataManager_GetMusicKey(*(void**)addr_UserDataManager);
    projData::MusicData* music = GetMusicDataByKey(key);

    if (music->name.id == -1) {
        return;
    }

    uint8_t difficulty = *(uint8_t*)((uintptr_t)key + 4);
    std::string const description = std::format("{} [{}]",
        music->name.str.data(), format_difficulty(music, difficulty));

    SteamTimeline()->SetTimelineGameMode(k_ETimelineGameMode_Playing);
    SteamTimeline()->SetTimelineTooltip(description.data(), 0.0f);

    SteamTimeline()->StartGamePhase();
    SteamTimeline()->SetGamePhaseAttribute("title", music->name.str.data(), 1);
    SteamTimeline()->SetGamePhaseAttribute("difficulty", format_difficulty(music, difficulty).data(), 0);
    SteamTimeline()->AddGamePhaseTag(description.data(), "steam_combat", "search_tag", 0);

    g_StartTime = clock_type::now();
}

static void __fastcall detour_PlayMusicResultAllObject_State_2_initFunc(void* self) {
    hook_PlayMusicResultAllObject_State_2_initFunc.fastcall(self);

    void* udm = *(void**)addr_UserDataManager;
    void* udm_impl = *(void**)((uintptr_t)udm + 4);
    auto playlogs = (msvc::std::list<projData::UserPlaylog>*)((uintptr_t)udm_impl + off_UserDataManager_Impl_PlayRecords);
    projData::UserPlaylog* playlog = &playlogs->head->previous->value;

    void* key = UserDataManager_GetMusicKey(udm);
    projData::MusicData* music = GetMusicDataByKey(key);

    if (music->name.id == -1) {
        return;
    }

    uint8_t difficulty = *(uint8_t*)((uintptr_t)key + 4);

    const char* icon = "steam_checkmark";

    if (!playlog->isClear) {
        icon = "steam_x";
    } else if (playlog->isNewRecord) {
        icon = "steam_achievement";
    }

    std::string const title = std::format("{}", playlog->score);
    std::string const description = std::format("{} [{}]",
        music->name.str.data(), format_difficulty(music, difficulty));
    float const duration = std::chrono::duration_cast<std::chrono::duration<float>>
            (clock_type::now() - g_StartTime).count();

    SteamTimeline()->SetTimelineGameMode(k_ETimelineGameMode_Staging);
    SteamTimeline()->AddRangeTimelineEvent(
        title.data(), description.data(), icon, k_unMaxTimelinePriority,
        -duration, duration + 15.0f, k_ETimelineEventClipPriority_Standard);
}

static void __fastcall detour_Play_State_PlayMusicResult_updateFunc(void* self) {
    hook_Play_State_PlayMusicResult_updateFunc.fastcall(self);

    earth::StateMachineBase* sm = (earth::StateMachineBase*)self;

    if (sm->NextState > -1) {
        SteamTimeline()->SetTimelineGameMode(k_ETimelineGameMode_Menus);
        SteamTimeline()->EndGamePhase();
    }
}

DWORD WINAPI load_mod(HINSTANCE hinstDLL, void* thread_handle) {
    if (thread_handle != nullptr && thread_handle != INVALID_HANDLE_VALUE) {
        WaitForSingleObject(thread_handle, 1000);
        CloseHandle(thread_handle);
    }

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

    spdlog::debug("enabling hooks");

    hook_PlayMusic_State_Load_initFunc = safetyhook::create_inline(
        hook_PlayMusic_State_Load_initFunc_addr, &detour_projGame_PlayMusic_State_Load_initFunc);
    hook_PlayMusicResultAllObject_State_2_initFunc = safetyhook::create_inline(
        hook_PlayMusicResultAllObject_State_2_initFunc_addr, &detour_PlayMusicResultAllObject_State_2_initFunc);
    hook_Play_State_PlayMusicResult_updateFunc = safetyhook::create_inline(
        hook_Play_State_PlayMusicResult_updateFunc_addr, &detour_Play_State_PlayMusicResult_updateFunc);

    spdlog::info("steam-game-recording loaded successfully");

    return 0;
}

void unload_mod() {
    hook_Play_State_PlayMusicResult_updateFunc.reset();
    hook_PlayMusicResultAllObject_State_2_initFunc.reset();
    hook_PlayMusic_State_Load_initFunc.reset();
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

    auto msvc_sink = std::make_shared<spdlog::sinks::msvc_sink_mt>(false);
    auto logger = std::make_shared<spdlog::logger>("steam-game-recording", msvc_sink);

    logger->set_pattern("%Y-%m-%d %H:%M:%S %-5l [%n] %v");

    spdlog::set_default_logger(logger);

#ifdef NDEBUG
    // SPDLOG_LEVEL=steamworks-c2c=debug
    spdlog::cfg::load_env_levels();
#else
    spdlog::set_level(spdlog::level::trace);
#endif

    spdlog::info("steam-game-recording v{} ({}, {}) loaded at 0x{:08X}",
        META_PROJECT_VERSION, __DATE__, __TIME__, (uintptr_t)hinstDLL);

    spdlog::debug("initializing steam");

    SteamErrMsg steamErrMsg;
    if (SteamAPI_InitEx(&steamErrMsg) != k_ESteamAPIInitResult_OK) {
        spdlog::error("Failed to initialize Steam API: {}", steamErrMsg);
        return TRUE;
    }

    SteamTimeline()->SetTimelineGameMode(k_ETimelineGameMode_Menus);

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
