/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The X11 backend: the server reached through Xlib, opened when the backend
 * is; a pipe beside the connection that post writes to and wait listens on. */
#include "fluxion_platform_x11_internal.h"

#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <unistd.h>

/* The screen saver is told someone is there every this many pumps. */
#define PUMPS_PER_RESET 1200

static const fx_dyn_field xlib_fields[] = FX_CALL_FIELDS(X11_XLIB);
static const fx_dyn_field randr_fields[] = FX_CALL_FIELDS(X11_XRANDR);

x11_window *x11_window_of(x11_impl *self, Window window) {
    for (size_t i = 0; i < self->window_len; i++)
        if (self->windows[i]->window == window) return self->windows[i];
    return NULL;
}

bool x11_wait_until(x11_impl *self, uint64_t until_ms) {
    uint64_t now = fx__now_ms();
    if (now >= until_ms) return false;
    struct pollfd fd = {self->x.XConnectionNumber(self->display), POLLIN, 0};
    poll(&fd, 1, (int)(until_ms - now));
    return true;
}

/* Xft.dpi over 96, as the desktop set it; 1 without. */
static float read_scale(x11_impl *self) {
    const char *resources = self->x.XResourceManagerString(self->display);
    for (const char *line = resources; line && *line; line += strcspn(line, "\n"), line += *line == '\n') {
        float dpi;
        if (!strncmp(line, "Xft.dpi:", 8) && sscanf(line + 8, " %f", &dpi) == 1) return dpi > 0 ? dpi / 96 : 1;
    }
    return 1;
}

static void intern_atoms(x11_impl *self) {
    static const char *const names[] = {
        "WM_PROTOCOLS", "WM_DELETE_WINDOW", "WM_STATE", "_NET_WM_NAME", "UTF8_STRING", "CARDINAL", "_NET_WM_ICON", "_NET_WORKAREA",
        "_NET_WM_WINDOW_OPACITY", "_NET_WM_STATE", "_NET_WM_STATE_HIDDEN", "_NET_WM_STATE_MAXIMIZED_VERT", "_NET_WM_STATE_MAXIMIZED_HORZ",
        "_NET_WM_STATE_DEMANDS_ATTENTION", "_NET_WM_STATE_FULLSCREEN", "_NET_WM_STATE_ABOVE", "_MOTIF_WM_HINTS",
        "XdndAware", "XdndEnter", "XdndPosition", "XdndStatus", "XdndLeave", "XdndDrop", "XdndFinished", "XdndSelection", "XdndTypeList",
        "XdndActionCopy", "text/uri-list",
        "CLIPBOARD", "TARGETS", "MULTIPLE", "ATOM_PAIR", "INCR", "text/plain;charset=utf-8", "CLIPBOARD_MANAGER", "SAVE_TARGETS",
        "FLUXION_CLIPBOARD",
    };
    _Static_assert(sizeof(x11_atoms) == sizeof names / sizeof *names * sizeof(Atom), "an atom for each name");
    Atom *atoms = (Atom *)&self->atom;
    for (size_t i = 0; i < FX_COUNT(names); i++) atoms[i] = self->x.XInternAtom(self->display, names[i], 0);
}

fx_platform_error fx__x11_open(fx_platform_context *ctx, void **out) {
    static const char *const xlib_names[] = {"libX11.so.6", "libX11.so"};
    static const char *const randr_names[] = {"libXrandr.so.2", "libXrandr.so"};
    x11_impl *self = calloc(1, sizeof *self);
    if (!self) return FX_PLATFORM_OUT_OF_MEMORY;
    self->ctx = ctx, self->wake[0] = self->wake[1] = -1;
    if (!(self->lib = fx__bind(xlib_names, FX_COUNT(xlib_names), xlib_fields, FX_COUNT(xlib_fields), self->x.procs))) {
        free(self);
        return FX_PLATFORM_NO_DISPLAY;
    }
    if (!(self->display = self->x.XOpenDisplay(NULL))) {
        fx_dyn_close(self->lib), free(self);
        return FX_PLATFORM_NO_DISPLAY;
    }
    if (pipe2(self->wake, O_CLOEXEC | O_NONBLOCK)) {
        fx__x11_close(self);
        return FX_PLATFORM_CONNECTION_FAILED;
    }
    self->screen = self->x.XDefaultScreen(self->display);
    self->root = self->x.XRootWindow(self->display, self->screen);
    intern_atoms(self);
    self->scale = read_scale(self);
    self->double_click_ms = linux_double_click_time(self);
    self->clicks.button = -1;
    x11_open_im(self);
    self->pads = linux_gamepads_open();
    if ((self->randr_lib = fx__bind(randr_names, FX_COUNT(randr_names), randr_fields, FX_COUNT(randr_fields), self->xr.procs))) {
        int events, errors;
        self->has_randr = self->xr.XRRQueryExtension(self->display, &events, &errors);
    }
    *out = self;
    return FX_PLATFORM_OK;
}

