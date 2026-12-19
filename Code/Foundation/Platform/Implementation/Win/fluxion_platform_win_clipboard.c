/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The clipboard's text, CF_UNICODETEXT with CRLF, owned by the wake window. */
#include "fluxion_platform_win_internal.h"

static bool open_clipboard(HWND owner) {
    for (int i = 0; i < 5; i++) {
        if (OpenClipboard(owner)) return true;
        Sleep(5);
    }
    return false;
}

fx_platform_error fx__win_set_clipboard_text(void *impl, const char *text, size_t len) {
    win_impl *self = impl;
    ptrdiff_t units = fx__utf8_to_utf16(text, len, NULL, 0, true, false);
    if (units < 0) return FX_PLATFORM_UNAVAILABLE;
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, ((size_t)units + 1) * sizeof(wchar_t));
    if (!memory) return FX_PLATFORM_OUT_OF_MEMORY;
    uint16_t *locked = GlobalLock(memory);
    if (!locked) return GlobalFree(memory), FX_PLATFORM_OUT_OF_MEMORY;
    fx__utf8_to_utf16(text, len, locked, (size_t)units, true, false);
    locked[units] = 0;
    GlobalUnlock(memory);
    if (!open_clipboard(self->wake)) return GlobalFree(memory), FX_PLATFORM_UNAVAILABLE;
    bool ok = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, memory);
    CloseClipboard();
    if (!ok) GlobalFree(memory);
    return ok ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}

fx_platform_error fx__win_clipboard_text(void *impl, fx__bytes *out) {
    (void)impl;
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT)) return FX_PLATFORM_OK;
    if (!open_clipboard(NULL)) return FX_PLATFORM_UNAVAILABLE;
    fx_platform_error err = FX_PLATFORM_OK;
    HANDLE memory = GetClipboardData(CF_UNICODETEXT);
    const uint16_t *locked = memory ? GlobalLock(memory) : NULL;
    if (locked) {
        size_t count = GlobalSize(memory) / 2, n = 0;
        while (n < count && locked[n]) n++;
        size_t len = fx__utf16_to_utf8_len(locked, n, false);
        if (fx__bytes_reserve(out, len)) out->len += fx__utf16_to_utf8(locked, n, out->items + out->len, len, false), out->items[out->len] = 0;
        else err = FX_PLATFORM_OUT_OF_MEMORY;
        GlobalUnlock(memory);
    }
    CloseClipboard();
    return err;
}

/* The clipboard changes only with its sequence number, so the answer is kept until it does. */
bool fx__win_has_clipboard_text(void *impl) {
    win_impl *self = impl;
    DWORD seq = GetClipboardSequenceNumber();
    if (!seq || seq != self->clipboard_seq) self->clipboard_seq = seq, self->clipboard_has_text = IsClipboardFormatAvailable(CF_UNICODETEXT);
    return self->clipboard_has_text;
}
