#include "gui.h"

#include <format>

#include <bcrypt.h>
#include <d3d9.h>

#include <imgui.h>
#include <imgui_impl_dx9.h>
#include <imgui_impl_win32.h>
#include <safetyhook.hpp>
#include <steam/steam_api.h>
#include <string>

#include "chuni.h"
#include "config.h"
#include "iat-hook.h"
#include "lobby-codes.h"
#include "virtual-socket.h"

#pragma comment(lib, "bcrypt.lib")

using namespace chuni;

class SteamGUICallbacks {
public:
    STEAM_CALLBACK(SteamGUICallbacks, OnLobbyEnter, LobbyEnter_t);
    STEAM_CALLBACK(SteamGUICallbacks, OnLobbyDataUpdate, LobbyDataUpdate_t);
    STEAM_CALLBACK(SteamGUICallbacks, OnGameLobbyJoinRequested, GameLobbyJoinRequested_t);

    void OnLobbyCreated(LobbyCreated_t* pCallback, bool bIOFailure);
    CCallResult<SteamGUICallbacks, LobbyCreated_t> m_LobbyCreatedCallResult;
};

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
extern ImGuiKey ImGui_ImplWin32_KeyEventToImGuiKey(WPARAM wParam, LPARAM lParam);

static HRESULT __cdecl detour_cgD3D9SetDevice(IDirect3DDevice9* pDevice);
static HRESULT (__cdecl *orig_cgD3D9SetDevice)(IDirect3DDevice9* pDevice);

static HRESULT __stdcall detour_IDirect3D9Device_EndScene(IDirect3DDevice9* self);
static HRESULT __stdcall detour_IDirect3D9Device_Reset(IDirect3DDevice9* self, D3DPRESENT_PARAMETERS* pPresentationParameters);

static HWND WINAPI detour_CreateWindowExA(
    DWORD dwExStyle,
    LPCSTR lpClassName,
    LPCSTR lpWindowName,
    DWORD dwStyle,
    int X,
    int Y,
    int nWidth,
    int nHeight,
    HWND hWndParent,
    HMENU hMenu,
    HINSTANCE hInstance,
    LPVOID lpParam
);
static HWND (WINAPI *orig_CreateWindowExA)(
    DWORD dwExStyle,
    LPCSTR lpClassName,
    LPCSTR lpWindowName,
    DWORD dwStyle,
    int X,
    int Y,
    int nWidth,
    int nHeight,
    HWND hWndParent,
    HMENU hMenu,
    HINSTANCE hInstance,
    LPVOID lpParam
);

static LRESULT detour_WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

static std::string FormatVersionInfo(projSys::VersionInfo* versionInfo);

static void imgui_frame(IDirect3DDevice9* device);
static void draw_ui();

static SteamGUICallbacks* g_SteamGUICallbacks = nullptr;

static IDirect3DDevice9* g_d3d9device = nullptr;
static safetyhook::VmtHook hook_IDirect3D9Device = {};
static safetyhook::VmHook hook_IDirect3D9Device_EndScene = {};
static safetyhook::VmHook hook_IDirect3D9Device_Reset = {};

static bool g_ImGui_DX9_inited = false;
static bool g_ImGui_Win32_inited = false;
static HWND g_hwnd = nullptr;
static WNDPROC orig_WndProc = nullptr;
static bool g_ShowOverlay = false;
static bool g_OverlayKeyHeld = false;

static std::string g_WindowTitle = {};
static std::string g_CreateLobbyError = {};
static std::string g_JoinLobbyError = {};
static CSteamID g_LobbyIDToJoin = {};
static bool g_UIBusy = false;

static iat_hook_symbol cgd3d9_hook_syms[] = {
    {
        .name = "cgD3D9SetDevice",
        .patch = (void*)detour_cgD3D9SetDevice,
        .link = (void**)&orig_cgD3D9SetDevice,
    }
};

static iat_hook_symbol user32_hook_syms[] = {
    {
        .name = "CreateWindowExA",
        .patch = (void*)detour_CreateWindowExA,
        .link = (void**)&orig_CreateWindowExA,
    }
};

