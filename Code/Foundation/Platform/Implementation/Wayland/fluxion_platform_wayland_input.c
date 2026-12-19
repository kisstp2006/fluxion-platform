/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The seat: its pointer - entered, moved, pressed, scrolled - and its
 * keyboard, whose keys are the kernel's codes and whose text is what xkb
 * makes of them with the keymap the compositor sends. */
#include "fluxion_platform_wayland_internal.h"

#include <sys/mman.h>
#include <unistd.h>

enum { CAPABILITY_POINTER = 1, CAPABILITY_KEYBOARD, BTN_LEFT = 0x110, AXIS_VERTICAL = 0, AXIS_HORIZONTAL, KEYMAP_XKB_V1 = 1 };

/* Pixels between a double click's two presses. */
#define DOUBLE_CLICK_PX 5.0
/* A wheel's notch, in the axis's units. */
#define NOTCH 15.0

/* --- The pointer ------------------------------------------------------------------- */

static void pointer_enter(void *data, wl_proxy *pointer, uint32_t serial, wl_proxy *surface, wl_fixed x, wl_fixed y) {
    (void)pointer;
    wl_impl *self = data;
    self->enter_serial = self->input_serial = serial;
    wl_window *win = wl_window_of(self, surface);
    if (!win) return;
    self->pointer_focus = win;
    wl_show_cursor(self, win);
    win->last_x = wl_fixed_to_double(x), win->last_y = wl_fixed_to_double(y), win->has_position = true;
    wl_push_state(self, FX_PLATFORM_EVENT_CURSOR_ENTER, win->id, true);
}

static void pointer_leave(void *data, wl_proxy *pointer, uint32_t serial, wl_proxy *surface) {
    (void)pointer, (void)serial;
    wl_impl *self = data;
    wl_window *win = wl_window_of(self, surface);
    if (!win) return;
    self->pointer_focus = NULL;
    win->has_position = false;
    wl_push_state(self, FX_PLATFORM_EVENT_CURSOR_ENTER, win->id, false);
}

static void pointer_motion(void *data, wl_proxy *pointer, uint32_t time, wl_fixed fx, wl_fixed fy) {
    (void)pointer, (void)time;
    wl_impl *self = data;
    wl_window *win = self->pointer_focus;
    if (!win || win->mode == FX_PLATFORM_CURSOR_DISABLED) return; /* relative motion says that */
    fx_platform_event e = {.kind = FX_PLATFORM_EVENT_CURSOR, .window = win->id};
    e.cursor.x = wl_fixed_to_double(fx), e.cursor.y = wl_fixed_to_double(fy);
    e.cursor.dx = win->has_position ? e.cursor.x - win->last_x : 0, e.cursor.dy = win->has_position ? e.cursor.y - win->last_y : 0;
    win->last_x = e.cursor.x, win->last_y = e.cursor.y, win->has_position = true;
    wl_push(self, e);
}

static void pointer_button(void *data, wl_proxy *pointer, uint32_t serial, uint32_t time, uint32_t button, uint32_t state) {
    (void)pointer;
    wl_impl *self = data;
    self->input_serial = serial;
    wl_window *win = self->pointer_focus;
    uint32_t at = button - BTN_LEFT; /* left, right, middle, side, extra, forward, back, task */
    if (!win || at > FX_PLATFORM_MOUSE_LAST) return;
    fx_platform_event e = {.kind = FX_PLATFORM_EVENT_MOUSE_BUTTON, .window = win->id};
    e.button.button = (fx_platform_mouse_button)at;
    e.button.action = state ? FX_PLATFORM_PRESS : FX_PLATFORM_RELEASE;
    e.button.mods = self->mods;
    e.button.x = win->last_x, e.button.y = win->last_y;
    e.button.double_click = state && fx__clicks_press(&self->clicks, win->id, (int)at, e.button.x, e.button.y, time, self->double_click_ms, DOUBLE_CLICK_PX);
    wl_push(self, e);
}

static void pointer_axis(void *data, wl_proxy *pointer, uint32_t time, uint32_t axis, wl_fixed value) {
    (void)pointer, (void)time;
    wl_impl *self = data;
    wl_window *win = self->pointer_focus;
    if (!win || axis > AXIS_HORIZONTAL) return;
    double notches = wl_fixed_to_double(value) / NOTCH;
    fx_platform_event e = {.kind = FX_PLATFORM_EVENT_SCROLL, .window = win->id};
    e.scroll.x = axis == AXIS_HORIZONTAL ? notches : 0, e.scroll.y = axis == AXIS_VERTICAL ? -notches : 0;
    e.scroll.mods = self->mods;
    wl_push(self, e);
}

static void ignore(void) {}

/* Every event to wl_seat version 5's; frame, axis source, stop and discrete need nothing. */
static const struct {
    void (*enter)(void *, wl_proxy *, uint32_t, wl_proxy *, wl_fixed, wl_fixed);
    void (*leave)(void *, wl_proxy *, uint32_t, wl_proxy *);
    void (*motion)(void *, wl_proxy *, uint32_t, wl_fixed, wl_fixed);
    void (*button)(void *, wl_proxy *, uint32_t, uint32_t, uint32_t, uint32_t);
    void (*axis)(void *, wl_proxy *, uint32_t, uint32_t, wl_fixed);
    void (*rest[4])(void);
} pointer_listener = {pointer_enter, pointer_leave, pointer_motion, pointer_button, pointer_axis, {ignore, ignore, ignore, ignore}};

