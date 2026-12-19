/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The Wayland backend: the compositor reached through libwayland-client,
 * its globals bound as the registry names them, and a pipe beside the
 * connection that post writes to and wait listens on. */
#include "fluxion_platform_wayland_internal.h"

#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <unistd.h>

static const fx_dyn_field client_fields[] = FX_CALL_FIELDS(WL_CLIENT);

void wl_request(wl_impl *self, wl_proxy *proxy, uint32_t opcode, wl_argument *args) {
    self->w.wl_proxy_marshal_array_flags(proxy, opcode, NULL, self->w.wl_proxy_get_version(proxy), 0, args);
}

void wl_destroy_request(wl_impl *self, wl_proxy *proxy, uint32_t opcode) {
    self->w.wl_proxy_marshal_array_flags(proxy, opcode, NULL, self->w.wl_proxy_get_version(proxy), 1, NULL); /* WL_MARSHAL_FLAG_DESTROY */
}

wl_proxy *wl_construct(wl_impl *self, wl_proxy *proxy, uint32_t opcode, const wl_interface *interface, uint32_t version, wl_argument *args) {
    return self->w.wl_proxy_marshal_array_flags(proxy, opcode, interface, version, 0, args);
}

void wl_flush(wl_impl *self) {
    self->w.wl_display_flush(self->display);
}

wl_window *wl_window_of(wl_impl *self, const wl_proxy *proxy) {
    for (size_t i = 0; i < self->window_len; i++) {
        wl_window *win = self->windows[i];
        if (win->surface == proxy || win->xdg_surface == proxy || win->toplevel == proxy) return win;
    }
    return NULL;
}

void wl_push(wl_impl *self, fx_platform_event e) {
    fx__push(self->ctx, &e);
}

void wl_push_state(wl_impl *self, fx_platform_event_kind kind, fx_platform_window id, bool value) {
    fx_platform_event e = {.kind = kind, .window = id};
    e.state.value = value;
    wl_push(self, e);
}

/* --- The globals ---------------------------------------------------------------- */

static void ping(void *data, wl_proxy *base, uint32_t serial) {
    wl_request(data, base, WM_BASE_PONG, &(wl_argument){.u = serial});
}

static const struct {
    void (*ping)(void *, wl_proxy *, uint32_t);
} wm_base_listener = {ping};

static wl_proxy *bind(wl_impl *self, wl_proxy *registry, uint32_t name, const wl_interface *interface, uint32_t version) {
    wl_argument args[] = {{.u = name}, {.s = interface->name}, {.u = version}, {.n = 0}};
    return wl_construct(self, registry, REGISTRY_BIND, interface, version, args);
}

static void global(void *data, wl_proxy *registry, uint32_t name, const char *interface, uint32_t version) {
    wl_impl *self = data;
    const wl_core *core = &self->core;
#define IS(text) !strcmp(interface, text)
    if (IS("wl_compositor")) self->compositor = bind(self, registry, name, core->wl_compositor, FX_MIN(version, 4u));
    else if (IS("xdg_wm_base")) {
        if ((self->wm_base = bind(self, registry, name, &wl_xdg_wm_base, 1))) self->w.wl_proxy_add_listener(self->wm_base, &wm_base_listener, self);
    } else if (IS("wl_shm")) self->shm = bind(self, registry, name, core->wl_shm, 1);
    else if (IS("zwp_pointer_constraints_v1")) self->constraints = bind(self, registry, name, &wl_pointer_constraints, 1);
    else if (IS("zwp_relative_pointer_manager_v1")) self->relative_manager = bind(self, registry, name, &wl_relative_manager, 1);
    else if (IS("wl_output")) wl_add_output(self, name, version);
    else if (IS("wl_seat")) {
        if (!self->seat && (self->seat = bind(self, registry, name, core->wl_seat, FX_MIN(version, 5u)))) wl_seat_listen(self, self->seat);
    } else if (IS("wl_data_device_manager")) self->data_manager = bind(self, registry, name, core->wl_data_device_manager, FX_MIN(version, 3u));
    else if (IS("zxdg_exporter_v2")) self->exporter = bind(self, registry, name, &wl_exporter, 1);
    else if (IS("zxdg_decoration_manager_v1")) self->decoration_manager = bind(self, registry, name, &wl_decoration_manager, 1);
#undef IS
}