bool gui_init(HMODULE module, MODULEINFO* modinfo) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    iat_hook_table_apply(nullptr, "cgD3D9.dll", std::span(cgd3d9_hook_syms, _countof(cgd3d9_hook_syms)), IatApplyModeApply);
    iat_hook_table_apply(nullptr, "user32.dll", std::span(user32_hook_syms, _countof(user32_hook_syms)), IatApplyModeApply);

    g_SteamGUICallbacks = new SteamGUICallbacks();

    g_WindowTitle = std::format(
        "Steamworks Cabinet-to-Cabinet Play | {}",
        ImGui::GetKeyName(ImGui_ImplWin32_KeyEventToImGuiKey(config::vk_overlay, 0))
    );

    return true;
}

void gui_dtor(HMODULE module) {
    if (g_SteamGUICallbacks != nullptr) {
        delete g_SteamGUICallbacks;
        g_SteamGUICallbacks = nullptr;
    }

    hook_IDirect3D9Device_Reset.reset();
    hook_IDirect3D9Device_EndScene.reset();
    hook_IDirect3D9Device.reset();

    if (orig_WndProc != nullptr && g_hwnd != nullptr) {
        SetWindowLongPtrW(g_hwnd, GWLP_WNDPROC, (LONG_PTR)orig_WndProc);
    }

    iat_hook_table_apply(nullptr, "user32.dll", std::span(user32_hook_syms, _countof(user32_hook_syms)), IatApplyModeRevert);
    iat_hook_table_apply(nullptr, "cgD3D9.dll", std::span(cgd3d9_hook_syms, _countof(cgd3d9_hook_syms)), IatApplyModeRevert);
}

