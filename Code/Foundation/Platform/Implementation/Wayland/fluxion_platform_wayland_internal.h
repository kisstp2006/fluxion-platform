/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* What the files of the Wayland backend share. libwayland-client is opened
 * when it starts, never linked, and the protocols beyond the core are tables
 * here rather than generated code. The files:
 *   fluxion_platform_wayland.c            opening, the globals, the pump, waking it, the table
 *   fluxion_platform_wayland_protocols.c  xdg-shell and the other protocols' tables
 *   fluxion_platform_wayland_window.c     xdg toplevels: configure, title, size, state, frame
 *   fluxion_platform_wayland_input.c      the seat: its pointer and its keyboard
 *   fluxion_platform_wayland_cursor.c     the cursor theme, cursor images, locks and relative motion
 *   fluxion_platform_wayland_monitor.c    outputs, the monitors they are, and fullscreen
 *   fluxion_platform_wayland_data.c       the data device: the clipboard and dropped files
 *   fluxion_platform_wayland_egl.c        OpenGL through EGL, and a Vulkan surface */
#ifndef FLUXION_PLATFORM_WAYLAND_INTERNAL_H
#define FLUXION_PLATFORM_WAYLAND_INTERNAL_H

#include "../Linux/fluxion_platform_linux_internal.h"

/* --- libwayland-client's types ------------------------------------------------ */

typedef struct wl_proxy wl_proxy;
typedef struct wl_display wl_display;
typedef struct wl_event_queue wl_event_queue;
typedef int32_t wl_fixed;
typedef struct wl_array {
    size_t size, alloc;
    void *data;
} wl_array;
typedef union wl_argument {
    int32_t i;
    uint32_t u;
    wl_fixed f;
    const char *s;
    void *o;
    uint32_t n;
    wl_array *a;
    int32_t h;
} wl_argument;
typedef struct wl_interface wl_interface;
typedef struct wl_message {
    const char *name, *signature;
    const wl_interface **types;
} wl_message;
struct wl_interface {
    const char *name;
    int version, method_count;
    const wl_message *methods;
    int event_count;
    const wl_message *events;
};

#define WL_CLIENT(X, O)                                                                                                                    \
    X(wl_display *, wl_display_connect, (const char *))                                                                                    \
    X(void, wl_display_disconnect, (wl_display *))                                                                                         \
    X(int, wl_display_get_fd, (wl_display *))                                                                                              \
    X(int, wl_display_dispatch_pending, (wl_display *))                                                                                    \
    X(int, wl_display_flush, (wl_display *))                                                                                               \
    X(int, wl_display_roundtrip, (wl_display *))                                                                                           \
    X(int, wl_display_prepare_read, (wl_display *))                                                                                        \
    X(int, wl_display_read_events, (wl_display *))                                                                                         \
    X(void, wl_display_cancel_read, (wl_display *))                                                                                        \
    X(wl_proxy *, wl_proxy_marshal_array_flags, (wl_proxy *, uint32_t, const wl_interface *, uint32_t, uint32_t, wl_argument *))           \
    X(int, wl_proxy_add_listener, (wl_proxy *, const void *, void *))                                                                      \
    X(void, wl_proxy_destroy, (wl_proxy *))                                                                                                \
    X(uint32_t, wl_proxy_get_version, (wl_proxy *))                                                                                        \
    X(void *, wl_proxy_get_user_data, (wl_proxy *))                                                                                        \
    O(wl_event_queue *, wl_display_create_queue, (wl_display *))                                                                           \
    O(int, wl_display_roundtrip_queue, (wl_display *, wl_event_queue *))                                                                   \
    O(void, wl_proxy_set_queue, (wl_proxy *, wl_event_queue *))                                                                            \
    O(void, wl_event_queue_destroy, (wl_event_queue *))
FX_CALLS(wl_client, WL_CLIENT);

/* The core protocol's interfaces, the library's own data. */
#define WL_CORE(X)                                                                                                                         \
    X(wl_registry) X(wl_compositor) X(wl_surface) X(wl_seat) X(wl_pointer) X(wl_keyboard) X(wl_output) X(wl_region) X(wl_shm)              \
    X(wl_shm_pool) X(wl_buffer) X(wl_data_device_manager) X(wl_data_device) X(wl_data_source) X(wl_data_offer)
#define WL_CORE_MEMBER(name) const wl_interface *name;
typedef struct wl_core {
    WL_CORE(WL_CORE_MEMBER)
} wl_core;
#undef WL_CORE_MEMBER

