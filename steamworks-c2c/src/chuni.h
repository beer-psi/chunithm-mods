#include <cstdint>
#include <span>

#include <msvc/std/string.hpp>
#include <msvc/std/vector.hpp>
#include <earth/StateMachine.hpp>
#include <projSys/VersionInfo.hpp>
#include <projCollab/Party/Host.hpp>
#include <projCollab/Party/RequestJoin.hpp>

namespace chuni {

inline uintptr_t hook_DispatchMessages_address = {};

inline uintptr_t hook_projSys_AmKeychip_GetBroadcastAddress_address = {};
inline uintptr_t hook_projSys_AmNetwork_GetAddress_address = {};

// projCollab::Party::Host::HandleRequestJoin
inline uintptr_t hook_Host_HandleRequestJoin_address = {};
// projCollab::Party::Client::RecvStartRecruit
inline uintptr_t hook_Client_RecvStartRecruit_groupIdCheck_address = {};
// projCollab::Party::Client::RecvFinishRecruit
inline uintptr_t hook_Client_RecvFinishRecruit_groupIdCheck_address = {};

inline uintptr_t hook_Client_State_Connect_updateFunc_timeoutCheck_address = {};

inline projSys::VersionInfo* (*GetRomVersionInfo)() = nullptr;
inline projSys::VersionInfo* (*GetDataVersionInfo)() = nullptr;

bool init(const std::span<const char> region);

}; // namespace chuni
