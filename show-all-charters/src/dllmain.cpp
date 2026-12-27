#include <windows.h>
#include <psapi.h>

#include <ppp.h>
#include <safetyhook.hpp>

constexpr auto pattern_SetNoteDesignerVisibility = "0F 93 C0 0F B6 C0 o[50] FF B6 ?? ?? ?? ?? FF B6 ?? ?? ?? ?? E8 ?? ?? ?? ??"_pattern;
static std::vector<SafetyHookMid> hooks_SetNoteDesignerVisibility = {};

void detour_SetNoteDesignerVisibility(SafetyHookContext& ctx) {
    // 80 38 02              CMP byte ptr [EAX], 0x2          ; chart difficulty index: 0 = basic, 1 = advanced, so on
    // 0F 93 C0              SETNC AL                         ; Set AL=1 if CF=0 (aka [EAX] >= 0x02)
    // 0F B6 C0              MOVZX EAX, AL                    ; Zero-extend AL to EAX (so EAX=AL)
    // 50                    PUSH EAX                         ; Arguments for setting a surfride's cast visibility (we're here)
    // FF B6 ?? ?? ?? ??     PUSH dword ptr [ESI + ??]        ; They don't hardcode the cast ID for this, should be 0x2010033 or Cast_CHU_UI_Select_00_v10_CHU_UI_Select_musicbox_00_L_Select_music_box_C_music_box_control_C_notesdesigner
    // FF B6 ?? ?? ?? ??     PUSH dword ptr [ESI + ??]        ; Not sure what this is for, it's another cast ID
    // E8 ?? ?? ?? ??        CALL ??                          ; Call the actual function

    // Set EAX = 1 so the node is always visible.
    ctx.eax = 1;
}

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpReserved) {
    if (fdwReason == DLL_PROCESS_DETACH) {
        for (auto& hook : hooks_SetNoteDesignerVisibility) {
            hook.reset();
        }

        hooks_SetNoteDesignerVisibility.clear();
        return TRUE;
    }

    if (fdwReason != DLL_PROCESS_ATTACH) {
        return TRUE;
    }

    MODULEINFO module_info;
    if (!GetModuleInformation(GetCurrentProcess(), GetModuleHandleA(nullptr), &module_info, sizeof(MODULEINFO))) {
        return -1;
    }

    auto s = std::span((const char*)module_info.lpBaseOfDll, module_info.SizeOfImage);

    for (auto match : pattern_SetNoteDesignerVisibility(s, (uintptr_t)module_info.lpBaseOfDll)) {
        SafetyHookMid hook = safetyhook::create_mid(std::get<1>(match), &detour_SetNoteDesignerVisibility);
        hooks_SetNoteDesignerVisibility.push_back(std::move(hook));
    }

    return TRUE;
}
