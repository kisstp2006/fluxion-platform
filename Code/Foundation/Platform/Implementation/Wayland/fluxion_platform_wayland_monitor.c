/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Outputs as the compositor describes them - place, size, modes, scale,
 * name - and the monitors they are; which a window is on, by the outputs its
 * surface entered; and fullscreen, which only the compositor sizes: a
 * window made the size of an output, the output's mode never changed. */
#include "fluxion_platform_wayland_internal.h"

enum { MODE_CURRENT = 1 };

static void geometry(void *data, wl_proxy *proxy, int32_t x, int32_t y, int32_t width_mm, int32_t height_mm, int32_t subpixel, const char *make,
                     const char *model, int32_t transform) {
    (void)proxy, (void)subpixel, (void)transform;
    wl_out *out = data;
    out->x = x, out->y = y;
    out->physical_width_mm = (uint32_t)FX_MAX(width_mm, 0), out->physical_height_mm = (uint32_t)FX_MAX(height_mm, 0);
    const char *name = *model ? model : make;
    if (!out->name[0]) fx__set_name(out->name, sizeof out->name, name, strlen(name));
}

static void mode(void *data, wl_proxy *proxy, uint32_t flags, int32_t width, int32_t height, int32_t refresh_mhz) {
    (void)proxy;
    wl_out *out = data;
    fx_platform_video_mode m = {(uint32_t)FX_MAX(width, 0), (uint32_t)FX_MAX(height, 0), 0, (uint32_t)((FX_MAX(refresh_mhz, 0) + 500) / 1000)};
    if (flags & MODE_CURRENT) out->current = m;
    for (size_t i = 0; i < out->modes.len; i++)
        if (!memcmp(&out->modes.items[i], &m, sizeof m)) return;
    fx__mode_push(&out->modes, m);
}

static void done(void *data, wl_proxy *proxy) {
    (void)proxy;
    ((wl_out *)data)->ready = true;
}

static void scale(void *data, wl_proxy *proxy, int32_t factor) {
    (void)proxy;
    if (factor > 0) ((wl_out *)data)->scale = factor;
}

static void name(void *data, wl_proxy *proxy, const char *text) {
    (void)proxy;
    wl_out *out = data;
    fx__set_name(out->name, sizeof out->name, text, strlen(text));
}

static void description(void) {}

static const struct {
    void (*geometry)(void *, wl_proxy *, int32_t, int32_t, int32_t, int32_t, int32_t, const char *, const char *, int32_t);
    void (*mode)(void *, wl_proxy *, uint32_t, int32_t, int32_t, int32_t);
    void (*done)(void *, wl_proxy *);
    void (*scale)(void *, wl_proxy *, int32_t);
    void (*name)(void *, wl_proxy *, const char *);
    void (*description)(void);
} output_listener = {geometry, mode, done, scale, name, description};

void wl_add_output(wl_impl *self, uint32_t global, uint32_t version) {
    wl_out *out = calloc(1, sizeof *out);
    wl_argument args[] = {{.u = global}, {.s = "wl_output"}, {.u = FX_MIN(version, 4u)}, {.n = 0}};
    if (!out || !GROW(self->outputs, self->output_cap, self->output_len + 1) ||
        !(out->proxy = wl_construct(self, self->registry, REGISTRY_BIND, self->core.wl_output, FX_MIN(version, 4u), args))) {
        free(out);
        return;
    }
    out->global = global, out->impl = self, out->scale = 1;
    self->outputs[self->output_len++] = out;
    /* A listener shorter than the library's interface would be read past its end. */
    if ((size_t)self->core.wl_output->event_count <= sizeof output_listener / sizeof(void (*)(void)))
        self->w.wl_proxy_add_listener(out->proxy, &output_listener, out);
}

static void destroy_output(wl_impl *self, wl_out *out) {
    if (self->w.wl_proxy_get_version(out->proxy) >= 3) wl_destroy_request(self, out->proxy, OUTPUT_RELEASE);
    else self->w.wl_proxy_destroy(out->proxy);
    free(out->modes.items);
    free(out);
}

static void forget_output(wl_window *win, const wl_proxy *output) {
    size_t kept = FX_COUNT(win->entered);
    for (size_t i = FX_COUNT(win->entered); i-- > 0;)
        if (win->entered[i] && win->entered[i] != output) win->entered[--kept] = win->entered[i];
    memset(win->entered, 0, kept * sizeof *win->entered);
}

void wl_remove_output(wl_impl *self, uint32_t global) {
    for (size_t i = 0; i < self->output_len; i++) {
        wl_out *out = self->outputs[i];
        if (out->global != global) continue;
        for (size_t w = 0; w < self->window_len; w++) forget_output(self->windows[w], out->proxy);
        memmove(self->outputs + i, self->outputs + i + 1, (--self->output_len - i) * sizeof *self->outputs);
        destroy_output(self, out);
        return;
    }
}

void wl_outputs_close(wl_impl *self) {
    for (size_t i = 0; i < self->output_len; i++) destroy_output(self, self->outputs[i]);
    free(self->outputs);
}

