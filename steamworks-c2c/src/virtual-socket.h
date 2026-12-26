#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>

#include <steam/steam_api.h>

bool virtual_socket_init(HMODULE module, MODULEINFO* modinfo);
void virtual_socket_dtor(HMODULE module);
void virtual_socket_update_members();
void virtual_socket_run_callbacks();

CSteamID virtual_socket_get_lobby_id();
void virtual_socket_join_lobby(CSteamID lobbyID);
void virtual_socket_leave_lobby();
bool virtual_socket_is_lobby_joinable();
void virtual_socket_set_lobby_joinable(bool joinable);

bool virtual_socket_is_tcp_active();
