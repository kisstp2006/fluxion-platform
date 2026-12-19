/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The pointer's look: a shape from the cursor theme (libwayland-cursor, at
 * 24 pixels), or a picture of the program's in shared memory, set on a
 * surface of its own as the pointer enters. And what keeps it in a window:
 * a lock with relative motion for DISABLED, a confinement otherwise. */
#include "fluxion_platform_wayland_internal.h"

#include <sys/mman.h>
#include <unistd.h>

static const fx_dyn_field cursor_fields[] = FX_CALL_FIELDS(WL_CURSOR);

void wl_load_cursor_theme(wl_impl *self) {
    static const char *const names[] = {"libwayland-cursor.so.0", "libwayland-cursor.so"};
    if (!self->shm || !(self->cursor_lib = fx__bind(names, FX_COUNT(names), cursor_fields, FX_COUNT(cursor_fields), self->wc.procs))) return;
    if (!(self->theme = self->wc.wl_cursor_theme_load(NULL, 24, self->shm))) {
        fx_dyn_close(self->cursor_lib), self->cursor_lib = NULL;
        return;
    }
    uint32_t version = self->w.wl_proxy_get_version(self->compositor);
    self->cursor_surface = wl_construct(self, self->compositor, COMPOSITOR_CREATE_SURFACE, self->core.wl_surface, version, &(wl_argument){.n = 0});
}

void wl_cursor_close(wl_impl *self) {
    if (self->cursor_surface) wl_destroy_request(self, self->cursor_surface, SURFACE_DESTROY);
    if (self->theme) self->wc.wl_cursor_theme_destroy(self->theme);
    fx_dyn_close(self->cursor_lib);
}

/* buffer on the cursor surface, the pointer's hot spot at hot_x, hot_y of it; NULL hides the pointer. */
static bool put(wl_impl *self, wl_proxy *buffer, int32_t width, int32_t height, int32_t hot_x, int32_t hot_y) {
    wl_proxy *surface = buffer ? self->cursor_surface : NULL;
    if (!self->pointer || (buffer && !surface)) return false;
    if (surface) {
        wl_request(self, surface, SURFACE_ATTACH, (wl_argument[]){{.o = buffer}, {.i = 0}, {.i = 0}});
        wl_request(self, surface, SURFACE_DAMAGE, (wl_argument[]){{.i = 0}, {.i = 0}, {.i = width}, {.i = height}});
        wl_request(self, surface, SURFACE_COMMIT, NULL);
    }
    wl_request(self, self->pointer, POINTER_SET_CURSOR, (wl_argument[]){{.u = self->enter_serial}, {.o = surface}, {.i = hot_x}, {.i = hot_y}});
    wl_flush(self);
    return true;
}

/* The theme's names for each shape, the freedesktop.org one among the older X ones. */
static const char *const theme_names[][5] = {
    [FX_PLATFORM_CURSOR_ARROW] = {"left_ptr", "default", "arrow"},
    [FX_PLATFORM_CURSOR_IBEAM] = {"xterm", "text", "ibeam"},
    [FX_PLATFORM_CURSOR_CROSSHAIR] = {"crosshair", "cross", "tcross"},
    [FX_PLATFORM_CURSOR_POINTING_HAND] = {"hand2", "pointer", "hand"},
    [FX_PLATFORM_CURSOR_RESIZE_EW] = {"sb_h_double_arrow", "ew-resize", "h_double_arrow"},
    [FX_PLATFORM_CURSOR_RESIZE_NS] = {"sb_v_double_arrow", "ns-resize", "v_double_arrow"},
    [FX_PLATFORM_CURSOR_RESIZE_NWSE] = {"bottom_right_corner", "nwse-resize", "size_fdiag", "bd_double_arrow"},
    [FX_PLATFORM_CURSOR_RESIZE_NESW] = {"bottom_left_corner", "nesw-resize", "size_bdiag", "fd_double_arrow"},
    [FX_PLATFORM_CURSOR_RESIZE_ALL] = {"fleur", "move", "all-scroll", "size_all"},
    [FX_PLATFORM_CURSOR_NOT_ALLOWED] = {"crossed_circle", "not-allowed", "forbidden", "no-drop"},
    [FX_PLATFORM_CURSOR_WAIT] = {"watch", "wait"},
    [FX_PLATFORM_CURSOR_BUSY] = {"left_ptr_watch", "progress", "half-busy"},
    [FX_PLATFORM_CURSOR_HELP] = {"question_arrow", "help", "whats_this"},
    [FX_PLATFORM_CURSOR_DRAG] = {"grabbing", "closedhand", "dnd-move", "fleur"},
    [FX_PLATFORM_CURSOR_CAN_DROP] = {"dnd-copy", "copy", "hand1"},
    [FX_PLATFORM_CURSOR_VSPLIT] = {"sb_v_double_arrow", "row-resize", "split_v"},
    [FX_PLATFORM_CURSOR_HSPLIT] = {"sb_h_double_arrow", "col-resize", "split_h"},
};