/* --- The outputs a surface is on ---------------------------------------------------- */

static void surface_enter(void *data, wl_proxy *surface, wl_proxy *output) {
    wl_window *win = wl_window_of(data, surface);
    if (!win || !output) return;
    forget_output(win, output);
    memmove(win->entered, win->entered + 1, (FX_COUNT(win->entered) - 1) * sizeof *win->entered);
    win->entered[FX_COUNT(win->entered) - 1] = output;
}

static void surface_leave(void *data, wl_proxy *surface, wl_proxy *output) {
    wl_window *win = wl_window_of(data, surface);
    if (win && output) forget_output(win, output);
}

static void ignore(void) {}

static const struct {
    void (*enter)(void *, wl_proxy *, wl_proxy *);
    void (*leave)(void *, wl_proxy *, wl_proxy *);
    void (*preferred_buffer_scale)(void);
    void (*preferred_buffer_transform)(void);
} surface_listener = {surface_enter, surface_leave, ignore, ignore};

void wl_surface_listen(wl_impl *self, wl_window *win) {
    if ((size_t)self->core.wl_surface->event_count <= sizeof surface_listener / sizeof(void (*)(void)))
        self->w.wl_proxy_add_listener(win->surface, &surface_listener, self);
}

/* --- Monitors --------------------------------------------------------------------------- */

fx_platform_error fx__wl_monitors(void *impl, fx__monitor_list *list) {
    wl_impl *self = impl;
    self->w.wl_display_roundtrip(self->display);
    for (size_t i = 0; i < self->output_len; i++) {
        const wl_out *out = self->outputs[i];
        if (!out->ready) continue;
        uint32_t s = (uint32_t)out->scale;
        fx_platform_rect bounds = {out->x, out->y, out->current.width / s, out->current.height / s};
        fx_platform_monitor m = {.bounds = bounds, .work_area = bounds, .physical_width_mm = out->physical_width_mm,
                                 .physical_height_mm = out->physical_height_mm, .scale_x = (float)s, .scale_y = (float)s,
                                 .current = out->current, .primary = list->len == 0};
        memcpy(m.name, out->name, sizeof m.name);
        if (!fx__monitor_push(list, &m)) return FX_PLATFORM_OUT_OF_MEMORY;
    }
    return FX_PLATFORM_OK;
}

static wl_out *output_at(wl_impl *self, const fx_platform_monitor *monitor) {
    for (size_t i = 0; i < self->output_len; i++)
        if (self->outputs[i]->x == monitor->bounds.x && self->outputs[i]->y == monitor->bounds.y) return self->outputs[i];
    return NULL;
}

fx_platform_error fx__wl_monitor_modes(void *impl, const fx_platform_monitor *monitor, fx__mode_list *list) {
    wl_out *out = output_at(impl, monitor);
    if (!out) return fx__mode_push(list, monitor->current) ? FX_PLATFORM_OK : FX_PLATFORM_OUT_OF_MEMORY;
    for (size_t i = 0; i < out->modes.len; i++)
        if (!fx__mode_push(list, out->modes.items[i])) return FX_PLATFORM_OUT_OF_MEMORY;
    return FX_PLATFORM_OK;
}

ptrdiff_t fx__wl_window_monitor(void *impl, void *native, const fx_platform_monitor *list, size_t count) {
    wl_impl *self = impl;
    const wl_proxy *latest = ((wl_window *)native)->entered[FX_COUNT(((wl_window *)native)->entered) - 1];
    for (size_t i = 0; latest && i < self->output_len; i++) {
        if (self->outputs[i]->proxy != latest) continue;
        for (size_t m = 0; m < count; m++)
            if (list[m].bounds.x == self->outputs[i]->x && list[m].bounds.y == self->outputs[i]->y) return (ptrdiff_t)m;
    }
    return -1;
}

fx_platform_error fx__wl_set_fullscreen(void *impl, void *native, const fx_platform_fullscreen *wanted, const fx_platform_monitor *target) {
    wl_impl *self = impl;
    wl_window *win = native;
    if (wanted->kind == FX_PLATFORM_WINDOWED) {
        wl_request(self, win->toplevel, TOPLEVEL_UNSET_FULLSCREEN, NULL);
        wl_flush(self);
        if (win->restore_width) {
            uint32_t width = win->restore_width, height = win->restore_height;
            win->restore_width = win->restore_height = 0;
            wl_apply_size(self, win, width, height);
        }
        return FX_PLATFORM_OK;
    }
    wl_out *out = wanted->kind == FX_PLATFORM_BORDERLESS && target ? output_at(self, target) : NULL;
    if (!out) return FX_PLATFORM_UNAVAILABLE;
    if (!win->restore_width) win->restore_width = win->width, win->restore_height = win->height;
    wl_request(self, win->toplevel, TOPLEVEL_SET_FULLSCREEN, &(wl_argument){.o = out->proxy});
    wl_flush(self);
    return FX_PLATFORM_OK;
}
