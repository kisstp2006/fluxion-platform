/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Windows: made with an OpenGL visual when asked, titled in UTF-8, placed,
 * sized and limited through the window manager's hints, and their state -
 * maximized, above, wanting attention - asked of it by _NET_WM_STATE. */
#include "fluxion_platform_x11_internal.h"

#define WINDOW_EVENTS                                                                                                                      \
    (KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask | EnterWindowMask | LeaveWindowMask | PointerMotionMask |        \
     ExposureMask | StructureNotifyMask | FocusChangeMask | PropertyChangeMask)
#define XDND_VERSION 5
enum { STATE_REMOVE = 0, STATE_ADD = 1 };

void x11_send_state(x11_impl *self, Window window, long action, Atom first, Atom second) {
    XEvent message = {0};
    message.xclient = (XClientMessageEvent){.type = ClientMessage, .send_event = 1, .display = self->display, .window = window,
                                            .message_type = self->atom.net_wm_state, .format = 32};
    long data[5] = {action, (long)first, (long)second, 1, 0};
    memcpy(message.xclient.data.l, data, sizeof data);
    self->x.XSendEvent(self->display, self->root, 0, SubstructureRedirectMask | SubstructureNotifyMask, &message);
    self->x.XFlush(self->display);
}

size_t x11_read_longs(x11_impl *self, Window window, Atom property, Atom kind, long *into, size_t cap) {
    Atom type = 0;
    int format = 0;
    unsigned long count = 0, after = 0;
    unsigned char *data = NULL;
    if (self->x.XGetWindowProperty(self->display, window, property, 0, (long)cap, 0, kind, &type, &format, &count, &after, &data) || !data)
        return 0;
    size_t n = type == kind && format == 32 ? FX_MIN((size_t)count, cap) : 0;
    memcpy(into, data, n * sizeof *into);
    self->x.XFree(data);
    return n;
}

void x11_set_normal_hints(x11_impl *self, x11_window *win) {
    XSizeHints hints = {0};
    fx__size_limits l = win->limits;
    uint32_t least[2] = {l.min_width, l.min_height}, most[2] = {l.max_width, l.max_height};
    if (!win->resizable) least[0] = most[0] = win->width, least[1] = most[1] = win->height;
    if (least[0] || least[1]) hints.flags |= PMinSize, hints.min_width = (int)least[0], hints.min_height = (int)least[1];
    if (most[0] || most[1]) hints.flags |= PMaxSize, hints.max_width = (int)most[0], hints.max_height = (int)most[1];
    self->x.XSetWMNormalHints(self->display, win->window, &hints);
}

static void set_undecorated(x11_impl *self, Window window) {
    long hints[5] = {2, 0, 0, 0, 0}; /* flags: decorations; decorations: none */
    self->x.XChangeProperty(self->display, window, self->atom.motif_wm_hints, self->atom.motif_wm_hints, 32, PropModeReplace, hints, 5);
}

static fx_platform_error set_title(x11_impl *self, Window window, const char *title) {
    self->x.XChangeProperty(self->display, window, self->atom.net_wm_name, self->atom.utf8_string, 8, PropModeReplace, title, (int)strlen(title));
    self->x.XStoreName(self->display, window, title);
    self->x.XFlush(self->display);
    return FX_PLATFORM_OK;
}

static Window make_window(x11_impl *self, const fx__window_desc *desc, x11_window *win, GLXFBConfig *fb) {
    unsigned width = FX_MAX(desc->width, 1u), height = FX_MAX(desc->height, 1u);
    if (!desc->gl) {
        unsigned long black = self->x.XBlackPixel(self->display, self->screen);
        return self->x.XCreateSimpleWindow(self->display, self->root, 0, 0, width, height, 0, black, black);
    }
    XVisualInfo *visual;
    if (x11_choose_visual(self, desc->gl, fb, &visual)) return 0;
    Window window = 0;
    win->colormap = self->x.XCreateColormap(self->display, self->root, visual->visual, 0);
    if (win->colormap) {
        XSetWindowAttributes attributes = {.colormap = win->colormap};
        window = self->x.XCreateWindow(self->display, self->root, 0, 0, width, height, 0, visual->depth, InputOutput, visual->visual,
                                       CWBorderPixel | CWColormap, &attributes);
    }
    self->x.XFree(visual);
    return window;
}

