/**
 * Socket virtualization over Steamworks networking.
 *
 * CHUNITHM cabinet-to-cabinet play runs over TCP and UDP ports 50200.
 *
 * The flow for host and clients are roughly as follows:
 *
 * Host:
 * - Creates a TCP server on 0.0.0.0:50200
 * - Broadcasts to UDP 192.168.139.255:50200 once every second to notify other cabinets
 * about C2C (including itself!)
 * - Start accepting connections from clients
 *   - For each client, identify using getpeername + getsockname, start communicating
 *
 * Client:
 * - Receives the UDP broadcast and connect to the server advertised
 * - Use getpeername + getsockname to identify itself and peer, start communicating
 *
 * The host itself acts as a client, connecting over loopback address 127.0.0.1.
 * Sockets created by both host and client are bound to their IP address provided
 * by AmKeychip, or to 0.0.0.0. This is taken advantage of to easily identify sockets
 * to virtualize.
 */
#include "virtual-socket.h"
#include "steam/isteammatchmaking.h"

#include <algorithm>
#include <cassert>
#include <deque>
#include <unordered_map>

#include <winsock2.h>
#undef min
#undef max

#include <ppp.h>
#include <safetyhook.hpp>
#include <spdlog/spdlog.h>
#include <steam/steam_api.h>

#include "game.h"
#include "iat-hook.h"

static constexpr uint16_t C2C_PORT = 50200;
static constexpr uint32_t BROADCAST_IP = (192u << 24) | (168u << 16) | (139u << 8) | 255u;
static constexpr uint32_t LOOPBACK_IP = (127u << 24) | 1;

struct VirtualMessage {
    std::vector<char> data;
    uint32_t src_ip = 0;
};

struct VirtualSocket {
    enum class Kind { Invalid, Udp, Tcp, Listen };
    enum class TcpState { Invalid, Idle, Connecting, Connected, Closed, Failed };

    Kind kind = Kind::Invalid;

    // recorded bind address (Udp/Listen) or connect target (Tcp)
    sockaddr_in addr {};

    HSteamNetConnection conn = k_HSteamNetConnection_Invalid;
    HSteamListenSocket listen = k_HSteamListenSocket_Invalid;
    CSteamID peer;
    uint32_t peer_ip = 0;
    TcpState state = TcpState::Invalid;
    std::deque<VirtualMessage> rx;

    // accepted, waiting for accept()
    std::deque<std::pair<HSteamNetConnection, CSteamID>> pending;
};

class SteamCallbacks {
private:
    STEAM_CALLBACK(SteamCallbacks, OnLobbyEnter, LobbyEnter_t);
    STEAM_CALLBACK(SteamCallbacks, OnLobbyChatUpdate, LobbyChatUpdate_t);
    STEAM_CALLBACK(SteamCallbacks, OnLobbyChatMessage, LobbyChatMsg_t);
    STEAM_CALLBACK(SteamCallbacks, OnNetConnectionStatusChanged, SteamNetConnectionStatusChangedCallback_t);
};

static SteamCallbacks* g_SteamCallbacks = nullptr;
static std::unordered_map<SOCKET, VirtualSocket> g_VirtualSockets;
static std::deque<VirtualMessage> g_UdpRecvMessages;

// SteamID -> 192.168.139.x subnet IP
static std::vector<std::pair<CSteamID, uint32_t>> g_Peers;
static uint32_t g_SelfVirtualIP = 0;
static CSteamID g_LobbyID;
static bool g_LobbyJoinable = false;

static bool g_AnyTcpConnectionsActive = false;

static uint32_t virtual_ip_from_steam_id(CSteamID id);
static CSteamID steam_id_from_virtual_ip(uint32_t ip);
static uint32_t virtual_ip_from_index(uint32_t i);
static bool is_virtual_socket_read_ready(const VirtualSocket& v);
static VirtualSocket* find_virtual_socket_by_connection(HSteamNetConnection connection);
static VirtualSocket* find_virtual_socket_by_listen(HSteamListenSocket connection);
static VirtualSocket* find_virtual_socket_by_peer(CSteamID peerID);

// This is usually followed by an inet_addr call. projSys::AmNetwork::GetAddress function call
// should also be close (same function even).
static const auto find_projSys_AmKeychip_GetBroadcastAddress = &ppp::any<"E8 r[?? ?? ?? ??] 8B C8 83 79 ?? ?? 72"_pattern>;
static msvc::std::string* __fastcall detour_projSys_AmKeychip_GetBroadcastAddress(void* self);
static SafetyHookInline hook_projSys_AmKeychip_GetBroadcastAddress = {};

static const auto find_projSys_AmNetwork_GetAddress = &ppp::any<"E8 r[?? ?? ?? ??] 3B F0 5E 74"_pattern>;
static uint32_t __fastcall detour_projSys_AmNetwork_GetAddress(void* self);
static SafetyHookInline hook_projSys_AmNetwork_GetAddress = {};

static SOCKET WSAAPI detour_socket(int af, int type, int protocol);
static int WSAAPI detour_closesocket(SOCKET s);
static int WSAAPI detour_select(int nfds, fd_set* readfds, fd_set* writefds, fd_set* exceptfds, const timeval* timeout);
static int WSAAPI detour_getpeername(SOCKET s, sockaddr* name, int* namelen);
static int WSAAPI detour_getsockname(SOCKET s, sockaddr* name, int* namelen);
static int WSAAPI detour_bind(SOCKET s, const sockaddr* name, int namelen);
static int WSAAPI detour_listen(SOCKET s, int backlog);
static int WSAAPI detour_sendto(SOCKET s, const char* buf, int len, int flags, const sockaddr* to, int tolen);
static int WSAAPI detour_recvfrom(SOCKET s, char* buf, int len, int flags, sockaddr* from, int* fromlen);
static int WSAAPI detour_connect(SOCKET s, const sockaddr* name, int namelen);
static SOCKET WSAAPI detour_accept(SOCKET s, sockaddr* addr, int* addrlen);
static int WSAAPI detour_send(SOCKET s, const char* buf, int len, int flags);
static int WSAAPI detour_recv(SOCKET s, char* buf, int len, int flags);