static bool put_shape(wl_impl *self, fx_platform_cursor_shape shape) {
    if (!self->theme || (size_t)shape >= FX_COUNT(theme_names)) return false;
    for (const char *const *name = theme_names[shape]; *name; name++) {
        wl_cursor *found = self->wc.wl_cursor_theme_get_cursor(self->theme, *name);
        if (!found || !found->image_count) continue;
        wl_cursor_image *image = found->images[0];
        wl_proxy *buffer = self->wc.wl_cursor_image_get_buffer(image);
        return buffer && put(self, buffer, (int32_t)image->width, (int32_t)image->height, (int32_t)image->hotspot_x, (int32_t)image->hotspot_y);
    }
    return false;
}

static bool put_cursor(wl_impl *self, wl_window *win) {
    const wl_shm_picture *p = &win->image;
    return p->buffer ? put(self, p->buffer, p->width, p->height, p->hot_x, p->hot_y) : put_shape(self, win->shape);
}

void wl_show_cursor(wl_impl *self, wl_window *win) {
    if (fx__pointer_hidden(win->mode, win->held)) put(self, NULL, 0, 0, 0, 0);
    else put_cursor(self, win);
}

fx_platform_error fx__wl_set_cursor_shape(void *impl, void *native, fx_platform_cursor_shape shape) {
    wl_window *win = native;
    win->shape = shape;
    return fx__pointer_hidden(win->mode, win->held) || put_cursor(impl, win) ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}

/* --- Pictures -------------------------------------------------------------------------- */

void wl_free_picture(wl_impl *self, wl_shm_picture *p) {
    if (!p->memory) return;
    if (p->buffer) wl_destroy_request(self, p->buffer, BUFFER_DESTROY);
    if (p->pool) wl_destroy_request(self, p->pool, SHM_POOL_DESTROY);
    munmap(p->memory, p->bytes);
    *p = (wl_shm_picture){0};
}

/* image as premultiplied ARGB in a buffer of shared memory. */
static fx_platform_error make_picture(wl_impl *self, const fx_platform_image *image, wl_shm_picture *out) {
    size_t pixels = (size_t)image->width * image->height, bytes = pixels * 4;
    int fd = self->shm && bytes ? memfd_create("fluxion-cursor", MFD_CLOEXEC) : -1;
    if (fd < 0) return FX_PLATFORM_UNAVAILABLE;
    void *memory = ftruncate(fd, (off_t)bytes) ? MAP_FAILED : mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (memory == MAP_FAILED) return close(fd), FX_PLATFORM_UNAVAILABLE;
    uint32_t *to = memory;
    for (size_t i = 0; i < pixels; i++) {
        const uint8_t *p = image->pixels + i * 4;
        uint32_t a = p[3];
        to[i] = a << 24 | (p[0] * a / 255) << 16 | (p[1] * a / 255) << 8 | p[2] * a / 255;
    }
    *out = (wl_shm_picture){.memory = memory, .bytes = bytes, .width = (int32_t)image->width, .height = (int32_t)image->height,
                            .hot_x = (int32_t)image->hot_x, .hot_y = (int32_t)image->hot_y};
    out->pool = wl_construct(self, self->shm, SHM_CREATE_POOL, self->core.wl_shm_pool, 1, (wl_argument[]){{.n = 0}, {.h = fd}, {.i = (int32_t)bytes}});
    close(fd);
    wl_argument args[] = {{.n = 0}, {.i = 0}, {.i = out->width}, {.i = out->height}, {.i = out->width * 4}, {.u = SHM_FORMAT_ARGB8888}};
    if (out->pool) out->buffer = wl_construct(self, out->pool, SHM_POOL_CREATE_BUFFER, self->core.wl_buffer, 1, args);
    if (out->buffer) return FX_PLATFORM_OK;
    wl_free_picture(self, out);
    return FX_PLATFORM_UNAVAILABLE;
}

fx_platform_error fx__wl_set_cursor_image(void *impl, void *native, const fx_platform_image *image) {
    wl_impl *self = impl;
    wl_window *win = native;
    wl_free_picture(self, &win->image);
    fx_platform_error err = image ? make_picture(self, image, &win->image) : FX_PLATFORM_OK;
    if (!err && self->pointer_focus == win) wl_show_cursor(self, win);
    return err;
}