/* --- The keyboard -------------------------------------------------------------------- */

static void keymap(void *data, wl_proxy *keyboard, uint32_t format, int32_t fd, uint32_t size) {
    (void)keyboard;
    wl_impl *self = data;
    if (format == KEYMAP_XKB_V1 && size && (self->xkb || (self->xkb = linux_xkb_open()))) {
        void *text = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
        if (text != MAP_FAILED) linux_xkb_set_keymap(self->xkb, text), munmap(text, size);
    }
    close(fd);
}

static void keyboard_enter(void *data, wl_proxy *keyboard, uint32_t serial, wl_proxy *surface, wl_array *keys) {
    (void)keyboard, (void)keys;
    wl_impl *self = data;
    wl_window *win = wl_window_of(self, surface);
    if (!win) return;
    self->input_serial = serial;
    self->keyboard_focus = win;
    wl_push_state(self, FX_PLATFORM_EVENT_FOCUS, win->id, true);
}

static void keyboard_leave(void *data, wl_proxy *keyboard, uint32_t serial, wl_proxy *surface) {
    (void)keyboard, (void)serial;
    wl_impl *self = data;
    wl_window *win = wl_window_of(self, surface);
    if (!win) return;
    self->keyboard_focus = NULL;
    wl_push_state(self, FX_PLATFORM_EVENT_FOCUS, win->id, false);
}

static void key(void *data, wl_proxy *keyboard, uint32_t serial, uint32_t time, uint32_t code, uint32_t state) {
    (void)keyboard, (void)time;
    wl_impl *self = data;
    self->input_serial = serial;
    wl_window *win = self->keyboard_focus;
    if (!win) return;
    linux_push_key(self->ctx, win->id, code, code, self->xkb ? linux_xkb_base_sym(self->xkb, code) : 0, state != 0, self->mods);
    char text[64];
    if (state && self->xkb) fx__push_text(self->ctx, win->id, text, linux_xkb_key_text(self->xkb, code, text), self->mods);
}

static void modifiers(void *data, wl_proxy *keyboard, uint32_t serial, uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group) {
    (void)keyboard, (void)serial;
    wl_impl *self = data;
    if (self->xkb) linux_xkb_update_mods(self->xkb, depressed, latched, locked, group);
    self->mods = linux_mods(depressed, locked);
}

static const struct {
    void (*keymap)(void *, wl_proxy *, uint32_t, int32_t, uint32_t);
    void (*enter)(void *, wl_proxy *, uint32_t, wl_proxy *, wl_array *);
    void (*leave)(void *, wl_proxy *, uint32_t, wl_proxy *);
    void (*key)(void *, wl_proxy *, uint32_t, uint32_t, uint32_t, uint32_t);
    void (*modifiers)(void *, wl_proxy *, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
    void (*repeat_info)(void);
} keyboard_listener = {keymap, keyboard_enter, keyboard_leave, key, modifiers, ignore};

/* --- The seat ------------------------------------------------------------------------- */

static wl_proxy *device(wl_impl *self, wl_proxy *seat, uint32_t opcode, const wl_interface *interface, const void *listener) {
    wl_proxy *made = wl_construct(self, seat, opcode, interface, self->w.wl_proxy_get_version(seat), &(wl_argument){.n = 0});
    if (made) self->w.wl_proxy_add_listener(made, listener, self);
    return made;
}

static void capabilities(void *data, wl_proxy *seat, uint32_t has) {
    wl_impl *self = data;
    if (has & CAPABILITY_POINTER && !self->pointer) self->pointer = device(self, seat, SEAT_GET_POINTER, self->core.wl_pointer, &pointer_listener);
    if (has & CAPABILITY_KEYBOARD && !self->keyboard) self->keyboard = device(self, seat, SEAT_GET_KEYBOARD, self->core.wl_keyboard, &keyboard_listener);
}

static const struct {
    void (*capabilities)(void *, wl_proxy *, uint32_t);
    void (*name)(void);
} seat_listener = {capabilities, ignore};

void wl_seat_listen(wl_impl *self, wl_proxy *seat) {
    self->w.wl_proxy_add_listener(seat, &seat_listener, self);
}

/* Released where the seat's version has release (3), else only forgotten. */
static void release(wl_impl *self, wl_proxy *proxy, uint32_t opcode) {
    if (!proxy) return;
    if (self->w.wl_proxy_get_version(proxy) >= 3) wl_destroy_request(self, proxy, opcode);
    else self->w.wl_proxy_destroy(proxy);
}

void wl_seat_close(wl_impl *self) {
    release(self, self->pointer, POINTER_RELEASE);
    release(self, self->keyboard, KEYBOARD_RELEASE);
    if (self->seat) self->w.wl_proxy_destroy(self->seat);
}