/* libwayland-cursor's. */
typedef struct wl_cursor_theme wl_cursor_theme;
typedef struct wl_cursor_image {
    uint32_t width, height, hotspot_x, hotspot_y, delay;
} wl_cursor_image;
typedef struct wl_cursor {
    unsigned image_count;
    wl_cursor_image **images;
    char *name;
} wl_cursor;
#define WL_CURSOR(X, O)                                                                                                                    \
    X(wl_cursor_theme *, wl_cursor_theme_load, (const char *, int, wl_proxy *))                                                           \
    X(void, wl_cursor_theme_destroy, (wl_cursor_theme *))                                                                                  \
    X(wl_cursor *, wl_cursor_theme_get_cursor, (wl_cursor_theme *, const char *))                                                          \
    X(wl_proxy *, wl_cursor_image_get_buffer, (wl_cursor_image *))
FX_CALLS(wl_cursor_calls, WL_CURSOR);

/* libwayland-egl's. */
#define WL_EGL(X, O)                                                                                                                       \
    X(void *, wl_egl_window_create, (wl_proxy *, int, int))                                                                                \
    X(void, wl_egl_window_destroy, (void *))                                                                                               \
    X(void, wl_egl_window_resize, (void *, int, int, int, int))
FX_CALLS(wl_egl_calls, WL_EGL);

static inline double wl_fixed_to_double(wl_fixed value) {
    return value / 256.0;
}

/* --- Requests, by opcode -------------------------------------------------------- */

enum {
    DISPLAY_GET_REGISTRY = 1, REGISTRY_BIND = 0, COMPOSITOR_CREATE_SURFACE = 0,
    SURFACE_DESTROY = 0, SURFACE_ATTACH, SURFACE_DAMAGE, SURFACE_COMMIT = 6,
    SEAT_GET_POINTER = 0, SEAT_GET_KEYBOARD, POINTER_SET_CURSOR = 0, POINTER_RELEASE, KEYBOARD_RELEASE = 0,
    SHM_CREATE_POOL = 0, SHM_POOL_CREATE_BUFFER = 0, SHM_POOL_DESTROY, BUFFER_DESTROY = 0, SHM_FORMAT_ARGB8888 = 0, OUTPUT_RELEASE = 0,
    DATA_MANAGER_CREATE_SOURCE = 0, DATA_MANAGER_GET_DEVICE, DATA_DEVICE_SET_SELECTION = 1, DATA_DEVICE_RELEASE,
    DATA_SOURCE_OFFER = 0, DATA_SOURCE_DESTROY, DATA_OFFER_ACCEPT = 0, DATA_OFFER_RECEIVE, DATA_OFFER_DESTROY, DATA_OFFER_FINISH,
    DATA_OFFER_SET_ACTIONS, DND_ACTION_COPY = 1,
    WM_BASE_DESTROY = 0, WM_BASE_GET_XDG_SURFACE = 2, WM_BASE_PONG,
    XDG_SURFACE_DESTROY = 0, XDG_SURFACE_GET_TOPLEVEL, XDG_SURFACE_ACK_CONFIGURE = 4,
    TOPLEVEL_DESTROY = 0, TOPLEVEL_SET_TITLE = 2, TOPLEVEL_SET_APP_ID, TOPLEVEL_SET_MAX_SIZE = 7, TOPLEVEL_SET_MIN_SIZE,
    TOPLEVEL_SET_MAXIMIZED, TOPLEVEL_UNSET_MAXIMIZED, TOPLEVEL_SET_FULLSCREEN, TOPLEVEL_UNSET_FULLSCREEN, TOPLEVEL_SET_MINIMIZED,
    CONSTRAINTS_LOCK_POINTER = 1, CONSTRAINTS_CONFINE_POINTER, LOCKED_POINTER_DESTROY = 0, LIFETIME_PERSISTENT = 2,
    RELATIVE_MANAGER_GET_POINTER = 1, RELATIVE_POINTER_DESTROY = 0,
    EXPORTER_DESTROY = 0, EXPORTER_EXPORT_TOPLEVEL, EXPORTED_DESTROY = 0,
    DECORATION_MANAGER_DESTROY = 0, DECORATION_MANAGER_GET, DECORATION_DESTROY = 0, DECORATION_SET_MODE,
    DECORATION_CLIENT_SIDE = 1, DECORATION_SERVER_SIDE,
};

/* fluxion_platform_wayland_protocols.c */
extern const wl_interface wl_xdg_wm_base, wl_xdg_surface, wl_xdg_toplevel, wl_pointer_constraints, wl_locked_pointer,
    wl_confined_pointer, wl_relative_manager, wl_relative_pointer, wl_exporter, wl_exported, wl_decoration_manager, wl_decoration;

/* --- The backend -------------------------------------------------------------- */

typedef struct wl_window wl_window;

/* A data offer: the best text type it has (-1 none), and whether it has files. */
typedef struct wl_offer {
    wl_proxy *proxy;
    int text;
    bool files;
} wl_offer;

