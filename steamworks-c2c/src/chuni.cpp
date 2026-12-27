#include "chuni.h"
#include "spdlog/spdlog.h"

#include <ppp.h>

using namespace chuni;

// Find DispatchMessageA import -> follow the only usage
constexpr auto find_DispatchMessages = &ppp::any<"o[83] EC ?? 53 56 8B 35 ?? ?? ?? ?? 8D 44 24 ?? 6A"_pattern>;

// Find string "requestJoin refused because"
constexpr auto find_Host_HandleRequestJoin = &ppp::any<"o[51] 53 8B D9 8D 4C 24 ?? 51"_pattern>;

// Find boost iserializer get_instance() for projCollab::Party::StartRecruit, move up call chain into basic_istringstream
// Signature should land on JNZ instruction after CMP group IDs.
constexpr auto find_Client_RecvStartRecruit_groupIdCheck = &ppp::any<"o[75] ?? 8B 06 8D 8D"_pattern>;

// Similar to above, but projCollab::Party::FinishRecruit
constexpr auto find_Client_RecvFinishRecruit_groupIdCheck = &ppp::any<"o[75] ?? 8B 06 8D 4D ?? 51 8B CE FF 90"_pattern>;

// Search for the string "Connect failed Time Out"
constexpr auto find_Client_State_Connect_updateFunc_timeoutCheck = &ppp::any<"o[76] ?? 6A ?? 68 ?? ?? ?? ?? 8D 8E"_pattern>;

// This is usually followed by an inet_addr call. projSys::AmNetwork::GetAddress function call
// should also be close (same function even).
constexpr auto find_projSys_AmKeychip_GetBroadcastAddress = &ppp::any<"E8 r[?? ?? ?? ??] 8B C8 83 79 ?? ?? 72"_pattern>;
constexpr auto find_projSys_AmNetwork_GetAddress = &ppp::any<"E8 r[?? ?? ?? ??] 3B F0 5E 74"_pattern>;

// Found these by going up the call chain for formatting national match holepunch packets
// Find for string `"command":1` and go up call chain
constexpr auto find_GetRomVersionInfo = &ppp::any<"E8 r[?? ?? ?? ??] 8B C8 E8 ?? ?? ?? ?? 8D 4C 24 ?? 8B 00"_pattern>;
constexpr auto find_GetDataVersionInfo = &ppp::any<"E8 r[?? ?? ?? ??] 8B C8 E8 ?? ?? ?? ?? 8B 4C 24 ?? 50"_pattern>;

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

    FIND_MATCH("message queue dispatch function", find_DispatchMessages, hook_DispatchMessages_address);
    FIND_MATCH("projCollab::Party::Host::HandleRequestJoin", find_Host_HandleRequestJoin, hook_Host_HandleRequestJoin_address);
    FIND_MATCH("projCollab::Party::Client::RecvStartRecruit group ID check", find_Client_RecvStartRecruit_groupIdCheck, hook_Client_RecvStartRecruit_groupIdCheck_address);
    FIND_MATCH("projCollab::Party::Client::RecvFinishRecruit group ID check", find_Client_RecvFinishRecruit_groupIdCheck, hook_Client_RecvFinishRecruit_groupIdCheck_address);
    FIND_MATCH("projCollab::Party::Client::State_Connect_updateFunc timeout check", find_Client_State_Connect_updateFunc_timeoutCheck, hook_Client_State_Connect_updateFunc_timeoutCheck_address);
    FIND_MATCH("projSys::AmKeychip::GetBroadcastAddress", find_projSys_AmKeychip_GetBroadcastAddress, hook_projSys_AmKeychip_GetBroadcastAddress_address);
    FIND_MATCH("projSys::AmNetwork::GetAddress", find_projSys_AmNetwork_GetAddress, hook_projSys_AmNetwork_GetAddress_address);
    FIND_MATCH("GetRomVersionInfo", find_GetRomVersionInfo, GetRomVersionInfo);
    FIND_MATCH("GetDataVersionInfo", find_GetDataVersionInfo, GetDataVersionInfo);

#undef FIND_MATCH

    return true;
}
