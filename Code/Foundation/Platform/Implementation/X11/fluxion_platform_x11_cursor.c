/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The pointer: the cursor font's shapes, an image through Xcursor, a blank
 * one for the modes that hide it, and the grab that keeps it in a window -
 * taken while the window has focus and given back when it loses it. And the
 * window's icon, _NET_WM_ICON's ARGB words. */
#include "fluxion_platform_x11_internal.h"

enum { XC_X_CURSOR = 0, XC_CROSSHAIR = 34, XC_FLEUR = 52, XC_HAND1 = 58, XC_HAND2 = 60, XC_LEFT_PTR = 68, XC_QUESTION_ARROW = 92,
       XC_SB_H_DOUBLE_ARROW = 108, XC_SB_V_DOUBLE_ARROW = 116, XC_WATCH = 150, XC_XTERM = 152 };

static const fx_dyn_field xcursor_fields[] = FX_CALL_FIELDS(X11_XCURSOR);

static Cursor blank_cursor(x11_impl *self, Window window) {
    static const char empty[1] = {0};
    Pixmap pixmap = self->x.XCreateBitmapFromData(self->display, window, empty, 1, 1);
    if (!pixmap) return 0;
    XColor black = {0};
    Cursor made = self->x.XCreatePixmapCursor(self->display, pixmap, pixmap, &black, &black, 0, 0);
    self->x.XFreePixmap(self->display, pixmap);
    return made;
}

static void apply_cursor(x11_impl *self, x11_window *win) {
    if (fx__pointer_hidden(win->mode, win->held)) {
        if (!win->blank) win->blank = blank_cursor(self, win->window);
        if (win->blank) self->x.XDefineCursor(self->display, win->window, win->blank);
    } else if (win->image || win->shape) self->x.XDefineCursor(self->display, win->window, win->image ? win->image : win->shape);
    else self->x.XUndefineCursor(self->display, win->window);
    self->x.XFlush(self->display);
}

void x11_free_cursors(x11_impl *self, x11_window *win) {
    Cursor all[3] = {win->shape, win->blank, win->image};
    for (int i = 0; i < 3; i++)
        if (all[i]) self->x.XFreeCursor(self->display, all[i]);
}

void x11_warp_to_centre(x11_impl *self, x11_window *win) {
    win->warping = true;
    self->x.XWarpPointer(self->display, 0, win->window, 0, 0, 0, 0, (int)(win->width / 2), (int)(win->height / 2));
    self->x.XFlush(self->display);
}

bool x11_hold(x11_impl *self, x11_window *win) {
    if (win->held || !fx__mode_confines(win->mode)) return true;
    if (win->mode == FX_PLATFORM_CURSOR_DISABLED) win->saved_x = (int)win->last_x, win->saved_y = (int)win->last_y;
    bool hides = fx__mode_hides(win->mode);
    if (hides && !win->blank) win->blank = blank_cursor(self, win->window);
    if (self->x.XGrabPointer(self->display, win->window, 0, ButtonPressMask | ButtonReleaseMask | PointerMotionMask, GrabModeAsync,
                             GrabModeAsync, win->window, hides ? win->blank : 0, 0) != GrabSuccess)
        return false;
    win->held = true;
    if (win->mode == FX_PLATFORM_CURSOR_DISABLED) x11_warp_to_centre(self, win);
    apply_cursor(self, win);
    return true;
}

void x11_let_go(x11_impl *self, x11_window *win) {
    if (!win->held) return;
    win->held = false;
    self->x.XUngrabPointer(self->display, 0);
    if (win->mode == FX_PLATFORM_CURSOR_DISABLED) self->x.XWarpPointer(self->display, 0, win->window, 0, 0, 0, 0, win->saved_x, win->saved_y);
    apply_cursor(self, win);
}

static bool has_focus(x11_impl *self, x11_window *win) {
    Window focused;
    int revert;
    self->x.XGetInputFocus(self->display, &focused, &revert);
    return focused == win->window;
}

fx_platform_error fx__x11_set_cursor_mode(void *impl, void *native, fx_platform_cursor_mode mode) {
    x11_impl *self = impl;
    x11_window *win = native;
    if (win->mode == mode) return FX_PLATFORM_OK;
    x11_let_go(self, win);
    win->mode = mode, win->regrab = false;
    fx_platform_error err = FX_PLATFORM_OK;
    if (fx__mode_confines(mode) && has_focus(self, win) && !x11_hold(self, win)) win->mode = FX_PLATFORM_CURSOR_NORMAL, err = FX_PLATFORM_UNAVAILABLE;
    apply_cursor(self, win);
    return err;
}

fx_platform_error fx__x11_set_cursor_pos(void *impl, void *native, double x, double y) {
    x11_impl *self = impl;
    x11_window *win = native;
    win->warping = true;
    self->x.XWarpPointer(self->display, 0, win->window, 0, 0, 0, 0, (int)(x < 0 ? x - 0.5 : x + 0.5), (int)(y < 0 ? y - 0.5 : y + 0.5));
    self->x.XFlush(self->display);
    win->last_x = x, win->last_y = y, win->has_position = true;
    return FX_PLATFORM_OK;
}