static SOCKET (WSAAPI *orig_socket)(int af, int type, int protocol);
static int (WSAAPI *orig_closesocket)(SOCKET s);
static int (WSAAPI *orig_select)(int nfds, fd_set* readfds, fd_set* writefds, fd_set* exceptfds, const timeval* timeout);
static int (WSAAPI *orig_getpeername)(SOCKET s, sockaddr* name, int* namelen);
static int (WSAAPI *orig_getsockname)(SOCKET s, sockaddr* name, int* namelen);
static int (WSAAPI *orig_bind)(SOCKET s, const sockaddr* name, int namelen);
static int (WSAAPI *orig_listen)(SOCKET s, int backlog);
static int (WSAAPI *orig_sendto)(SOCKET s, const char* buf, int len, int flags, const sockaddr* to, int tolen);
static int (WSAAPI *orig_recvfrom)(SOCKET s, char* buf, int len, int flags, sockaddr* from, int* fromlen);
static int (WSAAPI *orig_connect)(SOCKET s, const sockaddr* name, int namelen);
static SOCKET (WSAAPI *orig_accept)(SOCKET s, sockaddr* addr, int* addrlen);
static int (WSAAPI *orig_send)(SOCKET s, const char* buf, int len, int flags);
static int (WSAAPI *orig_recv)(SOCKET s, char* buf, int len, int flags);

#define HOOK_SYMBOL(n, ord) { .name = #n, .ordinal = ord, .patch = (void*)detour_##n, .link = (void**)&orig_##n }

static iat_hook_symbol hook_syms[] = {
    HOOK_SYMBOL(socket, 23),
    HOOK_SYMBOL(closesocket, 3),
    HOOK_SYMBOL(select, 18),
    HOOK_SYMBOL(getpeername, 5),
    HOOK_SYMBOL(getsockname, 6),
    HOOK_SYMBOL(bind, 2),
    HOOK_SYMBOL(listen, 13),
    HOOK_SYMBOL(sendto, 20),
    HOOK_SYMBOL(recvfrom, 17),
    HOOK_SYMBOL(connect, 4),
    HOOK_SYMBOL(accept, 1),
    HOOK_SYMBOL(send, 19),
    HOOK_SYMBOL(recv, 16)
};

bool virtual_socket_init(HMODULE module, MODULEINFO* modinfo) {
    SteamNetworkingUtils()->InitRelayNetworkAccess();

    // SteamNetworkingSockets bug:
    // - Steam defaults to ICE_Enable_Private
    // - This cause it to consider k_EICECandidate_Any_HostPrivate (0x200) for ICE candidates (https://github.com/ValveSoftware/GameNetworkingSockets/blob/27706bd740db333167f4c6b7f7bf7723479f8aaa/src/steamnetworkingsockets/clientlib/steamnetworkingsockets_p2p_ice.cpp#L113-L115)
    // - This overlaps with k_EICECandidate_Any_IPv6 (0xff00), depite there being no private IPv6 address types
    //
    // When both clients have IPv6, game then crash with:
    //
    //      Assertion Failed: We gathered candidate type 0x400, but 0x202 is allowed.
    //
    // The workaround is to either disable ICE or enable ICE on all address types.
    int ice_enable = k_nSteamNetworkingConfig_P2P_Transport_ICE_Enable_All;
    SteamNetworkingUtils()->SetConfigValue(
        k_ESteamNetworkingConfig_P2P_Transport_ICE_Enable,
        k_ESteamNetworkingConfig_Global,
        0,
        k_ESteamNetworkingConfig_Int32, &ice_enable
    );

    g_SteamCallbacks = new SteamCallbacks();

    virtual_socket_update_members();

    iat_hook_table_apply(
        module,
        "ws2_32.dll",
        std::span(hook_syms, sizeof(hook_syms) / sizeof(iat_hook_symbol)),
        IatApplyModeApply);

    const auto module_span = std::span<char const>((char*)modinfo->lpBaseOfDll, modinfo->SizeOfImage);
    auto match_projSys_AmKeychip_GetBroadcastAddress = find_projSys_AmKeychip_GetBroadcastAddress(module_span, (uintptr_t)modinfo->lpBaseOfDll);
    auto match_projSys_AmNetwork_GetAddress = find_projSys_AmNetwork_GetAddress(module_span, (uintptr_t)modinfo->lpBaseOfDll);

    if (!match_projSys_AmKeychip_GetBroadcastAddress || !match_projSys_AmNetwork_GetAddress) {
        return false;
    }

    hook_projSys_AmKeychip_GetBroadcastAddress =
        safetyhook::create_inline(std::get<1>(*match_projSys_AmKeychip_GetBroadcastAddress), detour_projSys_AmKeychip_GetBroadcastAddress);
    hook_projSys_AmNetwork_GetAddress =
        safetyhook::create_inline(std::get<1>(*match_projSys_AmNetwork_GetAddress), detour_projSys_AmNetwork_GetAddress);

    return true;
}

void virtual_socket_dtor(HMODULE module) {
    if (g_SteamCallbacks != nullptr) {
        delete g_SteamCallbacks;
        g_SteamCallbacks = nullptr;
    }

    hook_projSys_AmNetwork_GetAddress.reset();
    hook_projSys_AmKeychip_GetBroadcastAddress.reset();

    iat_hook_table_apply(
        module,
        "ws2_32.dll",
        std::span(hook_syms, sizeof(hook_syms) / sizeof(iat_hook_symbol)),
        IatApplyModeRevert);
}