fx_platform_error fx__x11_create_window(void *impl, fx_platform_window id, const fx__window_desc *desc, void **out) {
    x11_impl *self = impl;
    x11_window *win = calloc(1, sizeof *win);
    if (!win || !GROW(self->windows, self->window_cap, self->window_len + 1)) return free(win), FX_PLATFORM_OUT_OF_MEMORY;
    *win = (x11_window){.id = id, .impl = self, .width = desc->width, .height = desc->height, .resizable = desc->resizable};
    GLXFBConfig fb = NULL;
    if (!(win->window = make_window(self, desc, win, &fb))) {
        if (win->colormap) self->x.XFreeColormap(self->display, win->colormap);
        free(win);
        return desc->gl ? FX_PLATFORM_UNAVAILABLE : FX_PLATFORM_WINDOW_CREATION_FAILED;
    }
    fx_platform_error err = desc->gl ? x11_create_context(self, win, fb, desc->gl, desc->gl_share) : FX_PLATFORM_OK;
    if (err) {
        self->x.XDestroyWindow(self->display, win->window);
        if (win->colormap) self->x.XFreeColormap(self->display, win->colormap);
        free(win);
        return err;
    }
    Display *d = self->display;
    self->x.XSelectInput(d, win->window, WINDOW_EVENTS);
    self->x.XSetWMProtocols(d, win->window, &self->atom.wm_delete_window, 1);
    long version = XDND_VERSION;
    self->x.XChangeProperty(d, win->window, self->atom.xdnd_aware, XA_ATOM, 32, PropModeReplace, &version, 1);
    set_title(self, win->window, desc->title);
    if (!desc->resizable) x11_set_normal_hints(self, win);
    if (!desc->decorated) set_undecorated(self, win->window);
    if (desc->maximized) { /* the state it is mapped in */
        Atom both[2] = {self->atom.net_wm_state_maximized_vert, self->atom.net_wm_state_maximized_horz};
        self->x.XChangeProperty(d, win->window, self->atom.net_wm_state, XA_ATOM, 32, PropModeReplace, both, 2);
    }
    win->ic = x11_create_ic(self, win->window);
    self->windows[self->window_len++] = win;
    if (desc->visible) self->x.XMapWindow(d, win->window);
    self->x.XFlush(d);
    *out = win;
    return FX_PLATFORM_OK;
}

void fx__x11_destroy_window(void *impl, void *native) {
    x11_impl *self = impl;
    x11_window *win = native;
    linux_dialog_window_gone(self->dialog, win->id);
    if (win->ic && self->x.XDestroyIC) self->x.XDestroyIC(win->ic);
    x11_destroy_context(self, win);
    x11_let_go(self, win);
    x11_restore_crtc(self, win);
    x11_free_cursors(self, win);
    if (self->drag.target == win->window) self->drag = (x11_drag){0};
    for (size_t i = 0; i < self->window_len; i++)
        if (self->windows[i] == win) self->windows[i] = self->windows[--self->window_len];
    self->x.XDestroyWindow(self->display, win->window);
    if (win->colormap) self->x.XFreeColormap(self->display, win->colormap);
    self->x.XFlush(self->display);
    free(win);
}

fx_platform_error fx__x11_set_title(void *impl, void *native, const char *title) {
    return set_title(impl, ((x11_window *)native)->window, title);
}

void fx__x11_set_visible(void *impl, void *native, bool visible) {
    x11_impl *self = impl;
    (visible ? self->x.XMapWindow : self->x.XUnmapWindow)(self->display, ((x11_window *)native)->window);
    self->x.XFlush(self->display);
}

void fx__x11_framebuffer_size(void *impl, void *native, uint32_t out[2]) {
    (void)impl;
    out[0] = ((x11_window *)native)->width, out[1] = ((x11_window *)native)->height;
}

void fx__x11_size(void *impl, void *native, uint32_t out[2]) {
    float scale = ((x11_impl *)impl)->scale;
    fx__x11_framebuffer_size(impl, native, out);
    out[0] = (uint32_t)((float)out[0] / scale + 0.5f), out[1] = (uint32_t)((float)out[1] / scale + 0.5f);
}

void fx__x11_content_scale(void *impl, void *native, float out[2]) {
    (void)native;
    out[0] = out[1] = ((x11_impl *)impl)->scale;
}

void x11_position(x11_impl *self, x11_window *win, int out[2]) {
    Window child;
    if (!self->x.XTranslateCoordinates(self->display, win->window, self->root, 0, 0, &out[0], &out[1], &child)) out[0] = out[1] = 0;
}

void fx__x11_position(void *impl, void *native, int32_t out[2]) {
    int at[2];
    x11_position(impl, native, at);
    out[0] = at[0], out[1] = at[1];
}

fx_platform_error fx__x11_set_position(void *impl, void *native, int32_t x, int32_t y) {
    x11_impl *self = impl;
    Window window = ((x11_window *)native)->window;
    XSizeHints hints = {.flags = PPosition, .x = x, .y = y};
    self->x.XSetWMNormalHints(self->display, window, &hints);
    self->x.XMoveWindow(self->display, window, x, y);
    self->x.XFlush(self->display);
    return FX_PLATFORM_OK;
}

