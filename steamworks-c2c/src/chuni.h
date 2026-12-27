#include <cstdint>
#include <span>

namespace msvc {
namespace std {
    struct string {
        union {
            char data[16];
            char* ptr;
        } data;
        uint32_t length;
        uint32_t capacity;
    };

    template <typename T>
    struct vector {
        T* first;
        T* last;
        T* end;
    };
}; // namespace std
}; // namespace msvc

namespace chuni {
namespace earth {
    struct StateMachineBase_data {
        uint8_t _padding[0x50];
    };

    struct StateMachine_data {
        uint8_t _padding[0x20];
    };
}; // namespace earth

namespace projSys {
    struct VersionInfo {
        char Name[64];
        uint8_t VerMajor;
        uint8_t VerMinor;
        uint8_t VerRelease;
        // some other nonsense after this i don't particularly care about
        uint8_t _padding[13];
    };
    static_assert(sizeof(VersionInfo) == 0x50);
}; // namespace projSys

namespace projCollab {
namespace Party {
    struct Member {
        // TODO
    };

    struct UserInfo {
        uint8_t _padding[0x50];
        int32_t musicId;
        uint8_t _padding2[0x7C];
    };
    static_assert(sizeof(UserInfo) == 0xD0);

    struct RecruitInfo {
        UserInfo userInfo;
        int32_t musicId;
        int32_t groupId;
        int32_t eventModeId;
        uint8_t _padding[0x1C];
    };
    static_assert(sizeof(RecruitInfo) == 0xF8);
    static_assert(offsetof(RecruitInfo, groupId) == 0xD4);

    struct Host_data {
        uint8_t __listenSocket[0x24]; // ListenSocket
        uint8_t __broadcastSocket[0xC4]; // BroadcastSocket
        msvc::std::vector<Member> _memberList;
        RecruitInfo _recruitInfo;
        uint8_t _padding[0x1DD];
    };
    static_assert(sizeof(Host_data) == 0x3CC);

    struct Host {
        void* vftable;
        earth::StateMachineBase_data StateMachineBase_data;
        earth::StateMachine_data StateMachine_data;
        Host_data Host_data;
    };
    static_assert(sizeof(Host) == 0x440);

    struct RequestJoin {
        UserInfo userInfo;
        uint32_t groupId;
        uint32_t eventModeId;
    };
    static_assert(sizeof(RequestJoin) == 0xD8);
}; // namespace Party
}; // namespace projCollab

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