void virtual_socket_update_members() {
    g_Peers.clear();
    g_SelfVirtualIP = 0;

    if (!g_LobbyID.IsValid()) {
        g_SelfVirtualIP = virtual_ip_from_index(0);
        g_Peers.emplace_back(SteamUser()->GetSteamID(), LOOPBACK_IP);
        return;
    }

    ISteamMatchmaking* smm = SteamMatchmaking();
    int n = smm->GetNumLobbyMembers(g_LobbyID);

    for (int i = 0; i < n; i++) {
        CSteamID m = smm->GetLobbyMemberByIndex(g_LobbyID, i);

        g_Peers.emplace_back(m, virtual_ip_from_index(i));

        if (m == SteamUser()->GetSteamID()) {
            g_SelfVirtualIP = virtual_ip_from_index(i);
        }
    }
}

void virtual_socket_run_callbacks() {
    ISteamNetworkingMessages* snm = SteamNetworkingMessages();
    ISteamNetworkingSockets* sns = SteamNetworkingSockets();
    SteamNetworkingMessage_t* messages[32];

    // UDP messages
    for (int i = 0; i < 16; i++) {
        int received = snm->ReceiveMessagesOnChannel(0, messages, _countof(messages));

        if (received <= 0) {
            break;
        }

        for (int j = 0; j < received; j++) {
            SteamNetworkingMessage_t* m = messages[j];
            uint32_t ip;

            // UDP messages are used to broadcast C2C advertise packets to other players.
            // This also include ourselves, and the broadcast packet will always shown as received
            // from our LAN IP address, not loopback
            if (m->m_identityPeer.GetSteamID() == SteamUser()->GetSteamID()) {
                ip = g_SelfVirtualIP;
            } else {
                ip = virtual_ip_from_steam_id(m->m_identityPeer.GetSteamID());
            }

            if (ip != 0) {
                VirtualMessage v;
                v.data.assign((const char*)m->m_pData, (const char*)m->m_pData + m->m_cbSize);
                v.src_ip = ip;

                g_UdpRecvMessages.push_back(std::move(v));

                if (g_UdpRecvMessages.size() > 8) {
                    g_UdpRecvMessages.pop_front();
                }
            }

            m->Release();
        }
    }

    // TCP messages
    for (auto& [s, v] : g_VirtualSockets) {
        if (v.kind != VirtualSocket::Kind::Tcp || v.conn == k_HSteamNetConnection_Invalid) {
            continue;
        }

        int received = sns->ReceiveMessagesOnConnection(v.conn, messages, _countof(messages));

        if (received <= 0) {
            continue;
        }

        for (int i = 0; i < received; i++) {
            SteamNetworkingMessage_t* m = messages[i];

            VirtualMessage vm;
            vm.data.assign((const char*)m->m_pData, (const char*)m->m_pData + m->m_cbSize);

            v.rx.push_back(std::move(vm));

            m->Release();
        }
    }
}

CSteamID virtual_socket_get_lobby_id() {
    return g_LobbyID;
}

bool virtual_socket_is_lobby_joinable() {
    return g_LobbyJoinable;
}

void virtual_socket_set_lobby_joinable(bool joinable) {
    g_LobbyJoinable = joinable;

    if (!g_LobbyID.IsValid()) {
        return;
    }

    ISteamMatchmaking* smm = SteamMatchmaking();
    CSteamID host = smm->GetLobbyOwner(g_LobbyID);

    if (host != SteamUser()->GetSteamID()) {
        return;
    }

    smm->SetLobbyJoinable(g_LobbyID, joinable);
}

void virtual_socket_leave_lobby() {
    g_LobbyID.Clear();
}

bool virtual_socket_is_tcp_active() {
    return g_AnyTcpConnectionsActive;
}

void SteamCallbacks::OnLobbyEnter(LobbyEnter_t *pParam) {
    if (pParam->m_EChatRoomEnterResponse != k_EChatRoomEnterResponseSuccess) {
        // todo logging
        return;
    }

    g_LobbyID.SetFromUint64(pParam->m_ulSteamIDLobby);
    virtual_socket_update_members();
}

void SteamCallbacks::OnLobbyChatUpdate(LobbyChatUpdate_t *pParam) {
    virtual_socket_update_members();
}

void SteamCallbacks::OnLobbyChatMessage(LobbyChatMsg_t *pParam) {
    CSteamID srcLobbyID;
    srcLobbyID.SetFromUint64(pParam->m_ulSteamIDLobby);

    if (srcLobbyID != g_LobbyID) {
        spdlog::warn("Received lobby chat message meant for another lobby (current: {}, message: {})",
            g_LobbyID.ConvertToUint64(), srcLobbyID.ConvertToUint64());
        return;
    }

    CSteamID srcUser;
    srcUser.SetFromUint64(pParam->m_ulSteamIDUser);

    CSteamID currentUser = SteamUser()->GetSteamID();

    // UDP messages are used to broadcast C2C advertise packets to other players.
    // This also include ourselves, and the broadcast packet will always shown as received
    // from our LAN IP address, not loopback
    uint32_t ip;
    if (srcUser == currentUser) {
        ip = g_SelfVirtualIP;
    } else {
        ip = virtual_ip_from_steam_id(srcUser);
    }

    if (ip == 0) {
        spdlog::warn("Received lobby chat message from unknown user {}", srcUser.ConvertToUint64());
        return;
    }

    VirtualMessage v;
    v.data.resize(4096, 0);
    v.src_ip = ip;

    ISteamMatchmaking* smm = SteamMatchmaking();
    int n = smm->GetLobbyChatEntry(srcLobbyID, pParam->m_iChatID, nullptr, v.data.data(), v.data.size(), nullptr);

    v.data.resize(n);
    g_UdpRecvMessages.push_back(std::move(v));

    if (g_UdpRecvMessages.size() > 8) {
        g_UdpRecvMessages.pop_front();
    }
}

