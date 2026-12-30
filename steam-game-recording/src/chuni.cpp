#include "chuni.h"

#include <ppp.h>
#include <spdlog/spdlog.h>

constexpr auto find_UserDataManager = &ppp::any<"A1 u[?? ?? ?? ??] 8B C8 89 45 ?? E8 ?? ?? ?? ?? 3C ?? 75 ?? 8B 45"_pattern>;
constexpr auto find_UserDataManager_GetMusicKey = &ppp::any<"E8 r[?? ?? ?? ??] 0F B7 6D"_pattern>;
constexpr auto find_GetMusicDataByKey = &ppp::any<"E8 r[?? ?? ?? ??] 5F 3B B0"_pattern>;
constexpr auto find_PlayMusic_State_Load_initFunc = &ppp::any<"o[55] 8B EC 6A ?? 68 ?? ?? ?? ?? 64 A1 ?? ?? ?? ?? 50 81 EC ?? ?? ?? ?? A1 ?? ?? ?? ?? 33 C5 89 45 ?? 56 57 50 8D 45 ?? 64 A3 ?? ?? ?? ?? 89 8D ?? ?? ?? ?? 8D 89"_pattern>;
constexpr auto find_PlayMusicResultAllObject_State_2_initFunc = &ppp::any<"o[55] 8D AC 24 ?? ?? ?? ?? 81 EC ?? ?? ?? ?? 6A ?? 68 ?? ?? ?? ?? 64 A1 ?? ?? ?? ?? 50 81 EC ?? ?? ?? ?? A1 ?? ?? ?? ?? 33 C5 89 85 ?? ?? ?? ?? 53 56 57 50 8D 45 ?? 64 A3 ?? ?? ?? ?? 8B F9 89 7D ?? C7 45 ?? ?? ?? ?? ?? A1"_pattern>;
constexpr auto find_Play_State_PlayMusicResult_updateFunc = &ppp::any<"o[56] 8B F1 83 7E ?? ?? 74 ?? 8B 46 ?? 8B 40 ?? C1 E8 ?? 34 ?? 0F 84"_pattern>;
constexpr auto find_UserDataManager_Impl_playRecords_offset = &ppp::any<"8D 8B u[?? ?? ?? ??] FF 77"_pattern>;

bool chuni::init(const std::span<const char> region) {
#define FIND_MATCH(what, pattern, var) { \
    auto match = pattern(region, (uintptr_t)region.data()); \
    if (!match) { \
        spdlog::error("could not find " what); \
        return false; \
    } \
    var = (decltype(var))std::get<1>(*match); \
    spdlog::debug("found " what " at 0x{:X}", (uintptr_t)var); \
}

    FIND_MATCH("UserDataManager singleton", find_UserDataManager, addr_UserDataManager);
    FIND_MATCH("UserDataManager::GetMusicKey", find_UserDataManager_GetMusicKey, UserDataManager_GetMusicKey);
    FIND_MATCH("offset of play records in UserDataManager", find_UserDataManager_Impl_playRecords_offset, off_UserDataManager_Impl_PlayRecords);
    FIND_MATCH("GetMusicDataByKey", find_GetMusicDataByKey, GetMusicDataByKey);
    FIND_MATCH("projGame::PlayMusic::State_Load_initFunc", find_PlayMusic_State_Load_initFunc, hook_PlayMusic_State_Load_initFunc_addr);
    FIND_MATCH("projGame::PlayMusicResultAllObject::State_2_initFunc", find_PlayMusicResultAllObject_State_2_initFunc, hook_PlayMusicResultAllObject_State_2_initFunc_addr);
    FIND_MATCH("projGame::Play::State_PlayMusicResult_updateFunc", find_Play_State_PlayMusicResult_updateFunc, hook_Play_State_PlayMusicResult_updateFunc_addr);

    return true;
}
