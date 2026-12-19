/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* What an event from the server becomes: a close asked for, a window
 * resized, moved, focused, iconified or maximized, a key, a button, a wheel's
 * notch, the pointer's motion - and a drag's messages, handed on. */
#include "fluxion_platform_x11_internal.h"

/* Pixels between a double click's two presses, at a scale of 1. */
#define DOUBLE_CLICK_PX 5.0

static void push(x11_impl *self, fx_platform_event e) {
    fx__push(self->ctx, &e);
}

static void push_state(x11_impl *self, fx_platform_event_kind kind, fx_platform_window id, bool value) {
    fx_platform_event e = {.kind = kind, .window = id};
    e.state.value = value;
    push(self, e);
}

static uint32_t mods_from_state(unsigned state) {
    return linux_mods(state, state);
}

static bool is_maximized(x11_impl *self, Window window) {
    long states[32];
    size_t n = x11_read_longs(self, window, self->atom.net_wm_state, XA_ATOM, states, FX_COUNT(states));
    for (size_t i = 0; i < n; i++)
        if ((Atom)states[i] == self->atom.net_wm_state_maximized_vert || (Atom)states[i] == self->atom.net_wm_state_maximized_horz) return true;
    return false;
}

static void configured(x11_impl *self, x11_window *win, const XConfigureEvent *c) {
    uint32_t width = (uint32_t)FX_MAX(c->width, 0), height = (uint32_t)FX_MAX(c->height, 0);
    if (width != win->width || height != win->height) {
        win->width = width, win->height = height;
        fx_platform_event e = {.kind = FX_PLATFORM_EVENT_FRAMEBUFFER_RESIZE, .window = win->id};
        e.size.width = width, e.size.height = height;
        push(self, e);
        e.kind = FX_PLATFORM_EVENT_RESIZE;
        e.size.width = (uint32_t)((float)width / self->scale + 0.5f), e.size.height = (uint32_t)((float)height / self->scale + 0.5f);
        push(self, e);
    }
    fx_platform_event e = {.kind = FX_PLATFORM_EVENT_MOVE, .window = win->id};
    e.position.x = c->x, e.position.y = c->y;
    push(self, e);
}

static void property_changed(x11_impl *self, x11_window *win, Atom atom) {
    if (atom == self->atom.wm_state) {
        long state;
        if (!x11_read_longs(self, win->window, atom, atom, &state, 1) || (state != IconicState && state != NormalState)) return;
        bool iconified = state == IconicState;
        if (iconified != win->iconified) win->iconified = iconified, push_state(self, FX_PLATFORM_EVENT_ICONIFY, win->id, iconified);
    } else if (atom == self->atom.net_wm_state) {
        bool maximized = is_maximized(self, win->window);
        if (maximized != win->maximized) win->maximized = maximized, push_state(self, FX_PLATFORM_EVENT_MAXIMIZE, win->id, maximized);
    }
}

static void key(x11_impl *self, x11_window *win, XKeyEvent *k, bool down) {
    uint32_t mods = mods_from_state(k->state);
    linux_push_key(self->ctx, win->id, k->detail >= 8 ? k->detail - 8 : 0, k->detail, x11_base_keysym(self, k), down, mods);
    if (down) x11_push_chars(self, win, k, mods);
}