void SteamCallbacks::OnNetConnectionStatusChanged(SteamNetConnectionStatusChangedCallback_t *pParam) {
    spdlog::debug("SteamCallbacks::OnNetConnectionStatusChanged handle={} old={} new={}",
        pParam->m_hConn, (int)pParam->m_eOldState, (int)pParam->m_info.m_eState);

    ISteamNetworkingSockets* sns = SteamNetworkingSockets();

    switch (pParam->m_info.m_eState) {
    case k_ESteamNetworkingConnectionState_Connecting: {
        HSteamListenSocket listenSocket = pParam->m_info.m_hListenSocket;

        if (listenSocket != k_HSteamListenSocket_Invalid) {
            VirtualSocket* s = find_virtual_socket_by_listen(listenSocket);

            if (s == nullptr) {
                // error here
                return;
            }

            EResult acceptResult = sns->AcceptConnection(pParam->m_hConn);

            if (acceptResult != k_EResultOK) {
                spdlog::error("Failed to accept connection from user {}: {}",
                    pParam->m_info.m_identityRemote.GetSteamID64(),
                    (int)acceptResult);
                sns->CloseConnection(pParam->m_hConn, 0, "accept rejected", false);
                return;
            }

            spdlog::debug("Enqueueing connection to listen socket");
            s->pending.emplace_back(pParam->m_hConn, pParam->m_info.m_identityRemote.GetSteamID());
            return;
        }

        // not a listen socket
        VirtualSocket* s = find_virtual_socket_by_connection(pParam->m_hConn);

        if (s == nullptr) {
            s = find_virtual_socket_by_peer(pParam->m_info.m_identityRemote.GetSteamID());

            if (s != nullptr) {
                s->conn = pParam->m_hConn;
            }
        }

        if (s == nullptr) {
            spdlog::error("Dropping connection {} from {} because the associated virtual socket could not be found.",
                pParam->m_hConn, pParam->m_info.m_identityRemote.GetSteamID64());
            sns->CloseConnection(pParam->m_hConn, 0, "no listener", false);
        }

        break;
    }
    case k_ESteamNetworkingConnectionState_Connected: {
        VirtualSocket* s = find_virtual_socket_by_connection(pParam->m_hConn);

        if (s != nullptr) {
            s->state = VirtualSocket::TcpState::Connected;
        }

        break;
    }
    case k_ESteamNetworkingConnectionState_ClosedByPeer:
    case k_ESteamNetworkingConnectionState_ProblemDetectedLocally: {
        spdlog::debug("Connection {} closed: reason={} debug={}",
            pParam->m_hConn, (int)pParam->m_info.m_eEndReason, pParam->m_info.m_szEndDebug);

        VirtualSocket* s = find_virtual_socket_by_connection(pParam->m_hConn);

        if (s != nullptr) {
            s->state = s->state == VirtualSocket::TcpState::Connecting
                ? VirtualSocket::TcpState::Failed
                : VirtualSocket::TcpState::Closed;
        }

        for (auto& [_, lsock] : g_VirtualSockets) {
            std::erase_if(lsock.pending, [&](auto& p) { return p.first == pParam->m_hConn; });
        }

        sns->CloseConnection(pParam->m_hConn, 0, nullptr, false);
        break;
    }
    default:
        break;
    }
}

static uint32_t virtual_ip_from_steam_id(CSteamID id) {
    if (id == SteamUser()->GetSteamID()) {
        return LOOPBACK_IP;
    }

    for (auto& [peerid, peerip] : g_Peers) {
        if (id == peerid) {
            return peerip;
        }
    }

    return 0;
}

static CSteamID steam_id_from_virtual_ip(uint32_t ip) {
    // the host connects to its own server over localhost
    if (ip == LOOPBACK_IP) {
        return SteamUser()->GetSteamID();
    }

    for (auto& [peerid, peerip] : g_Peers) {
        if (ip == peerip) {
            return peerid;
        }
    }

    return CSteamID();
}

static uint32_t virtual_ip_from_index(uint32_t i) {
    return (192u << 24) | (168u << 16) | (139u << 8) | (11u + i);
}

static bool is_virtual_socket_read_ready(const VirtualSocket& v) {
    switch (v.kind) {
        case VirtualSocket::Kind::Udp:
            return !g_UdpRecvMessages.empty();
        case VirtualSocket::Kind::Listen:
            return !v.pending.empty();
        case VirtualSocket::Kind::Tcp:
            return (
                (v.state == VirtualSocket::TcpState::Connected && !v.rx.empty())
                || v.state == VirtualSocket::TcpState::Closed
            );
        default:
            return false;
    }
}

static VirtualSocket* find_virtual_socket_by_connection(HSteamNetConnection connection) {
    for (auto& [s, v] : g_VirtualSockets) {
        if (v.kind == VirtualSocket::Kind::Tcp && v.conn == connection) {
            return &v;
        }
    }
    return nullptr;
}

static VirtualSocket* find_virtual_socket_by_listen(HSteamListenSocket connection) {
    for (auto& [s, v] : g_VirtualSockets) {
        if (v.kind == VirtualSocket::Kind::Listen && v.listen == connection) {
            return &v;
        }
    }

    return nullptr;
}

static VirtualSocket* find_virtual_socket_by_peer(CSteamID peerID) {
    for (auto& [s, v] : g_VirtualSockets) {
        if (v.kind == VirtualSocket::Kind::Tcp && v.peer == peerID) {
            return &v;
        }
    }
    return nullptr;
}

static msvc::std::string g_BroadcastAddress = {
    .data = { .data = "192.168.139.255" },
    .length = 15,
    .capacity = 15,
};

static msvc::std::string* __fastcall detour_projSys_AmKeychip_GetBroadcastAddress(void* self) {
    return &g_BroadcastAddress;
}