static void global_remove(void *data, wl_proxy *registry, uint32_t name) {
    (void)registry;
    wl_remove_output(data, name);
}

static const struct {
    void (*global)(void *, wl_proxy *, uint32_t, const char *, uint32_t);
    void (*global_remove)(void *, wl_proxy *, uint32_t);
} registry_listener = {global, global_remove};

static bool load_core(wl_impl *self) {
#define WL_CORE_LOAD(name) && (self->core.name = (const wl_interface *)(uintptr_t)fx_dyn_symbol(self->lib, #name "_interface"))
    return true WL_CORE(WL_CORE_LOAD);
#undef WL_CORE_LOAD
}

fx_platform_error fx__wl_open(fx_platform_context *ctx, void **out) {
    static const char *const names[] = {"libwayland-client.so.0", "libwayland-client.so"};
    wl_impl *self = calloc(1, sizeof *self);
    if (!self) return FX_PLATFORM_OUT_OF_MEMORY;
    self->ctx = ctx, self->wake[0] = self->wake[1] = -1, self->clicks.button = -1;
    if (!(self->lib = fx__bind(names, FX_COUNT(names), client_fields, FX_COUNT(client_fields), self->w.procs)) || !load_core(self) ||
        !(self->display = self->w.wl_display_connect(NULL))) {
        fx_dyn_close(self->lib), free(self);
        return FX_PLATFORM_NO_DISPLAY;
    }
    fx_platform_error err = FX_PLATFORM_CONNECTION_FAILED;
    if (!pipe2(self->wake, O_CLOEXEC | O_NONBLOCK) &&
        (self->registry = wl_construct(self, (wl_proxy *)self->display, DISPLAY_GET_REGISTRY, self->core.wl_registry, 1, &(wl_argument){.n = 0}))) {
        self->w.wl_proxy_add_listener(self->registry, &registry_listener, self);
        /* The first roundtrip names the globals, the second answers what binding them asked. */
        if (self->w.wl_display_roundtrip(self->display) >= 0 && self->w.wl_display_roundtrip(self->display) >= 0 && self->compositor &&
            self->wm_base)
            err = FX_PLATFORM_OK;
    }
    if (err) {
        fx__wl_close(self);
        return err;
    }
    self->double_click_ms = linux_double_click_time(self);
    self->pads = linux_gamepads_open();
    wl_data_device_open(self);
    wl_load_cursor_theme(self);
    *out = self;
    return FX_PLATFORM_OK;
}

void fx__wl_close(void *impl) {
    wl_impl *self = impl;
    linux_dialog_end(&self->dialog);
    if (self->exported) wl_destroy_request(self, self->exported, EXPORTED_DESTROY);
    if (self->exporter) wl_destroy_request(self, self->exporter, EXPORTER_DESTROY);
    if (self->decoration_manager) wl_destroy_request(self, self->decoration_manager, DECORATION_MANAGER_DESTROY);
    wl_cursor_close(self);
    if (self->constraints) self->w.wl_proxy_destroy(self->constraints);
    if (self->relative_manager) self->w.wl_proxy_destroy(self->relative_manager);
    if (self->shm) self->w.wl_proxy_destroy(self->shm);
    wl_data_close(self);
    wl_seat_close(self);
    if (self->wm_base) wl_destroy_request(self, self->wm_base, WM_BASE_DESTROY);
    if (self->compositor) self->w.wl_proxy_destroy(self->compositor);
    wl_outputs_close(self);
    linux_gamepads_close(self->pads);
    linux_xkb_close(self->xkb);
    wl_egl_close(self);
    if (self->registry) self->w.wl_proxy_destroy(self->registry);
    for (int i = 0; i < 2; i++)
        if (self->wake[i] >= 0) close(self->wake[i]);
    free(self->windows);
    self->w.wl_display_disconnect(self->display);
    fx_dyn_close(self->lib);
    free(self);
}

/* --- The pump --------------------------------------------------------------------- */

static bool readable(int fd, int timeout_ms) {
    struct pollfd p = {fd, POLLIN, 0};
    return poll(&p, 1, timeout_ms) > 0;
}

