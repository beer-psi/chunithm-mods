#include "virtual-socket.h"

#include <unordered_set>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winsock2.h>

#include <spdlog/spdlog.h>

#include "iat-hook.h"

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

void virtual_socket_debug_init(HMODULE module) {
    iat_hook_table_apply(
        module,
        "ws2_32.dll",
        std::span(hook_syms, sizeof(hook_syms) / sizeof(iat_hook_symbol)),
        IatApplyModeApply);
}

void virtual_socket_debug_dtor(HMODULE module) {
    iat_hook_table_apply(
        module,
        "ws2_32.dll",
        std::span(hook_syms, sizeof(hook_syms) / sizeof(iat_hook_symbol)),
        IatApplyModeRevert);
}

static std::unordered_set<SOCKET> g_TrackedSockets;

static SOCKET WSAAPI detour_socket(int af, int type, int protocol) {
    SOCKET s = orig_socket(af, type, protocol);

    spdlog::trace("socket({}, {}, {}) -> 0x{:X}", af, type, protocol, s);

    return s;
}

static int WSAAPI detour_closesocket(SOCKET s) {
    int result = orig_closesocket(s);
    auto it = g_TrackedSockets.find(s);

    if (it != g_TrackedSockets.end()) {
        spdlog::trace("closesocket(0x{:X}) -> {} {}", s, result, WSAGetLastError());
        g_TrackedSockets.erase(it);
    }

    return result;
}

static int WSAAPI detour_select(int nfds, fd_set* readfds, fd_set* writefds, fd_set* exceptfds, const timeval* timeout) {
    return orig_select(nfds, readfds, writefds, exceptfds, timeout);
}

static int WSAAPI detour_getpeername(SOCKET s, sockaddr* name, int* namelen) {
    int result = orig_getpeername(s, name, namelen);
    sockaddr_in* sa = (sockaddr_in*)name;
    u_long ip = ntohl(sa->sin_addr.s_addr);

    if (g_TrackedSockets.find(s) != g_TrackedSockets.end())
        spdlog::trace("getpeername(0x{:X}) -> {} {} / {}.{}.{}.{}:{}",
            s, result, WSAGetLastError(),
            (ip >> 24) & 0xFF, (ip >> 16) & 0xFF, (ip >> 8) & 0xFF, ip & 0xFF, ntohs(sa->sin_port));

    return result;
}

static int WSAAPI detour_getsockname(SOCKET s, sockaddr* name, int* namelen) {
    int result = orig_getsockname(s, name, namelen);
    sockaddr_in* sa = (sockaddr_in*)name;
    u_long ip = ntohl(sa->sin_addr.s_addr);

    if (g_TrackedSockets.find(s) != g_TrackedSockets.end())
        spdlog::trace("getsockname(0x{:X}) -> {} {} / {}.{}.{}.{}:{}",
            s, result, WSAGetLastError(),
            (ip >> 24) & 0xFF, (ip >> 16) & 0xFF, (ip >> 8) & 0xFF, ip & 0xFF, ntohs(sa->sin_port));

    return result;
}

static int WSAAPI detour_bind(SOCKET s, const sockaddr* name, int namelen) {
    int result = orig_bind(s, name, namelen);
    sockaddr_in* sa = (sockaddr_in*)name;

    auto it = g_TrackedSockets.find(s);
    bool log = it != g_TrackedSockets.end();

    if (!log && sa->sin_family == AF_INET && ntohs(sa->sin_port) == 50200) {
        g_TrackedSockets.emplace(s);
        log = true;
    }

    if (log) {
        sockaddr_in* sa = (sockaddr_in*)name;
        u_long ip = ntohl(sa->sin_addr.s_addr);

        spdlog::trace("bind(0x{:X}, {}.{}.{}.{}:{}) -> {} {}",
            s,
            (ip >> 24) & 0xFF, (ip >> 16) & 0xFF, (ip >> 8) & 0xFF, ip & 0xFF, ntohs(sa->sin_port),
            result, WSAGetLastError());
    }

    return result;
}

static int WSAAPI detour_listen(SOCKET s, int backlog) {
    int result = orig_listen(s, backlog);
    auto it = g_TrackedSockets.find(s);

    if (it != g_TrackedSockets.end())
        spdlog::trace("listen(0x{:X}, {}) -> {} {}", s, backlog, result, WSAGetLastError());

    return result;
}