static uint32_t __fastcall detour_projSys_AmNetwork_GetAddress(void* self) {
    if (g_SelfVirtualIP == 0) {
        return htonl(virtual_ip_from_index(0));
    }

    return htonl(g_SelfVirtualIP);
}

static SOCKET WSAAPI detour_socket(int af, int type, int protocol) {
    SOCKET s = orig_socket(af, type, protocol);

    if (s == INVALID_SOCKET
        || (type != SOCK_STREAM && type != SOCK_DGRAM)) {
        return s;
    }

    VirtualSocket v;

    if (type == SOCK_STREAM) {
        v.kind = VirtualSocket::Kind::Tcp;
        v.state = VirtualSocket::TcpState::Idle;
    } else if (type == SOCK_DGRAM) {
        v.kind = VirtualSocket::Kind::Udp;
    } else {
        // unhandled socket type, should have been filtered out above
        assert(false);
    }

    g_VirtualSockets[s] = std::move(v);

    WSASetLastError(0);
    return s;
}

static int WSAAPI detour_closesocket(SOCKET s) {
    auto it = g_VirtualSockets.find(s);

    if (it == g_VirtualSockets.end()) {
        return orig_closesocket(s);
    }

    ISteamNetworkingSockets* sns = SteamNetworkingSockets();
    VirtualSocket& v = it->second;

    if (v.kind == VirtualSocket::Kind::Listen) {
        for (auto& [conn, _]: v.pending) {
            sns->CloseConnection(conn, 0, "listener closed", false);
        }

        if (v.listen != k_HSteamListenSocket_Invalid) {
            sns->CloseListenSocket(v.listen);
        }
    } else if (v.kind == VirtualSocket::Kind::Tcp && v.conn != k_HSteamNetConnection_Invalid) {
        sns->CloseConnection(v.conn, 0, "closed", false);
    }

    g_VirtualSockets.erase(it);
    g_AnyTcpConnectionsActive = std::find_if(g_VirtualSockets.begin(), g_VirtualSockets.end(), [](auto& v) {
        return v.second.kind == VirtualSocket::Kind::Tcp;
    }) != g_VirtualSockets.end();

    return orig_closesocket(s);
}

static int WSAAPI detour_select(int nfds, fd_set* readfds, fd_set* writefds, fd_set* exceptfds, const timeval* timeout) {
    fd_set ready_virtual_readfds;
    fd_set ready_virtual_writefds;
    fd_set real_readfds;
    fd_set real_writefds;

    FD_ZERO(&ready_virtual_readfds);
    FD_ZERO(&ready_virtual_writefds);
    FD_ZERO(&real_readfds);
    FD_ZERO(&real_writefds);

    if (readfds != nullptr) {
        for (int i = 0; i < readfds->fd_count; i++) {
            SOCKET s = readfds->fd_array[i];
            auto it = g_VirtualSockets.find(s);

            if (it == g_VirtualSockets.end()) {
                FD_SET(s, &real_readfds);
            } else if (is_virtual_socket_read_ready(it->second)) {
                FD_SET(s, &ready_virtual_readfds);
            }
        }
    }

    if (writefds != nullptr) {
        for (int i = 0; i < writefds->fd_count; i++) {
            SOCKET s = writefds->fd_array[i];
            auto it = g_VirtualSockets.find(s);

            if (it == g_VirtualSockets.end()) {
                FD_SET(s, &real_writefds);
                continue;
            }

            if (it->second.conn != k_HSteamNetConnection_Invalid) {
                SteamNetConnectionInfo_t info;

                // When the connection is in this state, k_EResultIgnored is returned
                // when trying to send messages to this socket.
                // https://github.com/ValveSoftware/GameNetworkingSockets/blob/27706bd740db333167f4c6b7f7bf7723479f8aaa/src/steamnetworkingsockets/clientlib/steamnetworkingsockets_connections.cpp#L2019
                if (
                    SteamNetworkingSockets()->GetConnectionInfo(it->second.conn, &info)
                    && info.m_eState != k_ESteamNetworkingConnectionState_FindingRoute
                ) {
                    FD_SET(s, &ready_virtual_writefds);
                }
            } else {
                // Assume all other virtual sockets are writable immediately.
                FD_SET(s, &ready_virtual_writefds);
            }
        }
    }

    // HACK: exceptfds are not used by the game, so we're not gonna bother with virtualization

    if (real_readfds.fd_count == 0 && real_writefds.fd_count == 0 && exceptfds == nullptr) {
        // Nothing to call orig_select with, so we're just going to return our virtualized sockets (if any)

        if (readfds != nullptr) {
            FD_ZERO(readfds);

            for (int i = 0; i < ready_virtual_readfds.fd_count; i++) {
                FD_SET(ready_virtual_readfds.fd_array[i], readfds);
            }
        }

        if (writefds != nullptr) {
            FD_ZERO(writefds);

            for (int i = 0; i < ready_virtual_writefds.fd_count; i++) {
                FD_SET(ready_virtual_writefds.fd_array[i], writefds);
            }
        }

        WSASetLastError(0);
        return ready_virtual_readfds.fd_count + ready_virtual_writefds.fd_count;
    }

    int result = orig_select(
        nfds,
        readfds != nullptr && real_readfds.fd_count > 0 ? &real_readfds : nullptr,
        writefds != nullptr && real_writefds.fd_count > 0 ? &real_writefds : nullptr,
        exceptfds,
        timeout
    );

    if (result == SOCKET_ERROR) {
        return result;
    }

    if (readfds != nullptr) {
        FD_ZERO(readfds);

        for (int i = 0; i < real_readfds.fd_count; i++) {
            FD_SET(real_readfds.fd_array[i], readfds);
        }

        for (int i = 0; i < ready_virtual_readfds.fd_count; i++) {
            FD_SET(ready_virtual_readfds.fd_array[i], readfds);
        }
    }

    if (writefds != nullptr) {
        FD_ZERO(writefds);

        for (int i = 0; i < real_writefds.fd_count; i++) {
            FD_SET(real_writefds.fd_array[i], writefds);
        }

        for (int i = 0; i < ready_virtual_writefds.fd_count; i++) {
            FD_SET(ready_virtual_writefds.fd_array[i], writefds);
        }
    }

    return result + ready_virtual_readfds.fd_count + ready_virtual_writefds.fd_count;
}