void fx__x11_close(void *impl) {
    x11_impl *self = impl;
    linux_dialog_end(&self->dialog);
    x11_clipboard_close(self);
    for (int i = 0; i < 2; i++)
        if (self->wake[i] >= 0) close(self->wake[i]);
    free(self->windows);
    linux_gamepads_close(self->pads);
    if (self->im && self->x.XCloseIM) self->x.XCloseIM(self->im);
    self->x.XCloseDisplay(self->display);
    x11_gl_close(&self->gl);
    fx_dyn_close(self->randr_lib), fx_dyn_close(self->cursor_lib), fx_dyn_close(self->lib);
    free(self);
}

fx_platform_error fx__x11_pump(void *impl) {
    x11_impl *self = impl;
    if (self->keep_awake && self->pumps_awake++ % PUMPS_PER_RESET == 0) self->x.XResetScreenSaver(self->display);
    char scratch[64];
    while (read(self->wake[0], scratch, sizeof scratch) > 0) {}
    linux_dialog_pump(self->ctx, &self->dialog);
    for (int pending = self->x.XPending(self->display); pending > 0; pending--) {
        XEvent ev;
        self->x.XNextEvent(self->display, &ev);
        if (self->selection && ev.xany.window == self->selection) x11_selection_event(self, &ev);
        else if (!self->x.XFilterEvent || !self->x.XFilterEvent(&ev, 0)) x11_translate(self, &ev);
    }
    for (size_t i = 0; i < self->window_len; i++) {
        x11_window *win = self->windows[i];
        if (win->regrab && win->focused && x11_hold(self, win)) win->regrab = false;
    }
    return FX_PLATFORM_OK;
}

void fx__x11_wait(void *impl, int32_t timeout_ms) {
    x11_impl *self = impl;
    if (self->x.XPending(self->display) > 0) return;
    struct pollfd fds[2] = {{self->x.XConnectionNumber(self->display), POLLIN, 0}, {self->wake[0], POLLIN, 0}};
    poll(fds, 2, timeout_ms < 0 ? -1 : timeout_ms);
}

void fx__x11_post(void *impl) {
    ssize_t ignored = write(((x11_impl *)impl)->wake[1], "", 1);
    (void)ignored;
}

fx_platform_error fx__x11_set_keep_awake(void *impl, bool on) {
    x11_impl *self = impl;
    self->keep_awake = on, self->pumps_awake = 0;
    return FX_PLATFORM_OK;
}

void fx__x11_poll_gamepads(void *impl, fx_platform_gamepad pads[FX_PLATFORM_MAX_GAMEPADS]) {
    linux_gamepads_poll(((x11_impl *)impl)->pads, pads);
}

fx_platform_error fx__x11_show_dialog(void *impl, const fx__dialog_request *request) {
    x11_impl *self = impl;
    char parent[32] = "";
    if (request->owner) snprintf(parent, sizeof parent, "x11:%lx", ((x11_window *)request->owner)->window);
    return linux_dialog_show(&self->dialog, request, parent, self->wake[1]);
}

uintptr_t fx__x11_native_handle(void *impl, void *native) {
    (void)impl;
    return (uintptr_t)((x11_window *)native)->window;
}

#define X11_ENTRY(ret, name, ...) .name = fx__x11_##name,
const fx__backend fx__x11_backend = {
    .backend = FX_PLATFORM_BACKEND_X11,
    X11_CALLS(X11_ENTRY)
    .scroll_lines = linux_scroll_lines,
    .double_click_time = linux_double_click_time,
    .caret_blink_time = linux_caret_blink_time,
    .chosen_file = linux_chosen_file,
};
