/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Windows: a wl_surface made an xdg toplevel. The compositor proposes a
 * size and a state in configure; the size is taken as the xdg_surface's
 * configure is acknowledged, and a size of 0 leaves the window's own. Where
 * it is on the desktop a client is never told, nor may it say. */
#include "fluxion_platform_wayland_internal.h"

enum { STATE_MAXIMIZED = 1, STATE_FULLSCREEN, STATE_ACTIVATED = 4 };

void wl_apply_size(wl_impl *self, wl_window *win, uint32_t width, uint32_t height) {
    win->pending_width = width, win->pending_height = height;
    if (width == win->width && height == win->height) return;
    win->width = width, win->height = height;
    fx_platform_event e = {.kind = FX_PLATFORM_EVENT_FRAMEBUFFER_RESIZE, .window = win->id};
    e.size.width = width, e.size.height = height;
    wl_push(self, e);
    e.kind = FX_PLATFORM_EVENT_RESIZE;
    wl_push(self, e);
}

static void surface_configure(void *data, wl_proxy *xdg_surface, uint32_t serial) {
    wl_impl *self = data;
    wl_request(self, xdg_surface, XDG_SURFACE_ACK_CONFIGURE, &(wl_argument){.u = serial});
    wl_window *win = wl_window_of(self, xdg_surface);
    if (!win) return;
    win->configured = true;
    if (win->pending_width && win->pending_height) wl_apply_size(self, win, win->pending_width, win->pending_height);
}

static const struct {
    void (*configure)(void *, wl_proxy *, uint32_t);
} xdg_surface_listener = {surface_configure};

static void toplevel_configure(void *data, wl_proxy *toplevel, int32_t width, int32_t height, wl_array *states) {
    wl_impl *self = data;
    wl_window *win = wl_window_of(self, toplevel);
    if (!win) return;
    bool was_fullscreen = win->fullscreen, was_maximized = win->maximized;
    win->maximized = win->activated = win->fullscreen = false;
    for (const uint32_t *s = states->data, *end = s + states->size / sizeof *s; s && s < end; s++) {
        win->maximized |= *s == STATE_MAXIMIZED;
        win->fullscreen |= *s == STATE_FULLSCREEN;
        win->activated |= *s == STATE_ACTIVATED;
    }
    if (was_fullscreen && !win->fullscreen && win->restore_width) { /* back at the size it had */
        win->pending_width = win->restore_width, win->pending_height = win->restore_height;
        win->restore_width = win->restore_height = 0;
    } else if (width > 0 && height > 0) win->pending_width = (uint32_t)width, win->pending_height = (uint32_t)height;
    else win->pending_width = win->width, win->pending_height = win->height;
    if (win->maximized != was_maximized) wl_push_state(self, FX_PLATFORM_EVENT_MAXIMIZE, win->id, win->maximized);
}

static void toplevel_close(void *data, wl_proxy *toplevel) {
    wl_impl *self = data;
    wl_window *win = wl_window_of(self, toplevel);
    if (win) wl_push(self, (fx_platform_event){.kind = FX_PLATFORM_EVENT_CLOSE, .window = win->id});
}

static const struct {
    void (*configure)(void *, wl_proxy *, int32_t, int32_t, wl_array *);
    void (*close)(void *, wl_proxy *);
} toplevel_listener = {toplevel_configure, toplevel_close};

/* The least and most the window may be: its limits, or its size while it may not be resized. */
static void send_size_hints(wl_impl *self, wl_window *win) {
    const fx__size_limits *l = &win->limits;
    wl_argument least[] = {{.i = (int32_t)(win->resizable ? l->min_width : win->width)}, {.i = (int32_t)(win->resizable ? l->min_height : win->height)}};
    wl_argument most[] = {{.i = (int32_t)(win->resizable ? l->max_width : win->width)}, {.i = (int32_t)(win->resizable ? l->max_height : win->height)}};
    wl_request(self, win->toplevel, TOPLEVEL_SET_MIN_SIZE, least);
    wl_request(self, win->toplevel, TOPLEVEL_SET_MAX_SIZE, most);
}