static void button(x11_impl *self, x11_window *win, const XInputEvent *b, bool down) {
    unsigned which = b->detail;
    if (which >= 4 && which <= 7) { /* the wheels' notches, pressed only */
        if (!down) return;
        fx_platform_event e = {.kind = FX_PLATFORM_EVENT_SCROLL, .window = win->id};
        e.scroll.x = which == 6 ? -1 : which == 7 ? 1 : 0, e.scroll.y = which == 4 ? 1 : which == 5 ? -1 : 0;
        e.scroll.mods = mods_from_state(b->state);
        push(self, e);
        return;
    }
    static const int8_t buttons[10] = {-1, FX_PLATFORM_MOUSE_LEFT, FX_PLATFORM_MOUSE_MIDDLE, FX_PLATFORM_MOUSE_RIGHT, -1, -1, -1, -1,
                                       FX_PLATFORM_MOUSE_4, FX_PLATFORM_MOUSE_5};
    int at = which < FX_COUNT(buttons) ? buttons[which] : (int)which - 5; /* 10 to 12: buttons 6 to 8 */
    if (at < 0 || at > FX_PLATFORM_MOUSE_LAST) return;
    fx_platform_event e = {.kind = FX_PLATFORM_EVENT_MOUSE_BUTTON, .window = win->id};
    e.button.button = (fx_platform_mouse_button)at;
    e.button.action = down ? FX_PLATFORM_PRESS : FX_PLATFORM_RELEASE;
    e.button.mods = mods_from_state(b->state);
    e.button.x = b->x, e.button.y = b->y;
    e.button.double_click =
        down && fx__clicks_press(&self->clicks, win->id, at, e.button.x, e.button.y, (uint32_t)b->time, self->double_click_ms, DOUBLE_CLICK_PX * self->scale);
    push(self, e);
}

static void motion(x11_impl *self, x11_window *win, const XInputEvent *m) {
    double x = m->x, y = m->y;
    fx_platform_event e = {.kind = FX_PLATFORM_EVENT_CURSOR, .window = win->id};
    if (win->warping) { /* where a warp put it: no motion of the person's */
        win->warping = false;
        win->last_x = x, win->last_y = y, win->has_position = true;
        return;
    }
    if (win->mode == FX_PLATFORM_CURSOR_DISABLED) {
        e.cursor.dx = x - (double)(win->width / 2), e.cursor.dy = y - (double)(win->height / 2);
        if (!win->held || (e.cursor.dx == 0 && e.cursor.dy == 0)) return;
        x11_warp_to_centre(self, win);
        push(self, e);
        return;
    }
    e.cursor.x = x, e.cursor.y = y;
    e.cursor.dx = win->has_position ? x - win->last_x : 0, e.cursor.dy = win->has_position ? y - win->last_y : 0;
    win->last_x = x, win->last_y = y, win->has_position = true;
    push(self, e);
}

void x11_translate(x11_impl *self, XEvent *ev) {
    x11_window *win = x11_window_of(self, ev->type == ConfigureNotify ? ev->xconfigure.window : ev->xany.window);
    if (!win) return;
    switch (ev->type) {
    case ClientMessage:
        if (ev->xclient.message_type == self->atom.wm_protocols && (Atom)ev->xclient.data.l[0] == self->atom.wm_delete_window)
            push(self, (fx_platform_event){.kind = FX_PLATFORM_EVENT_CLOSE, .window = win->id});
        else x11_drag_message(self, win, &ev->xclient);
        break;
    case SelectionNotify: x11_drop_arrived(self, win, &ev->xselection); break;
    case Expose:
        if (!ev->xexpose.count) push(self, (fx_platform_event){.kind = FX_PLATFORM_EVENT_REFRESH, .window = win->id});
        break;
    case ConfigureNotify: configured(self, win, &ev->xconfigure); break;
    case FocusIn:
    case FocusOut: {
        if (ev->xfocus.mode == NotifyGrab || ev->xfocus.mode == NotifyUngrab) break;
        bool gained = ev->type == FocusIn;
        win->focused = gained;
        win->regrab = gained && !x11_hold(self, win);
        if (!gained) x11_let_go(self, win);
        push_state(self, FX_PLATFORM_EVENT_FOCUS, win->id, gained);
        break;
    }
    case PropertyNotify: property_changed(self, win, ev->xproperty.atom); break;
    case EnterNotify:
    case LeaveNotify: push_state(self, FX_PLATFORM_EVENT_CURSOR_ENTER, win->id, ev->type == EnterNotify); break;
    case KeyPress:
    case KeyRelease: key(self, win, &ev->xinput, ev->type == KeyPress); break;
    case ButtonPress:
    case ButtonRelease: button(self, win, &ev->xinput, ev->type == ButtonPress); break;
    case MotionNotify: motion(self, win, &ev->xinput); break;
    }
}
