#include "iat-hook.h"

#include <spdlog/spdlog.h>

void iat_hook_table_apply(
    HMODULE target,
    const std::string& depname,
    std::span<const iat_hook_symbol> syms,
    IatApplyMode mode)
{
    if (target == nullptr) {
        target = GetModuleHandleA(nullptr);
    }

    PIMAGE_DOS_HEADER dos = (PIMAGE_DOS_HEADER)target;

    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        return;
    }

    PIMAGE_NT_HEADERS nt = (PIMAGE_NT_HEADERS)((uintptr_t)target + dos->e_lfanew);

    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        return;
    }

    PIMAGE_DATA_DIRECTORY importDir = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];

    if (importDir->Size == 0) {
        return;
    }

    for (const iat_hook_symbol& sym : syms) {
        PIMAGE_IMPORT_DESCRIPTOR importDescriptor = (PIMAGE_IMPORT_DESCRIPTOR)((uintptr_t)target + importDir->VirtualAddress);
        bool symbolFound = false;

        for (; importDescriptor->Name != 0; importDescriptor++) {
            const char* importName = (const char*)((uintptr_t)target + importDescriptor->Name);

            if (_stricmp(importName, depname.data()) != 0) {
                continue;
            }

            PIMAGE_THUNK_DATA originalFirstThunk = (PIMAGE_THUNK_DATA)((uintptr_t)target + importDescriptor->OriginalFirstThunk);
            PIMAGE_THUNK_DATA firstThunk = (PIMAGE_THUNK_DATA)((uintptr_t)target + importDescriptor->FirstThunk);

            for (;
                originalFirstThunk->u1.AddressOfData != 0;
                originalFirstThunk++, firstThunk++)
            {
                bool match = false;
                if (originalFirstThunk->u1.Ordinal & IMAGE_ORDINAL_FLAG) {
                    match = sym.ordinal != 0 && sym.ordinal == (originalFirstThunk->u1.Ordinal & 0xFFFF);
                } else if (sym.name != nullptr) {
                    PIMAGE_IMPORT_BY_NAME iin = (PIMAGE_IMPORT_BY_NAME)((uintptr_t)target + originalFirstThunk->u1.AddressOfData);

                    match = strcmp(sym.name, iin->Name) == 0;
                }

                if (!match) {
                    continue;
                }

                symbolFound = true;
                ULONG oldProtect = 0;
                if (!VirtualProtect(&firstThunk->u1.Function, sizeof(void*), PAGE_READWRITE, &oldProtect)) {
                    spdlog::error("could not make the function pointer writable: depname={} name={} ordinal={} errno={}",
                        depname, sym.name, sym.ordinal, GetLastError());
                    break;
                }

                if (mode == IatApplyModeApply) {
                    *sym.link = _InterlockedExchangePointer((void**)&firstThunk->u1.Function, sym.patch);
                } else if (*sym.link != nullptr) {
                    _InterlockedExchangePointer((void**)&firstThunk->u1.Function, *sym.link);
                    *sym.link = nullptr;
                }

                VirtualProtect(&firstThunk->u1.Function, sizeof(void*), oldProtect, &oldProtect);
                break;
            }

            if (symbolFound) {
                break;
            }
        }

        if (!symbolFound) {
            spdlog::error("could not find iat entry for patching: depname={} name={} ordinal={}",
                depname, sym.name, sym.ordinal);
        }
    }

}