static int WSAAPI detour_getpeername(SOCKET s, sockaddr* name, int* namelen) {
    auto it = g_VirtualSockets.find(s);

    if (it == g_VirtualSockets.end() || it->second.kind != VirtualSocket::Kind::Tcp) {
        return orig_getpeername(s, name, namelen);
    }

    if (name == nullptr || namelen == nullptr || *namelen < sizeof(sockaddr_in)) {
        return orig_getpeername(s, name, namelen);
    }

    sockaddr_in* sa = (sockaddr_in*)name;
    sa->sin_family = AF_INET;
    sa->sin_port = htons(C2C_PORT);
    sa->sin_addr.s_addr = htonl(it->second.peer_ip);
    *namelen = sizeof(sockaddr_in);

    WSASetLastError(0);
    return 0;
}

static int WSAAPI detour_getsockname(SOCKET s, sockaddr* name, int* namelen) {
    auto it = g_VirtualSockets.find(s);

    if (it == g_VirtualSockets.end()) {
        return orig_getsockname(s, name, namelen);
    }

    if (name == nullptr || namelen == nullptr || *namelen < sizeof(sockaddr_in)) {
        return orig_getsockname(s, name, namelen);
    }

    sockaddr_in* sa = (sockaddr_in*)name;
    *namelen = sizeof(sockaddr_in);

    if (it->second.kind == VirtualSocket::Kind::Tcp) {
        sa->sin_family = AF_INET;
        sa->sin_port = htons(C2C_PORT); // i don't think the game checks this anyways

        // if peer is loopback then this must also be loopback
        if (it->second.peer_ip == LOOPBACK_IP) {
            sa->sin_addr.s_addr = htonl(LOOPBACK_IP);
        } else {
            sa->sin_addr.s_addr = htonl(g_SelfVirtualIP ? g_SelfVirtualIP : virtual_ip_from_index(0));
        }
    } else {
        *sa = it->second.addr;
    }

    WSASetLastError(0);
    return 0;
}

static int WSAAPI detour_bind(SOCKET s, const sockaddr* name, int namelen) {
    if (name == nullptr || namelen < sizeof(sockaddr_in)) {
        return orig_bind(s, name, namelen);
    }

    auto it = g_VirtualSockets.find(s);

    if (it == g_VirtualSockets.end()) {
        return orig_bind(s, name, namelen);
    }

    const sockaddr_in* sa = (const sockaddr_in*)name;

    if (sa->sin_family != AF_INET || ntohs(sa->sin_port) != C2C_PORT) {
        // not a socket we want to emulate, so just skip it
        g_VirtualSockets.erase(it);
        return orig_bind(s, name, namelen);
    }

    uint32_t ip = ntohl(sa->sin_addr.s_addr);
    spdlog::debug("detour_bind: virtualizing socket binding to {}.{}.{}.{}:{}",
        (ip >> 24) & 0xFF, (ip >> 16) & 0xFF, (ip >> 8) & 0xFF, ip & 0xFF, ntohs(sa->sin_port));

    it->second.addr = *(const sockaddr_in*)name;

    WSASetLastError(0);
    return 0;
}

static int WSAAPI detour_listen(SOCKET s, int backlog) {
    auto it = g_VirtualSockets.find(s);

    if (it == g_VirtualSockets.end()) {
        return orig_listen(s, backlog);
    }

    if (it->second.kind != VirtualSocket::Kind::Tcp) {
        return orig_listen(s, backlog);
    }

    it->second.kind = VirtualSocket::Kind::Listen;
    // we assume that the host opens a single port for hosting c2c sessions
    it->second.listen = SteamNetworkingSockets()->CreateListenSocketP2P(ntohs(it->second.addr.sin_port), 0, nullptr);

    spdlog::debug("detour_listen: creating socket on steam\n");

    WSASetLastError(0);
    return 0;
}