static int WSAAPI detour_sendto(SOCKET s, const char* buf, int len, int flags, const sockaddr* to, int tolen) {
    int result = orig_sendto(s, buf, len, flags, to, tolen);
    sockaddr_in* sa = (sockaddr_in*)to;
    auto it = g_TrackedSockets.find(s);
    bool log = it != g_TrackedSockets.end();

    if (!log && sa->sin_family == AF_INET && ntohs(sa->sin_port) == 50200) {
        g_TrackedSockets.emplace(s);
        log = true;
    }

    if (log) {
        u_long ip = ntohl(sa->sin_addr.s_addr);

        spdlog::trace("sendto(0x{:X}, 0x{:X}, {}, {}, {}.{}.{}.{}:{}) -> {} {}",
            s, (uintptr_t)buf, len, flags,
            (ip >> 24) & 0xFF, (ip >> 16) & 0xFF, (ip >> 8) & 0xFF, ip & 0xFF, ntohs(sa->sin_port),
            result, WSAGetLastError()
        );
    }

    return result;
}

static int WSAAPI detour_recvfrom(SOCKET s, char* buf, int len, int flags, sockaddr* from, int* fromlen) {
    int result = orig_recvfrom(s, buf, len, flags, from, fromlen);
    sockaddr_in* sa = (sockaddr_in*)from;
    auto it = g_TrackedSockets.find(s);
    bool log = it != g_TrackedSockets.end();

    if (!log && sa->sin_family == AF_INET && ntohs(sa->sin_port) == 50200) {
        g_TrackedSockets.emplace(s);
        log = true;
    }

    if (log) {
        u_long ip = ntohl(sa->sin_addr.s_addr);

        spdlog::trace("recvfrom(0x{:X}, 0x{:X}, {}, {}, {}.{}.{}.{}:{}) -> {} {}",
            s, (uintptr_t)buf, len, flags,
            (ip >> 24) & 0xFF, (ip >> 16) & 0xFF, (ip >> 8) & 0xFF, ip & 0xFF, ntohs(sa->sin_port),
            result, WSAGetLastError()
        );
    }

    return result;
}

static int WSAAPI detour_connect(SOCKET s, const sockaddr* name, int namelen) {
    int result = orig_connect(s, name, namelen);
    sockaddr_in* sa = (sockaddr_in*)name;
    auto it = g_TrackedSockets.find(s);
    bool log = it != g_TrackedSockets.end();

    if (!log && sa->sin_family == AF_INET && ntohs(sa->sin_port) == 50200) {
        g_TrackedSockets.emplace(s);
        log = true;
    }

    if (log) {
        u_long ip = ntohl(sa->sin_addr.s_addr);

        spdlog::trace("connect(0x{:X}, {}.{}.{}.{}:{}) -> {} {}",
            s,
            (ip >> 24) & 0xFF, (ip >> 16) & 0xFF, (ip >> 8) & 0xFF, ip & 0xFF, ntohs(sa->sin_port),
            result, WSAGetLastError());
    }

    return result;
}

static SOCKET WSAAPI detour_accept(SOCKET s, sockaddr* addr, int* addrlen) {
    SOCKET result = orig_accept(s, addr, addrlen);
    sockaddr_in* sa = (sockaddr_in*)addr;
    u_long ip = ntohl(sa->sin_addr.s_addr);

    if (g_TrackedSockets.find(s) != g_TrackedSockets.end()) {
        g_TrackedSockets.emplace(result);
        spdlog::trace("accept(0x{:X}) -> 0x{:X} {} / {}.{}.{}.{}:{}",
            s, result, WSAGetLastError(),
            (ip >> 24) & 0xFF, (ip >> 16) & 0xFF, (ip >> 8) & 0xFF, ip & 0xFF, ntohs(sa->sin_port));
    }

    return result;
}

static int WSAAPI detour_send(SOCKET s, const char* buf, int len, int flags) {
    int result = orig_send(s, buf, len, flags);

    if (g_TrackedSockets.find(s) != g_TrackedSockets.end())
        spdlog::trace("send(0x{:X}, 0x{:X}, {}, {}) -> {} {}", s, (uintptr_t)buf, len, flags, result, WSAGetLastError());

    return result;
}

static int WSAAPI detour_recv(SOCKET s, char* buf, int len, int flags) {
    int result = orig_recv(s, buf, len, flags);

    if (g_TrackedSockets.find(s) != g_TrackedSockets.end())
        spdlog::trace("recv(0x{:X}, 0x{:X}, {}, {}) -> {} {}", s, (uintptr_t)buf, len, flags, result, WSAGetLastError());

    return result;
}