/* --- Keeping it in the window -------------------------------------------------------- */

static wl_window *constrained(wl_impl *self, const wl_proxy *proxy) {
    for (size_t i = 0; i < self->window_len; i++)
        if (self->windows[i]->locked == proxy || self->windows[i]->confined == proxy) return self->windows[i];
    return NULL;
}

/* The lock or confinement taking hold, or letting go: the pointer hidden or shown to match. */
static void held(wl_impl *self, wl_proxy *proxy, bool now) {
    wl_window *win = constrained(self, proxy);
    if (!win) return;
    win->held = now;
    if (self->pointer_focus == win) wl_show_cursor(self, win);
}

static void taken(void *data, wl_proxy *proxy) {
    held(data, proxy, true);
}

static void let_go(void *data, wl_proxy *proxy) {
    held(data, proxy, false);
}

static const struct {
    void (*locked)(void *, wl_proxy *);
    void (*unlocked)(void *, wl_proxy *);
} constraint_listener = {taken, let_go};

/* While the pointer is locked: the motion the device made, unaccelerated. */
static void relative_motion(void *data, wl_proxy *proxy, uint32_t hi, uint32_t lo, wl_fixed dx, wl_fixed dy, wl_fixed raw_dx, wl_fixed raw_dy) {
    (void)proxy, (void)hi, (void)lo, (void)dx, (void)dy;
    wl_impl *self = data;
    wl_window *win = self->pointer_focus;
    if (!win || !win->held) return;
    fx_platform_event e = {.kind = FX_PLATFORM_EVENT_CURSOR, .window = win->id};
    e.cursor.dx = wl_fixed_to_double(raw_dx), e.cursor.dy = wl_fixed_to_double(raw_dy);
    wl_push(self, e);
}

static const struct {
    void (*relative_motion)(void *, wl_proxy *, uint32_t, uint32_t, wl_fixed, wl_fixed, wl_fixed, wl_fixed);
} relative_listener = {relative_motion};

void wl_release_constraint(wl_impl *self, wl_window *win) {
    win->held = false;
    if (win->locked) wl_destroy_request(self, win->locked, LOCKED_POINTER_DESTROY);
    if (win->confined) wl_destroy_request(self, win->confined, LOCKED_POINTER_DESTROY);
    if (win->relative) wl_destroy_request(self, win->relative, RELATIVE_POINTER_DESTROY);
    win->locked = win->confined = win->relative = NULL;
}

static wl_proxy *listened(wl_impl *self, wl_proxy *proxy, const void *listener) {
    if (proxy) self->w.wl_proxy_add_listener(proxy, listener, self);
    return proxy;
}

fx_platform_error fx__wl_set_cursor_mode(void *impl, void *native, fx_platform_cursor_mode mode) {
    wl_impl *self = impl;
    wl_window *win = native;
    if (win->mode == mode) return FX_PLATFORM_OK;
    wl_release_constraint(self, win);
    fx_platform_error err = FX_PLATFORM_OK;
    if (fx__mode_confines(mode) && (!self->constraints || !self->pointer)) mode = FX_PLATFORM_CURSOR_NORMAL, err = FX_PLATFORM_UNAVAILABLE;
    win->mode = mode;
    wl_show_cursor(self, win);
    if (fx__mode_confines(mode)) {
        wl_argument args[] = {{.n = 0}, {.o = win->surface}, {.o = self->pointer}, {.o = NULL}, {.u = LIFETIME_PERSISTENT}};
        if (mode == FX_PLATFORM_CURSOR_DISABLED) {
            win->locked = listened(self, wl_construct(self, self->constraints, CONSTRAINTS_LOCK_POINTER, &wl_locked_pointer, 1, args), &constraint_listener);
            if (self->relative_manager) {
                wl_argument rel[] = {{.n = 0}, {.o = self->pointer}};
                win->relative = listened(self, wl_construct(self, self->relative_manager, RELATIVE_MANAGER_GET_POINTER, &wl_relative_pointer, 1, rel),
                                         &relative_listener);
            }
        } else
            win->confined =
                listened(self, wl_construct(self, self->constraints, CONSTRAINTS_CONFINE_POINTER, &wl_confined_pointer, 1, args), &constraint_listener);
    }
    wl_flush(self);
    return err;
}

/* Relative motion is never accelerated. */
bool fx__wl_set_raw_mouse_motion(void *impl, void *native, bool on) {
    (void)impl, (void)native;
    return on;
}
