#include <cstdint>
#include <string>
#include <span>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

typedef struct _iat_hook_symbol {
    const char* name;
    uint16_t ordinal;
    void* patch;
    void** link;
} iat_hook_symbol;

enum IatApplyMode {
    IatApplyModeApply,
    IatApplyModeRevert,
};

void iat_hook_table_apply(
    HMODULE target,
    const std::string& depname,
    std::span<const iat_hook_symbol> syms,
    IatApplyMode mode);