fx_platform_error fx__x11_set_cursor_shape(void *impl, void *native, fx_platform_cursor_shape shape) {
    static const uint8_t glyphs[] = {
        [FX_PLATFORM_CURSOR_ARROW] = XC_LEFT_PTR,           [FX_PLATFORM_CURSOR_IBEAM] = XC_XTERM,
        [FX_PLATFORM_CURSOR_CROSSHAIR] = XC_CROSSHAIR,      [FX_PLATFORM_CURSOR_POINTING_HAND] = XC_HAND2,
        [FX_PLATFORM_CURSOR_RESIZE_EW] = XC_SB_H_DOUBLE_ARROW, [FX_PLATFORM_CURSOR_RESIZE_NS] = XC_SB_V_DOUBLE_ARROW,
        [FX_PLATFORM_CURSOR_RESIZE_NWSE] = 255,             [FX_PLATFORM_CURSOR_RESIZE_NESW] = 255,
        [FX_PLATFORM_CURSOR_RESIZE_ALL] = XC_FLEUR,         [FX_PLATFORM_CURSOR_NOT_ALLOWED] = XC_X_CURSOR,
        [FX_PLATFORM_CURSOR_WAIT] = XC_WATCH,               [FX_PLATFORM_CURSOR_BUSY] = XC_WATCH,
        [FX_PLATFORM_CURSOR_HELP] = XC_QUESTION_ARROW,      [FX_PLATFORM_CURSOR_DRAG] = XC_FLEUR,
        [FX_PLATFORM_CURSOR_CAN_DROP] = XC_HAND1,           [FX_PLATFORM_CURSOR_VSPLIT] = XC_SB_V_DOUBLE_ARROW,
        [FX_PLATFORM_CURSOR_HSPLIT] = XC_SB_H_DOUBLE_ARROW,
    };
    x11_impl *self = impl;
    x11_window *win = native;
    if ((size_t)shape >= FX_COUNT(glyphs) || glyphs[shape] == 255) return FX_PLATFORM_UNAVAILABLE;
    Cursor made = self->x.XCreateFontCursor(self->display, glyphs[shape]);
    if (!made) return FX_PLATFORM_UNAVAILABLE;
    if (win->shape) self->x.XFreeCursor(self->display, win->shape);
    win->shape = made;
    apply_cursor(self, win);
    return FX_PLATFORM_OK;
}

fx_platform_error fx__x11_set_cursor_image(void *impl, void *native, const fx_platform_image *image) {
    static const char *const names[] = {"libXcursor.so.1", "libXcursor.so"};
    x11_impl *self = impl;
    x11_window *win = native;
    Cursor made = 0;
    if (image) {
        if (!self->cursor_tried) self->cursor_tried = true, self->cursor_lib = fx__bind(names, FX_COUNT(names), xcursor_fields, FX_COUNT(xcursor_fields), self->xc.procs);
        XcursorImage *holder = self->cursor_lib ? self->xc.XcursorImageCreate((int)image->width, (int)image->height) : NULL;
        if (!holder) return FX_PLATFORM_UNAVAILABLE;
        holder->xhot = image->hot_x, holder->yhot = image->hot_y;
        for (size_t i = 0, n = (size_t)image->width * image->height; i < n; i++) { /* premultiplied ARGB */
            const uint8_t *p = image->pixels + i * 4;
            uint32_t a = p[3];
            holder->pixels[i] = a << 24 | (p[0] * a / 255) << 16 | (p[1] * a / 255) << 8 | p[2] * a / 255;
        }
        made = self->xc.XcursorImageLoadCursor(self->display, holder);
        self->xc.XcursorImageDestroy(holder);
        if (!made) return FX_PLATFORM_UNAVAILABLE;
    }
    if (win->image) self->x.XFreeCursor(self->display, win->image);
    win->image = made;
    apply_cursor(self, win);
    return FX_PLATFORM_OK;
}

fx_platform_error fx__x11_set_icon(void *impl, void *native, const fx_platform_image *images, size_t count) {
    x11_impl *self = impl;
    Window window = ((x11_window *)native)->window;
    if (!count) {
        self->x.XDeleteProperty(self->display, window, self->atom.net_wm_icon);
        self->x.XFlush(self->display);
        return FX_PLATFORM_OK;
    }
    size_t words = 0;
    for (size_t i = 0; i < count; i++) words += 2 + (size_t)images[i].width * images[i].height;
    unsigned long *buffer = malloc(words * sizeof *buffer), *at = buffer;
    if (!buffer) return FX_PLATFORM_OUT_OF_MEMORY;
    for (size_t i = 0; i < count; i++) {
        *at++ = images[i].width, *at++ = images[i].height;
        for (size_t j = 0, n = (size_t)images[i].width * images[i].height; j < n; j++) {
            const uint8_t *p = images[i].pixels + j * 4;
            *at++ = (unsigned long)p[3] << 24 | (unsigned long)p[0] << 16 | (unsigned long)p[1] << 8 | p[2];
        }
    }
    self->x.XChangeProperty(self->display, window, self->atom.net_wm_icon, self->atom.cardinal, 32, PropModeReplace, buffer, (int)words);
    self->x.XFlush(self->display);
    free(buffer);
    return FX_PLATFORM_OK;
}
