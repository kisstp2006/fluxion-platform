/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Text input through IMM32: turning it on and off, where its window goes, and
 * the composition read as the preedit. */
#include "fluxion_platform_win_internal.h"

#include <imm.h>

fx_platform_error fx__win_set_text_input(void *impl, void *native, bool on) {
    win_impl *self = impl;
    if (!ImmAssociateContextEx(((win_window *)native)->hwnd, NULL, on ? IACE_DEFAULT : 0)) return FX_PLATFORM_UNAVAILABLE;
    if (!on) self->ctx->preedit = (fx_platform_preedit){.cursor_begin = -1, .cursor_end = -1};
    return FX_PLATFORM_OK;
}

fx_platform_error fx__win_set_text_input_area(void *impl, void *native, int32_t x, int32_t y, uint32_t width, uint32_t height) {
    (void)impl;
    HWND hwnd = ((win_window *)native)->hwnd;
    HIMC context = ImmGetContext(hwnd);
    if (!context) return FX_PLATFORM_UNAVAILABLE;
    COMPOSITIONFORM form = {CFS_POINT, {x, y}, {0}};
    ImmSetCompositionWindow(context, &form);
    CANDIDATEFORM candidates = {0, CFS_EXCLUDE, {x, y}, {x, y, x + (LONG)width, y + (LONG)height}};
    ImmSetCandidateWindow(context, &candidates);
    ImmReleaseContext(hwnd, context);
    return FX_PLATFORM_OK;
}

void fx__win_set_preedit(win_impl *self, win_window *win, const char *text, size_t len, int32_t caret) {
    fx_platform_preedit *p = &self->ctx->preedit;
    len = fx__utf8_truncate(text, len, sizeof p->text - 1);
    memcpy(p->text, text, len);
    p->text[len] = 0, p->len = len;
    p->cursor_begin = p->cursor_end = caret < 0 ? -1 : FX_MIN(caret, (int32_t)len);
    fx__win_push(self, (fx_platform_event){.kind = FX_PLATFORM_EVENT_PREEDIT, .window = win->id});
}

void fx__win_read_composition(win_impl *self, win_window *win) {
    HIMC context = ImmGetContext(win->hwnd);
    if (!context) return;
    wchar_t units[255];
    LONG bytes = ImmGetCompositionStringW(context, GCS_COMPSTR, units, sizeof units);
    if (bytes <= 0) {
        ImmReleaseContext(win->hwnd, context);
        fx__win_set_preedit(self, win, "", 0, -1);
        return;
    }
    size_t count = (size_t)bytes / 2;
    LONG caret_units = ImmGetCompositionStringW(context, GCS_CURSORPOS, NULL, 0);
    ImmReleaseContext(win->hwnd, context);
    char utf8[255 * 3];
    size_t len = fx__utf16_to_utf8((const uint16_t *)units, count, utf8, sizeof utf8, false);
    int32_t caret = caret_units < 0 ? -1 : (int32_t)fx__utf16_to_utf8_len((const uint16_t *)units, FX_MIN((size_t)caret_units, count), false);
    fx__win_set_preedit(self, win, utf8, len, caret);
}
