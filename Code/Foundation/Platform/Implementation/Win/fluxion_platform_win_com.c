/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* COM, for the open dialog, the shell and the known folders: ole32.dll is
 * opened the first time one of them is wanted, once for the process, and
 * kept. A program that never asks never loads it. */
#include "fluxion_platform_win_internal.h"

#include <objbase.h>

static win_ole loaded;
static INIT_ONCE once = INIT_ONCE_STATIC_INIT;

#define LOAD(field, name) (*(FARPROC *)&loaded.field = GetProcAddress(lib, name))

static BOOL CALLBACK load(INIT_ONCE *init, void *param, void **context) {
    (void)init, (void)param, (void)context;
    HMODULE lib = LoadLibraryExW(L"ole32.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (lib && LOAD(ole_initialize, "OleInitialize") && LOAD(ole_uninitialize, "OleUninitialize") && LOAD(initialize, "CoInitializeEx") &&
        LOAD(uninitialize, "CoUninitialize") && LOAD(create, "CoCreateInstance") && LOAD(alloc, "CoTaskMemAlloc") && LOAD(free, "CoTaskMemFree"))
        return TRUE;
    if (lib) FreeLibrary(lib);
    loaded = (win_ole){0};
    return TRUE;
}

const win_ole *fx__win_ole(void) {
    InitOnceExecuteOnce(&once, load, NULL, NULL);
    return loaded.free ? &loaded : NULL;
}

bool fx__win_com_enter(const win_ole *ole) {
    return SUCCEEDED(ole->initialize(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE));
}

void fx__win_com_leave(const win_ole *ole, bool entered) {
    if (entered) ole->uninitialize();
}
