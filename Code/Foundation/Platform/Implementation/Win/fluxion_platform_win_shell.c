/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* A file, a folder or an address handed to the shell: opened in whatever the
 * person opens that kind of thing with, or shown in Explorer. Each says what
 * went wrong rather than starting a program and hoping: Explorer's exit code
 * means nothing, where the shell's own calls do say. */
#include "fluxion_platform_win_internal.h"

#include <shellapi.h>
#include <shlobj.h>

fx_platform_error fx__win_full_path(const char *path, wchar_t **out) {
    wchar_t buf[MAX_PATH], *wide = fx__win_wide_in(path, true, buf, FX_COUNT(buf));
    if (!wide) return FX_PLATFORM_NOT_FOUND;
    for (wchar_t *p = wide; *p; p++) /* the shell parses only backslashes */
        if (*p == '/') *p = '\\';
    DWORD needed = GetFullPathNameW(wide, 0, NULL, NULL);
    wchar_t *whole = needed ? malloc(((size_t)needed + 1) * sizeof *whole) : NULL;
    DWORD len = whole ? GetFullPathNameW(wide, needed, whole, NULL) : 0;
    fx__win_wide_free(wide, buf);
    if (!len || len >= needed) return free(whole), needed && !whole ? FX_PLATFORM_OUT_OF_MEMORY : FX_PLATFORM_NOT_FOUND;
    whole[len] = whole[len + 1] = 0;
    if (GetFileAttributesW(whole) == INVALID_FILE_ATTRIBUTES) {
        DWORD why = GetLastError();
        free(whole);
        return why == ERROR_FILE_NOT_FOUND || why == ERROR_PATH_NOT_FOUND || why == ERROR_INVALID_NAME ? FX_PLATFORM_NOT_FOUND : FX_PLATFORM_REFUSED;
    }
    *out = whole;
    return FX_PLATFORM_OK;
}

static fx_platform_error execute(const wchar_t *target) {
    const win_ole *ole = fx__win_ole();
    if (!ole) return FX_PLATFORM_UNSUPPORTED;
    bool entered = fx__win_com_enter(ole);
    INT_PTR code = (INT_PTR)ShellExecuteW(NULL, L"open", target, NULL, NULL, SW_SHOWNORMAL);
    fx__win_com_leave(ole, entered);
    if (code > 32) return FX_PLATFORM_OK;
    switch (code) {
    case SE_ERR_FNF: case SE_ERR_PNF: return FX_PLATFORM_NOT_FOUND;
    case SE_ERR_ASSOCINCOMPLETE: case SE_ERR_NOASSOC: return FX_PLATFORM_NO_HANDLER;
    case 0: case SE_ERR_OOM: return FX_PLATFORM_OUT_OF_MEMORY;
    default: return FX_PLATFORM_REFUSED;
    }
}

fx_platform_error fx_platform_open_path(const char *path) {
    wchar_t *whole;
    fx_platform_error err = fx__win_full_path(path, &whole);
    if (err) return err;
    err = execute(whole);
    free(whole);
    return err;
}

fx_platform_error fx_platform_open_url(const char *url) {
    wchar_t buf[512], *wide = fx__win_wide_in(url, false, buf, FX_COUNT(buf));
    if (!wide) return FX_PLATFORM_REFUSED;
    fx_platform_error err = execute(wide);
    fx__win_wide_free(wide, buf);
    return err;
}

fx_platform_error fx_platform_show_in_folder(const char *path) {
    const win_ole *ole = fx__win_ole();
    if (!ole) return FX_PLATFORM_UNSUPPORTED;
    wchar_t *whole;
    fx_platform_error err = fx__win_full_path(path, &whole);
    if (err) return err;
    bool entered = fx__win_com_enter(ole);
    PIDLIST_ABSOLUTE item = NULL;
    HRESULT parsed = SHParseDisplayName(whole, NULL, &item, 0, NULL);
    if (FAILED(parsed) || !item)
        err = parsed == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) || parsed == HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND) ? FX_PLATFORM_NOT_FOUND : FX_PLATFORM_REFUSED;
    else if (FAILED(SHOpenFolderAndSelectItems(item, 0, NULL, 0))) err = FX_PLATFORM_REFUSED;
    ole->free(item);
    fx__win_com_leave(ole, entered);
    free(whole);
    return err;
}