fx_platform_error fx__wl_pump(void *impl) {
    wl_impl *self = impl;
    wl_client *w = &self->w;
    char scratch[64];
    while (read(self->wake[0], scratch, sizeof scratch) > 0) {}
    linux_dialog_pump(self->ctx, &self->dialog);
    w->wl_display_dispatch_pending(self->display);
    wl_flush(self);
    while (w->wl_display_prepare_read(self->display)) w->wl_display_dispatch_pending(self->display);
    if (readable(w->wl_display_get_fd(self->display), 0)) {
        w->wl_display_read_events(self->display);
        w->wl_display_dispatch_pending(self->display);
    } else w->wl_display_cancel_read(self->display);
    wl_hand_drop(self);
    return FX_PLATFORM_OK;
}

void fx__wl_wait(void *impl, int32_t timeout_ms) {
    wl_impl *self = impl;
    wl_flush(self);
    struct pollfd fds[2] = {{self->w.wl_display_get_fd(self->display), POLLIN, 0}, {self->wake[0], POLLIN, 0}};
    poll(fds, 2, timeout_ms < 0 ? -1 : timeout_ms);
}

void fx__wl_post(void *impl) {
    ssize_t ignored = write(((wl_impl *)impl)->wake[1], "", 1);
    (void)ignored;
}

void fx__wl_poll_gamepads(void *impl, fx_platform_gamepad pads[FX_PLATFORM_MAX_GAMEPADS]) {
    linux_gamepads_poll(((wl_impl *)impl)->pads, pads);
}

uintptr_t fx__wl_native_handle(void *impl, void *native) {
    (void)impl;
    return (uintptr_t)((wl_window *)native)->surface;
}

/* --- The dialog's parent ------------------------------------------------------------ */

static void exported_handle(void *data, wl_proxy *exported, const char *handle) {
    (void)exported;
    wl_impl *self = data;
    size_t len = strlen(handle);
    if (len + sizeof "wayland:" <= sizeof self->export_handle) memcpy(self->export_handle, "wayland:", 8), memcpy(self->export_handle + 8, handle, len + 1);
}

static const struct {
    void (*handle)(void *, wl_proxy *, const char *);
} exported_listener = {exported_handle};

/* The window's xdg-foreign handle, asked on a queue of its own so nothing
 * else is dispatched meanwhile: "wayland:<handle>", or "" without one. */
static const char *export_window(wl_impl *self, wl_window *win) {
    wl_client *w = &self->w;
    self->export_handle[0] = 0;
    if (self->exported) wl_destroy_request(self, self->exported, EXPORTED_DESTROY), self->exported = NULL;
    wl_event_queue *queue = self->exporter && w->wl_display_create_queue && w->wl_display_roundtrip_queue && w->wl_proxy_set_queue &&
                                    w->wl_event_queue_destroy
                                ? w->wl_display_create_queue(self->display)
                                : NULL;
    if (!queue) return "";
    wl_argument args[] = {{.n = 0}, {.o = win->surface}};
    wl_proxy *exported = wl_construct(self, self->exporter, EXPORTER_EXPORT_TOPLEVEL, &wl_exported, 1, args);
    if (exported) {
        w->wl_proxy_set_queue(exported, queue);
        w->wl_proxy_add_listener(exported, &exported_listener, self);
        if (w->wl_display_roundtrip_queue(self->display, queue) < 0 || !self->export_handle[0])
            wl_destroy_request(self, exported, EXPORTED_DESTROY), self->export_handle[0] = 0;
        else w->wl_proxy_set_queue(exported, NULL), self->exported = exported;
    }
    w->wl_event_queue_destroy(queue);
    return self->export_handle;
}

fx_platform_error fx__wl_show_dialog(void *impl, const fx__dialog_request *request) {
    wl_impl *self = impl;
    if (self->dialog) return FX_PLATFORM_UNAVAILABLE; /* before exporting for one */
    return linux_dialog_show(&self->dialog, request, request->owner ? export_window(self, request->owner) : "", self->wake[1]);
}

#define WL_ENTRY(ret, name, ...) .name = fx__wl_##name,
const fx__backend fx__wayland_backend = {
    .backend = FX_PLATFORM_BACKEND_WAYLAND,
    WL_CALLS(WL_ENTRY)
    .framebuffer_size = fx__wl_size,
    .scroll_lines = linux_scroll_lines,
    .double_click_time = linux_double_click_time,
    .caret_blink_time = linux_caret_blink_time,
    .chosen_file = linux_chosen_file,
};