static void draw_ui() {
    ISteamFriends* sf = SteamFriends();
    ISteamMatchmaking* smm = SteamMatchmaking();

    ImGui::SetNextWindowSize(ImVec2(460, 420), ImGuiCond_FirstUseEver);
    ImGui::Begin(g_WindowTitle.data(), &g_ShowOverlay);
    ImGui::Text("Logged in as %s", sf->GetPersonaName());

    bool lobbyJoinable = virtual_socket_is_lobby_joinable();
    bool isTcpActive = virtual_socket_is_tcp_active();
    CSteamID lobbyID = virtual_socket_get_lobby_id();
    static char lobbyIDToJoinString[16] = { 0 };

    if (lobbyID.IsValid()) {
        CSteamID owner = smm->GetLobbyOwner(lobbyID);
        std::string code = LobbyIDToCode(lobbyID);

        ImGui::Text("Lobby ID: %s", code.data());

        ImGui::SameLine();
        if (ImGui::Button("Copy")) {
            ImGui::SetClipboardText(code.data());
        }

        ImGui::Text("Game version: %s", smm->GetLobbyData(lobbyID, "rom_version"));
        ImGui::Text("Data version: %s", smm->GetLobbyData(lobbyID, "data_version"));

        if (isTcpActive) {
            ImGui::Separator();
            ImGui::TextWrapped("Please exit cabinet-to-cabinet play before changing settings or leaving the lobby.");
        }

        if (owner == SteamUser()->GetSteamID()) {
            ImGui::Separator();

            ImGui::BeginDisabled(g_UIBusy || isTcpActive);
            if (ImGui::Checkbox("Players can join", &lobbyJoinable)) {
                virtual_socket_set_lobby_joinable(lobbyJoinable);
            }
            ImGui::EndDisabled();

            ImGui::TextWrapped("When cabinet-to-cabinet play starts, this is automatically disabled to prevent people joining and messing up virtual IP assignments.");
        }

        ImGui::Separator();

        if (ImGui::BeginTable("members", 2, ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn("member");
            ImGui::TableSetupColumn("role");
            ImGui::TableHeadersRow();

            int n = smm->GetNumLobbyMembers(lobbyID);

            for (int i = 0; i < n; i++) {
                CSteamID m = smm->GetLobbyMemberByIndex(lobbyID, i);

                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(SteamFriends()->GetFriendPersonaName(m));

                ImGui::TableNextColumn();
                if (m == owner) {
                    ImGui::TextUnformatted("host");
                } else {
                    ImGui::TextUnformatted("");
                }
            }

            ImGui::EndTable();
        }

        ImGui::BeginDisabled(g_UIBusy || isTcpActive);
        if (ImGui::Button("Leave")) {
            smm->LeaveLobby(lobbyID);
            virtual_socket_leave_lobby();
            virtual_socket_update_members();
        }
        ImGui::EndDisabled();
    } else {
        if (isTcpActive) {
            ImGui::TextWrapped("Please exit cabinet-to-cabinet play before creating or joining a lobby.");
            ImGui::Separator();
        }

        ImGui::BeginDisabled(g_UIBusy || isTcpActive);

        if (ImGui::Button("Create lobby")) {
            g_UIBusy = true;
            g_CreateLobbyError.clear();

            g_SteamGUICallbacks->m_LobbyCreatedCallResult.Set(
                smm->CreateLobby(k_ELobbyTypePublic, 4),
                g_SteamGUICallbacks,
                &SteamGUICallbacks::OnLobbyCreated
            );
        }

        if (g_CreateLobbyError.size() > 0) {
            ImGui::SameLine();
            ImGui::Text("%s", g_CreateLobbyError.data());
        }

        ImGui::Separator();

        ImGui::InputText(
            "Lobby ID",
            lobbyIDToJoinString,
            sizeof(lobbyIDToJoinString),
            ImGuiInputTextFlags_CallbackCharFilter,
            [](ImGuiInputTextCallbackData* data) {
                if (data->EventChar < 128) {
                    data->EventChar = toupper(data->EventChar);

                    for (int i = 0; i < LobbyCodeCharsetCount; i++) {
                        if (LobbyCodeCharset[i] == data->EventChar) {
                            return 0;
                        }
                    }
                }

                return 1;
            });
        ImGui::SameLine();
        if (ImGui::Button("Join lobby")) {
            g_UIBusy = true;
            g_LobbyIDToJoin = LobbyCodeToID(lobbyIDToJoinString);

            if (g_LobbyIDToJoin.IsValid()) {
                smm->RequestLobbyData(g_LobbyIDToJoin);
            } else {
                g_JoinLobbyError.assign("Invalid lobby ID");
            }
        }

        if (g_JoinLobbyError.size() > 0) {
            ImGui::Text("%s", g_JoinLobbyError.data());
        }
        ImGui::EndDisabled();
    }

    ImGui::End();
}

void SteamGUICallbacks::OnLobbyDataUpdate(LobbyDataUpdate_t *pParam) {
    if (pParam->m_ulSteamIDLobby != g_LobbyIDToJoin.ConvertToUint64()) {
        return;
    }

    ISteamMatchmaking* smm = SteamMatchmaking();
    CSteamID lobbyID = g_LobbyIDToJoin;
    g_LobbyIDToJoin.Clear();

    if (!pParam->m_bSuccess) {
        g_JoinLobbyError.assign("The lobby does not exist.");
        g_UIBusy = false;
        return;
    }

    if (strcmp(smm->GetLobbyData(lobbyID, "mod"), "steamworks-c2c") != 0) {
        g_JoinLobbyError.assign("This lobby is not for Steamworks Cabinet-to-Cabinet matching.");
        g_UIBusy = false;
        return;
    }

    spdlog::debug("attempting to retrieve rom/data version");

    projSys::VersionInfo* romVersion = GetRomVersionInfo();
    projSys::VersionInfo* dataVersion = GetDataVersionInfo();

    spdlog::debug("GetRomVersionInfo()=0x{:X}, GetDataVersionInfo()=0x{:X}",
        (uintptr_t)romVersion, (uintptr_t)dataVersion);

    spdlog::debug("checking rom version against lobby's rom version");

    const char* lobbyRomVersion = smm->GetLobbyData(lobbyID, "rom_version");
    std::string romVersionString = FormatVersionInfo(romVersion);

    if (strcmp(lobbyRomVersion, romVersionString.data()) != 0) {
        g_JoinLobbyError = std::format("This lobby is on a different game version (lobby: {}, yours: {})", lobbyRomVersion, romVersionString);
        g_UIBusy = false;
        return;
    }

    spdlog::debug("checking data version against data's rom version");

    const char* lobbyDataVersion = smm->GetLobbyData(lobbyID, "data_version");
    std::string dataVersionString = FormatVersionInfo(dataVersion);

    if (strcmp(lobbyDataVersion, dataVersionString.data()) != 0) {
        g_JoinLobbyError = std::format("This lobby is on a different data version (lobby: {}, yours: {})", lobbyDataVersion, dataVersionString);
        g_UIBusy = false;
        return;
    }

    spdlog::debug("joining lobby {}", lobbyID.ConvertToUint64());

    smm->JoinLobby(lobbyID);
}

void SteamGUICallbacks::OnLobbyEnter(LobbyEnter_t *pParam) {
    g_UIBusy = false;

    switch (pParam->m_EChatRoomEnterResponse) {
    case k_EChatRoomEnterResponseSuccess:
        g_JoinLobbyError.clear();
        virtual_socket_join_lobby(CSteamID(pParam->m_ulSteamIDLobby));
        break;
    case k_EChatRoomEnterResponseDoesntExist:
        g_JoinLobbyError.assign("The lobby you were trying to join no longer exists.");
        break;
    case k_EChatRoomEnterResponseNotAllowed:
        g_JoinLobbyError.assign("You are not allowed to join this lobby.");
        break;
    case k_EChatRoomEnterResponseFull:
        g_JoinLobbyError.assign("This lobby is full.");
        break;
    case k_EChatRoomEnterResponseError:
        g_JoinLobbyError.assign("Unexpected error trying to join lobby.");
        break;
    default:
        g_JoinLobbyError = std::format("Unable to join lobby (Steam error {}).", (int)pParam->m_EChatRoomEnterResponse);
        break;
    }
}

void SteamGUICallbacks::OnGameLobbyJoinRequested(GameLobbyJoinRequested_t *pParam) {
    g_LobbyIDToJoin = pParam->m_steamIDLobby;
    g_UIBusy = true;
    SteamMatchmaking()->RequestLobbyData(pParam->m_steamIDLobby);
}

void SteamGUICallbacks::OnLobbyCreated(LobbyCreated_t *pCallback, bool bIOFailure) {
    g_UIBusy = false;

    if (bIOFailure) {
        g_CreateLobbyError.assign("A network error occured trying to create the lobby.");
        return;
    }

    if (pCallback->m_eResult != k_EResultOK) {
        g_CreateLobbyError = std::format("Failed to create lobby (Steam error {})", (int)pCallback->m_eResult);
        return;
    }

    spdlog::debug("attempting to retrieve rom/data version");

    projSys::VersionInfo* romVersion = GetRomVersionInfo();
    projSys::VersionInfo* dataVersion = GetDataVersionInfo();

    spdlog::debug("GetRomVersionInfo()=0x{:X}, GetDataVersionInfo()=0x{:X}",
        (uintptr_t)romVersion, (uintptr_t)dataVersion);

    spdlog::debug("created lobby {}, setting lobby data", pCallback->m_ulSteamIDLobby);

    ISteamMatchmaking* smm = SteamMatchmaking();
    CSteamID steamIDLobby;
    steamIDLobby.SetFromUint64(pCallback->m_ulSteamIDLobby);

    smm->SetLobbyData(steamIDLobby, "mod", "steamworks-c2c");
    smm->SetLobbyData(steamIDLobby, "rom_version", FormatVersionInfo(romVersion).data());
    smm->SetLobbyData(steamIDLobby, "data_version", FormatVersionInfo(dataVersion).data());
    smm->SetLobbyJoinable(steamIDLobby, true);

    spdlog::debug("lobby data set, notifying virtual socket subsystem");

    virtual_socket_join_lobby(steamIDLobby);
    virtual_socket_set_lobby_joinable(true);
}

static std::string FormatVersionInfo(projSys::VersionInfo* versionInfo) {
    return std::format("{}.{:02}.{:02}",
        versionInfo->VerMajor, versionInfo->VerMinor, versionInfo->VerRelease);
}

static HRESULT __cdecl detour_cgD3D9SetDevice(IDirect3DDevice9* pDevice) {
    if (pDevice != nullptr) {
        hook_IDirect3D9Device.reset();
        hook_IDirect3D9Device_EndScene.reset();
        hook_IDirect3D9Device_Reset.reset();

        hook_IDirect3D9Device = safetyhook::create_vmt(pDevice);
        hook_IDirect3D9Device_EndScene = safetyhook::create_vm(hook_IDirect3D9Device, 42, detour_IDirect3D9Device_EndScene);
        hook_IDirect3D9Device_Reset = safetyhook::create_vm(hook_IDirect3D9Device, 16, detour_IDirect3D9Device_Reset);

        if (g_ImGui_DX9_inited) {
            g_ImGui_DX9_inited = false;
            ImGui_ImplDX9_Shutdown();
        }

        ImGui_ImplDX9_Init(pDevice);
        g_ImGui_DX9_inited = true;
    }

    return orig_cgD3D9SetDevice(pDevice);
}

static HWND WINAPI detour_CreateWindowExA(
    DWORD dwExStyle,
    LPCSTR lpClassName,
    LPCSTR lpWindowName,
    DWORD dwStyle,
    int X,
    int Y,
    int nWidth,
    int nHeight,
    HWND hWndParent,
    HMENU hMenu,
    HINSTANCE hInstance,
    LPVOID lpParam
) {
    g_hwnd = orig_CreateWindowExA(
        dwExStyle, lpClassName, lpWindowName, dwStyle, X, Y, nWidth, nHeight,
        hWndParent, hMenu, hInstance, lpParam
    );

    return g_hwnd;
}

static HRESULT __stdcall detour_IDirect3D9Device_EndScene(IDirect3DDevice9* self) {
    imgui_frame(self);
    return hook_IDirect3D9Device_EndScene.stdcall<HRESULT>(self);
}

static HRESULT __stdcall detour_IDirect3D9Device_Reset(IDirect3DDevice9* self, D3DPRESENT_PARAMETERS* pPresentationParameters) {
    if (g_ImGui_DX9_inited) {
        ImGui_ImplDX9_InvalidateDeviceObjects();
    }
    return hook_IDirect3D9Device_Reset.stdcall<HRESULT>(self, pPresentationParameters);
}

static LRESULT detour_WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (g_ShowOverlay && ImGui_ImplWin32_WndProcHandler(hWnd, uMsg, wParam, lParam)) {
        return 1;
    }

    bool held = GetAsyncKeyState(config::vk_overlay) < 0;
    if (held && !g_OverlayKeyHeld) {
        g_ShowOverlay = !g_ShowOverlay;
    }
    g_OverlayKeyHeld = held;

    return CallWindowProcW(orig_WndProc, hWnd, uMsg, wParam, lParam);
}

static void imgui_frame(IDirect3DDevice9* device) {
    if (device == nullptr) {
        return;
    }

    if (!g_ImGui_DX9_inited || device != g_d3d9device) {
        if (g_ImGui_DX9_inited) {
            ImGui_ImplDX9_Shutdown();
        }

        g_d3d9device = device;
        ImGui_ImplDX9_Init(device);
        g_ImGui_DX9_inited = true;
    }

    if (!g_ImGui_Win32_inited && g_hwnd != nullptr) {
        orig_WndProc = (WNDPROC)SetWindowLongPtrW(g_hwnd, GWLP_WNDPROC, (LONG_PTR)detour_WndProc);
        ImGui_ImplWin32_Init(g_hwnd);
        g_ImGui_Win32_inited = true;
    }

    if (!g_ShowOverlay || !g_ImGui_Win32_inited || !g_ImGui_DX9_inited) {
        return;
    }

    ImGui_ImplDX9_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    draw_ui();
    ImGui::Render();
    ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
}