typedef struct wl_out {
    wl_proxy *proxy;
    uint32_t global;
    struct wl_impl *impl;
    int32_t x, y, scale;
    uint32_t physical_width_mm, physical_height_mm;
    fx_platform_video_mode current;
    fx__mode_list modes;
    char name[64];
    bool ready;
} wl_out;

/* A picture the compositor reads from shared memory. */
typedef struct wl_shm_picture {
    wl_proxy *buffer, *pool;
    void *memory;
    size_t bytes;
    int32_t width, height, hot_x, hot_y;
} wl_shm_picture;

typedef struct wl_impl {
    fx_platform_context *ctx;
    fx_dyn_handle lib, cursor_lib, egl_window_lib;
    wl_client w;
    wl_core core;
    wl_display *display;
    wl_proxy *registry, *compositor, *wm_base, *seat, *pointer, *keyboard, *shm, *constraints, *relative_manager;
    wl_proxy *data_manager, *data_device, *exporter, *exported, *decoration_manager;
    int wake[2];
    /* Input. */
    uint32_t enter_serial, input_serial, mods, double_click_ms;
    fx__clicks clicks;
    wl_window *pointer_focus, *keyboard_focus;
    linux_xkb *xkb;
    linux_gamepads *pads;
    /* The cursor. */
    wl_cursor_calls wc;
    wl_cursor_theme *theme;
    wl_proxy *cursor_surface;
    /* OpenGL. */
    fx__egl egl;
    wl_egl_calls we;
    bool egl_window_tried;
    wl_window **windows;
    size_t window_len, window_cap;
    wl_out **outputs;
    size_t output_len, output_cap;
    /* The data device: offers, the clipboard owned, a drag, a drop waiting for the pump. */
    wl_offer *new_offer, *selection_offer, *drag_offer;
    wl_proxy *source;
    fx__bytes clipboard;
    wl_window *drag_window;
    double drag_x, drag_y;
    fx__bytes dropped;
    fx_platform_window dropped_window;
    double dropped_x, dropped_y;
    bool has_dropped;
    linux_dialog *dialog;
    char export_handle[256];
} wl_impl;

struct wl_window {
    wl_proxy *surface, *xdg_surface, *toplevel, *decoration;
    fx_platform_window id;
    uint32_t width, height, pending_width, pending_height, restore_width, restore_height;
    bool configured, maximized, activated, fullscreen, resizable;
    fx__size_limits limits;
    /* The pointer. */
    double last_x, last_y;
    bool has_position, held;
    fx_platform_cursor_mode mode;
    fx_platform_cursor_shape shape;
    wl_shm_picture image;
    wl_proxy *locked, *confined, *relative;
    /* The outputs it is on, the latest last. */
    wl_proxy *entered[4];
    fx__egl_context *context;
    void *egl_window;
};

/* fluxion_platform_wayland.c */
void wl_request(wl_impl *self, wl_proxy *proxy, uint32_t opcode, wl_argument *args);
void wl_destroy_request(wl_impl *self, wl_proxy *proxy, uint32_t opcode);
wl_proxy *wl_construct(wl_impl *self, wl_proxy *proxy, uint32_t opcode, const wl_interface *interface, uint32_t version, wl_argument *args);
void wl_flush(wl_impl *self);
/* The window of a surface, or of an xdg_surface or toplevel: NULL when it is not one of these. */
wl_window *wl_window_of(wl_impl *self, const wl_proxy *proxy);
void wl_push(wl_impl *self, fx_platform_event e);
void wl_push_state(wl_impl *self, fx_platform_event_kind kind, fx_platform_window id, bool value);

/* fluxion_platform_wayland_window.c */
/* The window made width by height: its events pushed if it changed. */
void wl_apply_size(wl_impl *self, wl_window *win, uint32_t width, uint32_t height);

/* fluxion_platform_wayland_input.c */
void wl_seat_listen(wl_impl *self, wl_proxy *seat);
void wl_seat_close(wl_impl *self);

/* fluxion_platform_wayland_cursor.c */
void wl_load_cursor_theme(wl_impl *self);
/* The window's cursor shown, or hidden if its mode hides it now. */
void wl_show_cursor(wl_impl *self, wl_window *win);
void wl_release_constraint(wl_impl *self, wl_window *win);
void wl_free_picture(wl_impl *self, wl_shm_picture *picture);
void wl_cursor_close(wl_impl *self);

/* fluxion_platform_wayland_monitor.c */
void wl_add_output(wl_impl *self, uint32_t global, uint32_t version);
void wl_remove_output(wl_impl *self, uint32_t global);
void wl_surface_listen(wl_impl *self, wl_window *win);
void wl_outputs_close(wl_impl *self);

