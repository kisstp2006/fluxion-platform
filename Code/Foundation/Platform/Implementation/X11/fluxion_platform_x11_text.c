/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* What a key types: the input method's UTF-8 where there is one - each
 * window its own input context, composing as the method does it, the spot
 * under the caret - and XLookupString's Latin-1 where there is not. */
#include "fluxion_platform_x11_internal.h"

#define XIMPreeditNothing 0x0008L
#define XIMStatusNothing 0x0400L

void x11_open_im(x11_impl *self) {
    if (self->x.XSetLocaleModifiers) self->x.XSetLocaleModifiers("");
    if (self->x.XOpenIM) self->im = self->x.XOpenIM(self->display, NULL, NULL, NULL);
}

XIC x11_create_ic(x11_impl *self, Window window) {
    if (!self->im || !self->x.XCreateIC) return NULL;
    return self->x.XCreateIC(self->im, "inputStyle", XIMPreeditNothing | XIMStatusNothing, "clientWindow", window, "focusWindow", window, (void *)NULL);
}

uint32_t x11_base_keysym(x11_impl *self, const XKeyEvent *key) {
    XKeyEvent plain = *key;
    plain.state &= 0x6000; /* the layout group, nothing held */
    KeySym sym = 0;
    char buf[8];
    self->x.XLookupString(&plain, buf, sizeof buf, &sym, NULL);
    return sym <= UINT32_MAX ? (uint32_t)sym : 0;
}

void x11_push_chars(x11_impl *self, x11_window *win, XKeyEvent *key, uint32_t mods) {
    char buf[64];
    if (win->ic && self->x.Xutf8LookupString) {
        Status status = 0;
        int n = self->x.Xutf8LookupString(win->ic, key, buf, sizeof buf, NULL, &status);
        if ((status == XLookupChars || status == XLookupBoth) && n > 0) fx__push_text(self->ctx, win->id, buf, (size_t)n, mods);
        return;
    }
    char utf8[32];
    int n = self->x.XLookupString(key, buf, 16, NULL, NULL);
    fx__push_text(self->ctx, win->id, utf8, x11_latin1_to_utf8(buf, n > 0 ? (size_t)n : 0, utf8), mods);
}

size_t x11_latin1_to_utf8(const char *text, size_t len, char *out) {
    size_t n = 0;
    for (size_t i = 0; i < len; i++) { /* each byte its code point */
        unsigned char c = (unsigned char)text[i];
        if (c < 0x80) out[n++] = (char)c;
        else out[n++] = (char)(0xC0 | c >> 6), out[n++] = (char)(0x80 | (c & 0x3F));
    }
    return n;
}

fx_platform_error fx__x11_set_text_input(void *impl, void *native, bool on) {
    x11_impl *self = impl;
    XIC ic = ((x11_window *)native)->ic;
    void (*set)(XIC) = on ? self->x.XSetICFocus : self->x.XUnsetICFocus;
    if (!ic || !set) return FX_PLATFORM_UNAVAILABLE;
    set(ic);
    return FX_PLATFORM_OK;
}

fx_platform_error fx__x11_set_text_input_area(void *impl, void *native, int32_t x, int32_t y, uint32_t width, uint32_t height) {
    (void)width;
    x11_impl *self = impl;
    XIC ic = ((x11_window *)native)->ic;
    if (!ic || !self->x.XVaCreateNestedList || !self->x.XSetICValues) return FX_PLATFORM_UNAVAILABLE;
    XPoint spot = {(short)x, (short)(y + (int32_t)height)};
    void *list = self->x.XVaCreateNestedList(0, "spotLocation", &spot, (void *)NULL);
    if (!list) return FX_PLATFORM_UNAVAILABLE;
    char *failed = self->x.XSetICValues(ic, "preeditAttributes", list, (void *)NULL);
    self->x.XFree(list);
    return failed ? FX_PLATFORM_UNAVAILABLE : FX_PLATFORM_OK;
}