fx_platform_error fx__x11_set_size(void *impl, void *native, uint32_t width, uint32_t height) {
    x11_impl *self = impl;
    self->x.XResizeWindow(self->display, ((x11_window *)native)->window, FX_MAX(width, 1u), FX_MAX(height, 1u));
    self->x.XFlush(self->display);
    return FX_PLATFORM_OK;
}

fx_platform_error fx__x11_set_state(void *impl, void *native, fx__window_state wanted) {
    x11_impl *self = impl;
    Window window = ((x11_window *)native)->window;
    x11_atoms *a = &self->atom;
    switch (wanted) {
    case FX__ICONIFIED: self->x.XIconifyWindow(self->display, window, self->screen); break;
    case FX__MAXIMIZED: x11_send_state(self, window, STATE_ADD, a->net_wm_state_maximized_vert, a->net_wm_state_maximized_horz); break;
    case FX__RESTORED:
        x11_send_state(self, window, STATE_REMOVE, a->net_wm_state_maximized_vert, a->net_wm_state_maximized_horz);
        self->x.XMapWindow(self->display, window);
        break;
    case FX__FOCUSED:
        self->x.XRaiseWindow(self->display, window);
        self->x.XSetInputFocus(self->display, window, RevertToParent, 0);
        break;
    case FX__ATTENTION: x11_send_state(self, window, STATE_ADD, a->net_wm_state_demands_attention, 0); break;
    }
    self->x.XFlush(self->display);
    return FX_PLATFORM_OK;
}

bool fx__x11_get_state(void *impl, void *native, fx__window_state which) {
    x11_impl *self = impl;
    x11_window *win = native;
    Window focused;
    int revert;
    switch (which) {
    case FX__ICONIFIED: return win->iconified;
    case FX__MAXIMIZED: return win->maximized;
    case FX__RESTORED: return !win->iconified && !win->maximized;
    case FX__FOCUSED: return self->x.XGetInputFocus(self->display, &focused, &revert), focused == win->window;
    case FX__ATTENTION: return false;
    }
    return false;
}

fx_platform_error fx__x11_set_size_limits(void *impl, void *native, fx__size_limits limits) {
    x11_impl *self = impl;
    x11_window *win = native;
    win->limits = limits;
    x11_set_normal_hints(self, win);
    self->x.XFlush(self->display);
    if (win->maximized || win->iconified || win->is_fullscreen) return FX_PLATFORM_OK;
    uint32_t width = win->width, height = win->height;
    fx__clamp_size(&limits, &width, &height);
    return width != win->width || height != win->height ? fx__x11_set_size(impl, native, width, height) : FX_PLATFORM_OK;
}

fx_platform_error fx__x11_set_resizable(void *impl, void *native, bool on) {
    x11_impl *self = impl;
    ((x11_window *)native)->resizable = on;
    x11_set_normal_hints(self, native);
    self->x.XFlush(self->display);
    return FX_PLATFORM_OK;
}

fx_platform_error fx__x11_set_decorated(void *impl, void *native, bool on) {
    x11_impl *self = impl;
    Window window = ((x11_window *)native)->window;
    if (on) self->x.XDeleteProperty(self->display, window, self->atom.motif_wm_hints);
    else set_undecorated(self, window);
    self->x.XFlush(self->display);
    return FX_PLATFORM_OK;
}

fx_platform_error fx__x11_set_topmost(void *impl, void *native, bool on) {
    x11_impl *self = impl;
    if (!self->atom.net_wm_state_above) return FX_PLATFORM_UNAVAILABLE;
    x11_send_state(self, ((x11_window *)native)->window, on ? STATE_ADD : STATE_REMOVE, self->atom.net_wm_state_above, 0);
    return FX_PLATFORM_OK;
}

fx_platform_error fx__x11_set_opacity(void *impl, void *native, float opacity) {
    x11_impl *self = impl;
    Window window = ((x11_window *)native)->window;
    if (opacity >= 1) self->x.XDeleteProperty(self->display, window, self->atom.net_wm_window_opacity);
    else {
        unsigned long value = (unsigned long)((double)FX_MAX(opacity, 0.0f) * 0xFFFFFFFFu + 0.5);
        self->x.XChangeProperty(self->display, window, self->atom.net_wm_window_opacity, self->atom.cardinal, 32, PropModeReplace, &value, 1);
    }
    self->x.XFlush(self->display);
    return FX_PLATFORM_OK;
}
