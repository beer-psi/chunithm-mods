#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>

bool gui_init(HMODULE module, MODULEINFO* modinfo);
void gui_dtor(HMODULE module);