/* fluxion_platform_wayland_data.c */
void wl_data_device_open(wl_impl *self);
/* The drop that came during dispatch, pushed. */
void wl_hand_drop(wl_impl *self);
void wl_window_data_gone(wl_impl *self, wl_window *win);
void wl_data_close(wl_impl *self);

/* fluxion_platform_wayland_egl.c */
fx_platform_error wl_attach_context(wl_impl *self, wl_window *win, const fx_platform_gl_config *gl, wl_window *share);
void wl_detach_context(wl_impl *self, wl_window *win);
void wl_egl_close(wl_impl *self);

/* The table's calls, each in the file of its part. */
#define WL_CALLS(X)                                                                                                                        \
    X(fx_platform_error, open, fx_platform_context *ctx, void **out)                                                                       \
    X(void, close, void *impl)                                                                                                             \
    X(fx_platform_error, pump, void *impl)                                                                                                 \
    X(void, wait, void *impl, int32_t timeout_ms)                                                                                          \
    X(void, post, void *impl)                                                                                                              \
    X(void, poll_gamepads, void *impl, fx_platform_gamepad pads[FX_PLATFORM_MAX_GAMEPADS])                                                 \
    X(fx_platform_error, show_dialog, void *impl, const fx__dialog_request *request)                                                       \
    X(uintptr_t, native_handle, void *impl, void *native)                                                                                  \
    X(fx_platform_error, create_window, void *impl, fx_platform_window id, const fx__window_desc *desc, void **out)                        \
    X(void, destroy_window, void *impl, void *native)                                                                                      \
    X(fx_platform_error, set_title, void *impl, void *native, const char *title)                                                           \
    X(void, size, void *impl, void *native, uint32_t out[2])                                                                               \
    X(void, content_scale, void *impl, void *native, float out[2])                                                                         \
    X(fx_platform_error, set_size, void *impl, void *native, uint32_t width, uint32_t height)                                              \
    X(fx_platform_error, set_state, void *impl, void *native, fx__window_state wanted)                                                      \
    X(bool, get_state, void *impl, void *native, fx__window_state which)                                                                   \
    X(fx_platform_error, set_size_limits, void *impl, void *native, fx__size_limits limits)                                                \
    X(fx_platform_error, set_decorated, void *impl, void *native, bool on)                                                                 \
    X(fx_platform_error, set_resizable, void *impl, void *native, bool on)                                                                 \
    X(fx_platform_error, set_cursor_mode, void *impl, void *native, fx_platform_cursor_mode mode)                                          \
    X(bool, set_raw_mouse_motion, void *impl, void *native, bool on)                                                                       \
    X(fx_platform_error, set_cursor_shape, void *impl, void *native, fx_platform_cursor_shape shape)                                       \
    X(fx_platform_error, set_cursor_image, void *impl, void *native, const fx_platform_image *image)                                       \
    X(fx_platform_error, monitors, void *impl, fx__monitor_list *out)                                                                      \
    X(fx_platform_error, monitor_modes, void *impl, const fx_platform_monitor *monitor, fx__mode_list *out)                                \
    X(ptrdiff_t, window_monitor, void *impl, void *native, const fx_platform_monitor *list, size_t count)                                  \
    X(fx_platform_error, set_fullscreen, void *impl, void *native, const fx_platform_fullscreen *wanted, const fx_platform_monitor *target) \
    X(fx_platform_error, make_current, void *impl, void *native)                                                                           \
    X(void, clear_current, void *impl)                                                                                                     \
    X(fx_platform_error, swap_buffers, void *impl, void *native)                                                                           \
    X(fx_platform_error, set_swap_interval, void *impl, void *native, int32_t interval)                                                    \
    X(fx_platform_gl_proc, get_proc_address, void *impl, void *native, const char *name)                                                   \
    X(bool, gl_config, void *impl, void *native, fx_platform_gl_config *out)                                                               \
    X(fx_platform_error, create_vulkan_surface, void *impl, void *native, uintptr_t instance, fx_platform_vk_get_instance_proc_addr get_proc, \
      const void *allocator, uint64_t *surface)                                                                                            \
    X(fx_platform_error, set_text_input, void *impl, void *native, bool on)                                                                \
    X(fx_platform_error, set_clipboard_text, void *impl, const char *text, size_t len)                                                     \
    X(fx_platform_error, clipboard_text, void *impl, fx__bytes *out)                                                                       \
    X(bool, has_clipboard_text, void *impl)

#define WL_DECLARE(ret, name, ...) ret fx__wl_##name(__VA_ARGS__);
WL_CALLS(WL_DECLARE)
#undef WL_DECLARE

#endif