static void commit(wl_impl *self, wl_window *win) {
    wl_request(self, win->surface, SURFACE_COMMIT, NULL);
    wl_flush(self);
}

static void ask_frame(wl_impl *self, wl_window *win, bool on) {
    wl_request(self, win->decoration, DECORATION_SET_MODE, &(wl_argument){.u = on ? DECORATION_SERVER_SIDE : DECORATION_CLIENT_SIDE});
}

static void destroy_proxies(wl_impl *self, wl_window *win) {
    if (win->decoration) wl_destroy_request(self, win->decoration, DECORATION_DESTROY);
    if (win->toplevel) wl_destroy_request(self, win->toplevel, TOPLEVEL_DESTROY);
    if (win->xdg_surface) wl_destroy_request(self, win->xdg_surface, XDG_SURFACE_DESTROY);
    if (win->surface) wl_destroy_request(self, win->surface, SURFACE_DESTROY);
    wl_flush(self);
}

fx_platform_error fx__wl_create_window(void *impl, fx_platform_window id, const fx__window_desc *desc, void **out) {
    wl_impl *self = impl;
    wl_window *win = calloc(1, sizeof *win);
    if (!win || !GROW(self->windows, self->window_cap, self->window_len + 1)) return free(win), FX_PLATFORM_OUT_OF_MEMORY;
    *win = (wl_window){.id = id, .width = desc->width, .height = desc->height, .resizable = desc->resizable};
    uint32_t version = self->w.wl_proxy_get_version(self->compositor);
    win->surface = wl_construct(self, self->compositor, COMPOSITOR_CREATE_SURFACE, self->core.wl_surface, version, &(wl_argument){.n = 0});
    if (win->surface) win->xdg_surface = wl_construct(self, self->wm_base, WM_BASE_GET_XDG_SURFACE, &wl_xdg_surface, 1, (wl_argument[]){{.n = 0}, {.o = win->surface}});
    if (win->xdg_surface) win->toplevel = wl_construct(self, win->xdg_surface, XDG_SURFACE_GET_TOPLEVEL, &wl_xdg_toplevel, 1, &(wl_argument){.n = 0});
    if (!win->toplevel) {
        destroy_proxies(self, win), free(win);
        return FX_PLATFORM_WINDOW_CREATION_FAILED;
    }
    self->w.wl_proxy_add_listener(win->xdg_surface, &xdg_surface_listener, self);
    self->w.wl_proxy_add_listener(win->toplevel, &toplevel_listener, self);
    wl_surface_listen(self, win);
    self->windows[self->window_len++] = win;
    fx__wl_set_title(self, win, desc->title);
    if (!desc->resizable) send_size_hints(self, win);
    if (self->decoration_manager) {
        wl_argument args[] = {{.n = 0}, {.o = win->toplevel}};
        if ((win->decoration = wl_construct(self, self->decoration_manager, DECORATION_MANAGER_GET, &wl_decoration, 1, args))) ask_frame(self, win, desc->decorated);
    }
    if (desc->maximized) wl_request(self, win->toplevel, TOPLEVEL_SET_MAXIMIZED, NULL);
    commit(self, win);
    for (int tries = 0; !win->configured && tries < 10 && self->w.wl_display_roundtrip(self->display) >= 0; tries++) {}
    fx_platform_error err = desc->gl ? wl_attach_context(self, win, desc->gl, desc->gl_share) : FX_PLATFORM_OK;
    if (err) {
        fx__wl_destroy_window(self, win);
        return err;
    }
    *out = win;
    return FX_PLATFORM_OK;
}