static int WSAAPI detour_sendto(SOCKET s, const char* buf, int len, int flags, const sockaddr* to, int tolen) {
    // to == nullptr is technically legal but the game doesn't pull that
    // so we should be fine to just do this
    if (to == nullptr || tolen < sizeof(sockaddr_in)) {
        return orig_sendto(s, buf, len, flags, to, tolen);
    }

    auto it = g_VirtualSockets.find(s);

    if (it == g_VirtualSockets.end()) {
        return orig_sendto(s, buf, len, flags, to, tolen);
    }

    const sockaddr_in* sa = (const sockaddr_in*)to;

    if (sa->sin_family != AF_INET || ntohs(sa->sin_port) != C2C_PORT) {
        // not a socket we want to emulate, so just skip it
        g_VirtualSockets.erase(it);
        return orig_sendto(s, buf, len, flags, to, tolen);
    }

    uint32_t ip = ntohl(sa->sin_addr.s_addr);
    spdlog::debug("detour_sendto: virtualizing sending to {}.{}.{}.{}:{}",
        (ip >> 24) & 0xFF, (ip >> 16) & 0xFF, (ip >> 8) & 0xFF, ip & 0xFF, ntohs(sa->sin_port));

    if (ip == BROADCAST_IP) {
        if (g_LobbyID.IsValid()) {
            SteamMatchmaking()->SendLobbyChatMsg(g_LobbyID, buf, len);
        } else {
            // pretend we sent the message anyways
            VirtualMessage v;
            v.data.assign(buf, buf + len);
            v.src_ip = g_SelfVirtualIP != 0 ? g_SelfVirtualIP : virtual_ip_from_index(0);

            g_UdpRecvMessages.push_back(std::move(v));

            if (g_UdpRecvMessages.size() > 8) {
                g_UdpRecvMessages.pop_front();
            }
        }

        WSASetLastError(0);
        return len;
    }

    CSteamID id = steam_id_from_virtual_ip(ip);

    // Don't apply SteamNetworkingMessages()->SendMessageToUser on yourself, may cause crashes
    //   "We gathered candidate type 0x400, but 0x202 is allowed"
    if (ip == LOOPBACK_IP || ip == g_SelfVirtualIP || id == SteamUser()->GetSteamID()) {
        VirtualMessage v;
        v.data.assign(buf, buf + len);
        v.src_ip = ip == LOOPBACK_IP
            ? LOOPBACK_IP
            : g_SelfVirtualIP != 0
                ? g_SelfVirtualIP
                : virtual_ip_from_index(0);

        g_UdpRecvMessages.push_back(std::move(v));

        if (g_UdpRecvMessages.size() > 8) {
            g_UdpRecvMessages.pop_front();
        }

        WSASetLastError(0);
        return len;
    }

    if (!id.IsValid()) {
        spdlog::error("could not determine target for sending packets to\n");
        WSASetLastError(WSAENETUNREACH);
        return SOCKET_ERROR;
    }

    SteamNetworkingIdentity ident;
    ident.SetSteamID(id);

    // TODO: check if some messages may have failed
    SteamNetworkingMessages()->SendMessageToUser(
        ident,
        buf, len,
        k_nSteamNetworkingSend_UnreliableNoDelay,
        0);

    WSASetLastError(0);
    return len;
}

static int WSAAPI detour_recvfrom(SOCKET s, char* buf, int len, int flags, sockaddr* from, int* fromlen) {
    if (buf == nullptr || len == 0 || from == nullptr) {
        return orig_recvfrom(s, buf, len, flags, from, fromlen);
    }

    auto it = g_VirtualSockets.find(s);

    if (it == g_VirtualSockets.end()) {
        return orig_recvfrom(s, buf, len, flags, from, fromlen);
    }

    if (g_UdpRecvMessages.empty()) {
        // assume non-blocking socket
        WSASetLastError(WSAEWOULDBLOCK);
        return SOCKET_ERROR;
    }

    VirtualMessage msg = std::move(g_UdpRecvMessages.front());
    g_UdpRecvMessages.pop_front();

    sockaddr_in* sa = (sockaddr_in*)from;
    sa->sin_family = AF_INET;
    sa->sin_port = htons(C2C_PORT);
    sa->sin_addr.s_addr = htonl(msg.src_ip);
    *fromlen = sizeof(sockaddr_in);

    int n = std::min((int)msg.data.size(), len);
    memcpy(buf, msg.data.data(), n);

    if (msg.data.size() > n) {
        WSASetLastError(WSAEMSGSIZE);
    } else {
        WSASetLastError(0);
    }

    return n;
}

static int WSAAPI detour_connect(SOCKET s, const sockaddr* name, int namelen) {
    if (name == nullptr || namelen < sizeof(sockaddr_in)) {
        return orig_connect(s, name, namelen);
    }

    auto it = g_VirtualSockets.find(s);

    if (it == g_VirtualSockets.end()) {
        return orig_connect(s, name, namelen);
    }

    const sockaddr_in* sa = (const sockaddr_in*)name;
    uint32_t ip = ntohl(sa->sin_addr.s_addr);

    if (it->second.kind != VirtualSocket::Kind::Tcp
        || sa->sin_family != AF_INET
        || ntohs(sa->sin_port) != C2C_PORT
    ) {
        // not a socket we want to emulate, so just skip it
        g_VirtualSockets.erase(it);
        return orig_connect(s, name, namelen);
    }

    CSteamID id = steam_id_from_virtual_ip(ip);
    spdlog::debug("detour_connect: virtualizing socket {} (state {}) connecting to {}.{}.{}.{}:{} (steam user {})",
        (void*)s, (int)it->second.state,
        (ip >> 24) & 0xFF, (ip >> 16) & 0xFF, (ip >> 8) & 0xFF, ip & 0xFF, ntohs(sa->sin_port),
        id.ConvertToUint64());

    switch (it->second.state) {
    case VirtualSocket::TcpState::Idle: {
        if (!id.IsValid()) {
            spdlog::error("detour_connect: failed to connect to target (could not determine steam ID from IP)");
            WSASetLastError(WSAENETUNREACH);
            return SOCKET_ERROR;
        }

        g_AnyTcpConnectionsActive = true;
        virtual_socket_set_lobby_joinable(false);

        SteamNetworkingIdentity ident;
        ident.SetSteamID(id);

        it->second.addr = *sa;
        it->second.peer = id;
        it->second.peer_ip = ip;
        it->second.state = VirtualSocket::TcpState::Connecting;
        it->second.conn = SteamNetworkingSockets()->ConnectP2P(
            ident, ntohs(sa->sin_port), 0, nullptr);

        if (it->second.conn == k_HSteamNetConnection_Invalid) {
            spdlog::error("detour_connect: failed to connect to target (steam returned invalid handle)\n");
            it->second.state = VirtualSocket::TcpState::Failed;

            WSASetLastError(WSAECONNREFUSED);
            return SOCKET_ERROR;
        }

        spdlog::debug("detour_connect: steam connection handle: {}", it->second.conn);

        WSASetLastError(WSAEWOULDBLOCK);
        return SOCKET_ERROR;
    }
    case VirtualSocket::TcpState::Connecting:
        WSASetLastError(WSAEWOULDBLOCK);
        return SOCKET_ERROR;
    case VirtualSocket::TcpState::Connected:
        WSASetLastError(WSAEISCONN);
        return SOCKET_ERROR;
    case VirtualSocket::TcpState::Closed:
        WSASetLastError(WSAECONNABORTED);
        return SOCKET_ERROR;
    case VirtualSocket::TcpState::Failed:
        WSASetLastError(WSAECONNREFUSED);
        return SOCKET_ERROR;
    default:
        WSASetLastError(WSAENOTCONN);
        return SOCKET_ERROR;
    }
}

