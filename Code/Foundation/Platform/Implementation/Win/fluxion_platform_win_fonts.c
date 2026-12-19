/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The system's fonts, as files: asked of the system rather than guessed from a
 * list, since Segoe UI is not the interface font on a Chinese Windows. A
 * family becomes a file through the registry's list of installed fonts - the
 * machine's, then the person's own. */
#include "fluxion_platform_win_internal.h"

#include <ctype.h>

#define FONTS_KEY L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts"

static bool same_text(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++)
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return false;
    return true;
}

/* The family itself, or its regular face named as one: a family whose weights
 * are all in one variable file is listed as "Cascadia Mono Regular". */
static bool same_family(const char *name, size_t n, const char *family) {
    size_t f = strlen(family);
    if (n == f) return same_text(name, family, n);
    return n == f + 8 && same_text(name, family, f) && same_text(name + f, " Regular", 8);
}

/* Which face of an entry a family is: "Segoe UI (TrueType)" is one font,
 * "Microsoft YaHei & Microsoft YaHei UI (TrueType)" a collection of two, in
 * file order. -1 when it is not there. */
static int face_index(const char *listed, size_t n, const char *family) {
    if (n && listed[n - 1] == ')')
        for (size_t i = n - 1; i-- > 0;)
            if (listed[i] == ' ' && listed[i + 1] == '(') {
                n = i;
                break;
            }
    int index = 0;
    for (size_t start = 0; start <= n; index++) {
        size_t end = start;
        while (end < n && !(end + 3 <= n && !memcmp(listed + end, " & ", 3))) end++;
        size_t a = start, b = end;
        while (a < b && listed[a] == ' ') a++;
        while (b > a && listed[b - 1] == ' ') b--;
        if (same_family(listed + a, b - a, family)) return index;
        start = end + 3;
    }
    return -1;
}

/* A file name is in the Windows fonts folder; a person's own font is listed with its whole path. */
static fx_platform_error font_file(const wchar_t *file, char *out, size_t cap, size_t *len) {
    if ((file[0] && file[1] == ':') || (file[0] == '\\' && file[1] == '\\')) return fx__win_put_wide(out, cap, len, file, wcslen(file));
    wchar_t whole[MAX_PATH * 2];
    UINT dir = GetWindowsDirectoryW(whole, MAX_PATH);
    size_t name = wcslen(file);
    if (!dir || dir >= MAX_PATH || dir + 7 + name >= FX_COUNT(whole)) return FX_PLATFORM_NOT_FOUND;
    memcpy(whole + dir, L"\\Fonts\\", 7 * sizeof *whole);
    memcpy(whole + dir + 7, file, name * sizeof *whole);
    return fx__win_put_wide(out, cap, len, whole, dir + 7 + name);
}

static fx_platform_error look_up(HKEY key, const char *family, char *out, size_t cap, size_t *len, uint32_t *index) {
    wchar_t name[16384], data[1024]; /* the longest a value's name may be */
    for (DWORD i = 0;; i++) {
        DWORD name_len = FX_COUNT(name), data_len = sizeof data - sizeof *data, kind = 0;
        LONG status = RegEnumValueW(key, i, name, &name_len, NULL, &kind, (BYTE *)data, &data_len);
        if (status == ERROR_NO_MORE_ITEMS) return FX_PLATFORM_NOT_FOUND;
        if (status != ERROR_SUCCESS || (kind != REG_SZ && kind != REG_EXPAND_SZ)) continue;
        char listed[1024];
        size_t n = fx__utf16_to_utf8((const uint16_t *)name, FX_MIN(name_len, (DWORD)(sizeof listed / 3)), listed, sizeof listed, true);
        int face = face_index(listed, n, family);
        if (face < 0) continue;
        data[data_len / sizeof *data] = 0;
        if (index) *index = (uint32_t)face;
        return font_file(data, out, cap, len);
    }
}

static fx_platform_error by_name(const char *family, char *out, size_t cap, size_t *len, uint32_t *index) {
    static const HKEY roots[] = {HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER};
    for (size_t i = 0; i < FX_COUNT(roots); i++) {
        HKEY key;
        if (RegOpenKeyExW(roots[i], FONTS_KEY, 0, KEY_READ, &key) != ERROR_SUCCESS) continue;
        fx_platform_error err = look_up(key, family, out, cap, len, index);
        RegCloseKey(key);
        if (err != FX_PLATFORM_NOT_FOUND) return err;
    }
    return FX_PLATFORM_NOT_FOUND;
}

/* The interface font is the one message boxes are set in. Cascadia Mono came
 * with Windows 11 and Windows Terminal; Consolas has been there since Vista,
 * and Courier New since before either. Flags are in Segoe UI Emoji itself. */
fx_platform_error fx_platform_font_path(fx_platform_font which, char *out, size_t cap, size_t *len, uint32_t *index) {
    if (index) *index = 0;
    switch (which) {
    case FX_PLATFORM_FONT_UI: {
        NONCLIENTMETRICSW metrics = {sizeof metrics};
        if (!SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0)) return FX_PLATFORM_NOT_FOUND;
        char family[128];
        const wchar_t *face = metrics.lfMessageFont.lfFaceName;
        family[fx__utf16_to_utf8((const uint16_t *)face, wcslen(face), family, sizeof family - 1, false)] = 0;
        return by_name(family, out, cap, len, index);
    }
    case FX_PLATFORM_FONT_MONO: {
        static const char *const families[] = {"Cascadia Mono", "Consolas", "Courier New"};
        for (size_t i = 0; i < FX_COUNT(families); i++) {
            fx_platform_error err = by_name(families[i], out, cap, len, index);
            if (err != FX_PLATFORM_NOT_FOUND) return err;
        }
        return FX_PLATFORM_NOT_FOUND;
    }
    case FX_PLATFORM_FONT_EMOJI: return by_name("Segoe UI Emoji", out, cap, len, index);
    default: return FX_PLATFORM_NOT_FOUND;
    }
}