void fx__wl_destroy_window(void *impl, void *native) {
    wl_impl *self = impl;
    wl_window *win = native;
    linux_dialog_window_gone(self->dialog, win->id);
    wl_release_constraint(self, win);
    wl_free_picture(self, &win->image);
    wl_detach_context(self, win);
    wl_window_data_gone(self, win);
    for (size_t i = 0; i < self->window_len; i++)
        if (self->windows[i] == win) self->windows[i] = self->windows[--self->window_len];
    if (self->pointer_focus == win) self->pointer_focus = NULL;
    if (self->keyboard_focus == win) self->keyboard_focus = NULL;
    destroy_proxies(self, win);
    free(win);
}

fx_platform_error fx__wl_set_title(void *impl, void *native, const char *title) {
    wl_impl *self = impl;
    wl_window *win = native;
    wl_request(self, win->toplevel, TOPLEVEL_SET_TITLE, &(wl_argument){.s = title});
    wl_request(self, win->toplevel, TOPLEVEL_SET_APP_ID, &(wl_argument){.s = title});
    wl_flush(self);
    return FX_PLATFORM_OK;
}

void fx__wl_size(void *impl, void *native, uint32_t out[2]) {
    (void)impl;
    wl_window *win = native;
    out[0] = win->width, out[1] = win->height;
}

void fx__wl_content_scale(void *impl, void *native, float out[2]) {
    (void)impl, (void)native;
    out[0] = out[1] = 1;
}

/* A floating window's size is the client's own: taken at once. */
fx_platform_error fx__wl_set_size(void *impl, void *native, uint32_t width, uint32_t height) {
    wl_apply_size(impl, native, FX_MAX(width, 1u), FX_MAX(height, 1u));
    return FX_PLATFORM_OK;
}

fx_platform_error fx__wl_set_state(void *impl, void *native, fx__window_state wanted) {
    static const uint32_t requests[] = {[FX__ICONIFIED] = TOPLEVEL_SET_MINIMIZED, [FX__MAXIMIZED] = TOPLEVEL_SET_MAXIMIZED,
                                        [FX__RESTORED] = TOPLEVEL_UNSET_MAXIMIZED};
    if (wanted != FX__ICONIFIED && wanted != FX__MAXIMIZED && wanted != FX__RESTORED) return FX_PLATFORM_UNAVAILABLE;
    wl_impl *self = impl;
    wl_request(self, ((wl_window *)native)->toplevel, requests[wanted], NULL);
    wl_flush(self);
    return FX_PLATFORM_OK;
}

bool fx__wl_get_state(void *impl, void *native, fx__window_state which) {
    (void)impl;
    wl_window *win = native;
    return which == FX__MAXIMIZED ? win->maximized : which == FX__FOCUSED ? win->activated : which == FX__RESTORED && !win->maximized;
}

fx_platform_error fx__wl_set_size_limits(void *impl, void *native, fx__size_limits limits) {
    wl_impl *self = impl;
    wl_window *win = native;
    win->limits = limits;
    send_size_hints(self, win);
    commit(self, win);
    if (win->maximized || win->fullscreen) return FX_PLATFORM_OK;
    uint32_t width = win->width, height = win->height;
    fx__clamp_size(&limits, &width, &height);
    wl_apply_size(self, win, width, height);
    return FX_PLATFORM_OK;
}

fx_platform_error fx__wl_set_resizable(void *impl, void *native, bool on) {
    wl_window *win = native;
    win->resizable = on;
    send_size_hints(impl, win);
    commit(impl, win);
    return FX_PLATFORM_OK;
}

fx_platform_error fx__wl_set_decorated(void *impl, void *native, bool on) {
    wl_window *win = native;
    if (!win->decoration) return FX_PLATFORM_UNAVAILABLE;
    ask_frame(impl, win, on);
    commit(impl, win);
    return FX_PLATFORM_OK;
}

/* Text comes from the keyboard's keymap whether asked for or not. */
fx_platform_error fx__wl_set_text_input(void *impl, void *native, bool on) {
    (void)impl, (void)native, (void)on;
    return FX_PLATFORM_OK;
}