static SOCKET WSAAPI detour_accept(SOCKET s, sockaddr* addr, int* addrlen) {
    auto it = g_VirtualSockets.find(s);

    if (it == g_VirtualSockets.end()) {
        return orig_accept(s, addr, addrlen);
    }

    if (it->second.kind != VirtualSocket::Kind::Listen) {
        // what the fuck?
        spdlog::warn("detour_accept: not virtualizing a non-listen socket passed to accept()");
        g_VirtualSockets.erase(it);
        return orig_accept(s, addr, addrlen);
    }

    if (it->second.pending.empty()) {
        WSASetLastError(WSAEWOULDBLOCK);
        return INVALID_SOCKET;
    }

    auto p = it->second.pending.front();
    HSteamNetConnection connection = p.first;
    CSteamID id = p.second;
    it->second.pending.pop_front();

    spdlog::debug("detour_accept: creating virtual socket for steam connection");

    uint32_t ip = virtual_ip_from_steam_id(id);

    if (ip == 0) {
        spdlog::error("detour_accept: could not determine virtual IP for steam user");
        WSASetLastError(WSAEFAULT);
        return INVALID_SOCKET;
    }

    SOCKET sout = socket(AF_INET, SOCK_STREAM, 0);

    if (sout == INVALID_SOCKET) {
        SteamNetworkingSockets()->CloseConnection(connection, 0, "accept failed", false);
        WSASetLastError(WSAEMFILE);
        return INVALID_SOCKET;
    }

    VirtualSocket vout;
    vout.kind = VirtualSocket::Kind::Tcp;
    vout.state = VirtualSocket::TcpState::Connected;
    vout.conn = connection;
    vout.peer = id;
    vout.peer_ip = ip;
    g_VirtualSockets[sout] = std::move(vout);

    if (addr != nullptr && addrlen != nullptr && *addrlen >= sizeof(sockaddr_in)) {
        sockaddr_in* sa = (sockaddr_in*)addr;
        sa->sin_family = AF_INET;
        sa->sin_port = htons(C2C_PORT);
        sa->sin_addr.s_addr = htonl(ip);
        *addrlen = sizeof(sockaddr_in);
    }

    WSASetLastError(0);
    return sout;
}

static int WSAAPI detour_send(SOCKET s, const char* buf, int len, int flags) {
    auto it = g_VirtualSockets.find(s);

    if (it == g_VirtualSockets.end()) {
        return orig_send(s, buf, len, flags);
    }

    char msg[256];
    snprintf(msg, 256, "detour_send(%p, %p, %d, %d)\n", (void*)s, buf, len, flags);

    if (it->second.kind != VirtualSocket::Kind::Tcp) {
        // what the fuck?
        spdlog::warn("detour_send: not virtualizing non-tcp socket passed to send()");
        g_VirtualSockets.erase(it);
        return orig_send(s, buf, len, flags);
    }

    switch (it->second.state) {
    case VirtualSocket::TcpState::Connected: {
        EResult r = SteamNetworkingSockets()->SendMessageToConnection(
            it->second.conn,
            buf, len,
            k_nSteamNetworkingSend_Reliable | k_nSteamNetworkingSend_NoNagle,
            nullptr
        );

        if (r == k_EResultOK) {
            return len;
        }

        spdlog::error("SteamNetworkingSockets::SendMessageToConnection failed: {}", (int)r);

        WSASetLastError(WSAECONNRESET);
        return SOCKET_ERROR;
    }
    case VirtualSocket::TcpState::Connecting:
        WSASetLastError(WSAEWOULDBLOCK);
        return SOCKET_ERROR;
    case VirtualSocket::TcpState::Failed:
        WSASetLastError(WSAECONNRESET);
        return SOCKET_ERROR;
    default:
        WSASetLastError(WSAENOTCONN);
        return SOCKET_ERROR;
    }
}

static int WSAAPI detour_recv(SOCKET s, char* buf, int len, int flags) {
    if (buf == nullptr || len == 0) {
        return orig_recv(s, buf, len, flags);
    }

    auto it = g_VirtualSockets.find(s);

    if (it == g_VirtualSockets.end()) {
        return orig_recv(s, buf, len, flags);
    }

    if (it->second.kind != VirtualSocket::Kind::Tcp) {
        // what the fuck?
        spdlog::warn("detour_recv: not virtualizing non-tcp socket passed to recv()");
        g_VirtualSockets.erase(it);
        return orig_recv(s, buf, len, flags);
    }

    if (it->second.rx.empty()) {
        if (it->second.state == VirtualSocket::TcpState::Closed) {
            WSASetLastError(0);
            return 0;
        }

        if (it->second.state == VirtualSocket::TcpState::Connecting
            || it->second.state == VirtualSocket::TcpState::Connected) {
            WSASetLastError(WSAEWOULDBLOCK);
        } else {
            WSASetLastError(WSAENOTCONN);
        }

        return SOCKET_ERROR;
    }

    VirtualMessage msg = std::move(it->second.rx.front());
    it->second.rx.pop_front();

    int n = std::min((int)msg.data.size(), len);
    memcpy(buf, msg.data.data(), n);

    if (msg.data.size() > n) {
        WSASetLastError(WSAEMSGSIZE);
    } else {
        WSASetLastError(0);
    }

    return n;
}
