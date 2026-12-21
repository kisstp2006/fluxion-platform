/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The window procedure: each message a window gets, turned into events. */
#include "fluxion_platform_win_internal.h"

#include <imm.h>
#include <shellapi.h>

#include <math.h>

/* A UTF-16 unit of WM_CHAR to a code point; a pair's first half waits for its second. */
static int32_t char_from(win_window *win, uint16_t unit) {
    if (win->pending_surrogate) {
        uint16_t high = win->pending_surrogate;
        win->pending_surrogate = 0;
        return unit >= 0xDC00 && unit <= 0xDFFF ? 0x10000 + ((high - 0xD800) << 10) + (unit - 0xDC00) : -1;
    }
    if (unit >= 0xD800 && unit <= 0xDBFF) return win->pending_surrogate = unit, -1;
    if ((unit >= 0xDC00 && unit <= 0xDFFF) || unit < 0x20 || unit == 0x7F || (unit >= 0x80 && unit < 0xA0)) return -1;
    return unit;
}

static void drop_files(win_impl *self, fx_platform_window id, HDROP drop) {
    UINT count = DragQueryFileW(drop, 0xFFFFFFFF, NULL, 0);
    char **paths = count ? fx__arena_alloc(self->ctx, count * sizeof *paths) : NULL;
    size_t kept = 0;
    for (UINT i = 0; paths && i < count; i++) {
        UINT len = DragQueryFileW(drop, i, NULL, 0);
        if (!len) continue;
        wchar_t *name = fx__arena_alloc(self->ctx, (len + 1) * sizeof *name);
        if (!name) break;
        UINT got = DragQueryFileW(drop, i, name, len + 1);
        size_t n = fx__utf16_to_utf8_len((const uint16_t *)name, got, true);
        char *path = fx__arena_alloc(self->ctx, n + 1);
        if (!path) break;
        fx__utf16_to_utf8((const uint16_t *)name, got, path, n, true);
        path[n] = 0;
        paths[kept++] = path;
    }
    POINT at = {0, 0};
    DragQueryPoint(drop, &at);
    DragFinish(drop);
    fx_platform_event e = {.kind = FX_PLATFORM_EVENT_DROP, .window = id};
    e.paths.paths = (const char *const *)paths, e.paths.count = kept, e.paths.x = at.x, e.paths.y = at.y;
    fx__win_push(self, e);
}

static bool handle(win_impl *self, win_window *win, HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam, LRESULT *result) {
    fx_platform_window id = win->id;
    *result = 0;
    switch (message) {
    case WM_TIMER:
        if (wparam != FX_WIN_UNMAXIMIZE_TIMER) return false;
        if (IsZoomed(hwnd) && !IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
        if (win->unmaximize_left) win->unmaximize_left--;
        if (!IsZoomed(hwnd) || !win->unmaximize_left) KillTimer(hwnd, FX_WIN_UNMAXIMIZE_TIMER);
        return true;
    case WM_CLOSE: fx__win_push(self, (fx_platform_event){.kind = FX_PLATFORM_EVENT_CLOSE, .window = id}); return true;
    case WM_PAINT: fx__win_push(self, (fx_platform_event){.kind = FX_PLATFORM_EVENT_REFRESH, .window = id}); return false;
    case WM_SIZE: {
        if (win->restore_to_normal && wparam != SIZE_MINIMIZED) {
            win->restore_to_normal = false;
            if (wparam == SIZE_MAXIMIZED) {
                win->unmaximize_left = FX_WIN_UNMAXIMIZE_TRIES;
                SetTimer(hwnd, FX_WIN_UNMAXIMIZE_TIMER, FX_WIN_UNMAXIMIZE_EVERY_MS, NULL);
            }
        }
        uint32_t width = (uint32_t)(lparam & 0xFFFF), height = (uint32_t)((lparam >> 16) & 0xFFFF);
        bool iconified = wparam == SIZE_MINIMIZED;
        bool maximized = wparam == SIZE_MAXIMIZED || (win->maximized && wparam != SIZE_RESTORED);
        if (iconified != win->iconified) fx__win_push_state(self, FX_PLATFORM_EVENT_ICONIFY, id, win->iconified = iconified);
        if (maximized != win->maximized) fx__win_push_state(self, FX_PLATFORM_EVENT_MAXIMIZE, id, win->maximized = maximized);
        if (win->held) fx__win_clip_to_window(win, true);
        if (iconified || (width == win->fb_width && height == win->fb_height)) return true;
        win->fb_width = width, win->fb_height = height;
        fx_platform_event e = {.kind = FX_PLATFORM_EVENT_FRAMEBUFFER_RESIZE, .window = id};
        e.size.width = width, e.size.height = height;
        fx__win_push(self, e);
        float scale[2];
        fx__win_content_scale(self, win, scale);
        e.kind = FX_PLATFORM_EVENT_RESIZE;
        e.size.width = (uint32_t)lroundf((float)width / scale[0]), e.size.height = (uint32_t)lroundf((float)height / scale[1]);
        fx__win_push(self, e);
        return true;
    }
    case WM_MOVE: {
        if (win->held) fx__win_clip_to_window(win, true);
        fx_platform_event e = {.kind = FX_PLATFORM_EVENT_MOVE, .window = id};
        e.position.x = (int16_t)(lparam & 0xFFFF), e.position.y = (int16_t)((lparam >> 16) & 0xFFFF);
        fx__win_push(self, e);
        return true;
    }
    case WM_DPICHANGED: {
        fx_platform_event e = {.kind = FX_PLATFORM_EVENT_SCALE, .window = id};
        e.scale.x = e.scale.y = (float)(wparam & 0xFFFF) / 96.0f;
        fx__win_push(self, e);
        return false;
    }
    case WM_DROPFILES: drop_files(self, id, (HDROP)wparam); return true;
    case WM_SETFOCUS:
        win->focused = true;
        if (!win->frame_click) fx__win_hold(win);
        fx__win_push_state(self, FX_PLATFORM_EVENT_FOCUS, id, true);
        return true;
    case WM_KILLFOCUS:
        win->focused = false, win->frame_click = false, self->alt_graph = false;
        fx__win_let_go(win);
        fx__win_push_state(self, FX_PLATFORM_EVENT_FOCUS, id, false);
        return true;
    case WM_MOUSEACTIVATE:
        if (((lparam >> 16) & 0xFFFF) == WM_LBUTTONDOWN && (lparam & 0xFFFF) != HTCLIENT) win->frame_click = true;
        return false;
    case WM_CAPTURECHANGED:
        if (lparam == 0 && win->frame_click) {
            win->frame_click = false;
            if (win->focused) fx__win_hold(win);
        }
        return false;
    case WM_KEYDOWN: case WM_SYSKEYDOWN: case WM_KEYUP: case WM_SYSKEYUP: {
        bool down = message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
        if (wparam == VK_CONTROL && !((lparam >> 24) & 1) && fx__win_right_alt_next()) {
            self->alt_graph = down;
            return false;
        }
        fx_platform_event e = {.kind = FX_PLATFORM_EVENT_KEY, .window = id};
        e.key.action = !down ? FX_PLATFORM_RELEASE : ((lparam >> 30) & 1) ? FX_PLATFORM_REPEAT : FX_PLATFORM_PRESS;
        e.key.scancode = fx__win_scancode(wparam, lparam);
        e.key.key = fx__win_key_from_scancode(e.key.scancode);
        e.key.virtual_key = wparam == VK_PROCESSKEY ? e.key.key : fx__virtual_from_letter(e.key.key, wparam >= 'A' && wparam <= 'Z' ? (int)wparam : 0);
        e.key.mods = fx__win_read_mods(self);
        fx__win_push(self, e);
        return false;
    }
    case WM_IME_COMPOSITION:
        if ((DWORD)lparam & GCS_COMPSTR) fx__win_read_composition(self, win);
        return false;
    case WM_IME_ENDCOMPOSITION: fx__win_set_preedit(self, win, "", 0, -1); return false;
    case WM_CHAR: {
        int32_t c = char_from(win, (uint16_t)(wparam & 0xFFFF));
        if (c >= 0) {
            fx_platform_event e = {.kind = FX_PLATFORM_EVENT_CHAR, .window = id};
            e.character.codepoint = (uint32_t)c, e.character.mods = fx__win_read_mods(self);
            fx__win_push(self, e);
        }
        return true;
    }
    case WM_SETCURSOR:
        if ((lparam & 0xFFFF) != HTCLIENT) return false;
        SetCursor(fx__win_pointer_shape(win));
        *result = 1;
        return true;
    case WM_INPUT: {
        if (win->mode != FX_PLATFORM_CURSOR_DISABLED || !win->raw_motion || !win->held) return false;
        RAWINPUT raw;
        UINT size = sizeof raw;
        UINT got = GetRawInputData((HRAWINPUT)lparam, RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER));
        if (got == 0 || got == (UINT)-1 || raw.header.dwType != RIM_TYPEMOUSE) return false;
        double dx = raw.data.mouse.lLastX, dy = raw.data.mouse.lLastY;
        if (raw.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE) {
            if (!win->has_raw_last) {
                win->raw_last_x = raw.data.mouse.lLastX, win->raw_last_y = raw.data.mouse.lLastY, win->has_raw_last = true;
                return true;
            }
            dx = raw.data.mouse.lLastX - win->raw_last_x, dy = raw.data.mouse.lLastY - win->raw_last_y;
            win->raw_last_x = raw.data.mouse.lLastX, win->raw_last_y = raw.data.mouse.lLastY;
        }
        if (dx == 0 && dy == 0) return true;
        fx_platform_event e = {.kind = FX_PLATFORM_EVENT_CURSOR, .window = id};
        e.cursor.dx = dx, e.cursor.dy = dy;
        fx__win_push(self, e);
        return true;
    }
    case WM_MOUSEMOVE: {
        double x = (int16_t)(lparam & 0xFFFF), y = (int16_t)((lparam >> 16) & 0xFFFF);
        if (!win->inside) {
            /* Windows says once that the pointer left, each time it is asked to. */
            TRACKMOUSEEVENT leave = {sizeof leave, TME_LEAVE, hwnd, 0};
            win->inside = TrackMouseEvent(&leave);
            fx__win_push_state(self, FX_PLATFORM_EVENT_CURSOR_ENTER, id, true);
        }
        fx_platform_event e = {.kind = FX_PLATFORM_EVENT_CURSOR, .window = id};
        if (win->mode == FX_PLATFORM_CURSOR_DISABLED) {
            if (!win->held || win->raw_motion) return true;
            RECT rect;
            if (!GetClientRect(win->hwnd, &rect)) return true;
            double cx = (rect.right - rect.left) / 2, cy = (rect.bottom - rect.top) / 2;
            if (x == cx && y == cy) return true;
            POINT origin = {(LONG)cx, (LONG)cy};
            if (ClientToScreen(win->hwnd, &origin)) SetCursorPos(origin.x, origin.y);
            e.cursor.dx = x - cx, e.cursor.dy = y - cy;
            fx__win_push(self, e);
            return true;
        }
        e.cursor.x = x, e.cursor.y = y;
        e.cursor.dx = win->has_position ? x - win->last_x : 0, e.cursor.dy = win->has_position ? y - win->last_y : 0;
        win->last_x = x, win->last_y = y, win->has_position = true;
        fx__win_push(self, e);
        return true;
    }
    case WM_MOUSELEAVE:
        win->inside = false;
        fx__win_push_state(self, FX_PLATFORM_EVENT_CURSOR_ENTER, id, false);
        return true;
    case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK: case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_RBUTTONDBLCLK:
    case WM_MBUTTONDOWN: case WM_MBUTTONUP: case WM_MBUTTONDBLCLK: case WM_XBUTTONDOWN: case WM_XBUTTONUP: case WM_XBUTTONDBLCLK: {
        fx_platform_event e = {.kind = FX_PLATFORM_EVENT_MOUSE_BUTTON, .window = id};
        bool x_button = message >= WM_XBUTTONDOWN;
        e.button.button = message <= WM_LBUTTONDBLCLK ? FX_PLATFORM_MOUSE_LEFT
                          : message <= WM_RBUTTONDBLCLK ? FX_PLATFORM_MOUSE_RIGHT
                          : message <= WM_MBUTTONDBLCLK ? FX_PLATFORM_MOUSE_MIDDLE
                          : ((wparam >> 16) & 0xFFFF) == 1 ? FX_PLATFORM_MOUSE_4
                                                           : FX_PLATFORM_MOUSE_5;
        e.button.double_click = message == WM_LBUTTONDBLCLK || message == WM_RBUTTONDBLCLK || message == WM_MBUTTONDBLCLK || message == WM_XBUTTONDBLCLK;
        bool down = e.button.double_click || message == WM_LBUTTONDOWN || message == WM_RBUTTONDOWN || message == WM_MBUTTONDOWN || message == WM_XBUTTONDOWN;
        /* While a button is held the window keeps the mouse, so a drag that ends outside it still ends. */
        if (down) SetCapture(hwnd);
        else if (!(wparam & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON | MK_XBUTTON1 | MK_XBUTTON2)) && GetCapture() == hwnd) ReleaseCapture();
        e.button.action = down ? FX_PLATFORM_PRESS : FX_PLATFORM_RELEASE;
        e.button.mods = fx__win_read_mods(self);
        e.button.x = (int16_t)(lparam & 0xFFFF), e.button.y = (int16_t)((lparam >> 16) & 0xFFFF);
        fx__win_push(self, e);
        *result = x_button;
        return true;
    }
    case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL: {
        double amount = (int16_t)(wparam >> 16) / 120.0;
        fx_platform_event e = {.kind = FX_PLATFORM_EVENT_SCROLL, .window = id};
        e.scroll.mods = fx__win_read_mods(self) | ((wparam & MK_CONTROL) ? FX_PLATFORM_MOD_CONTROL : 0);
        if (message == WM_MOUSEHWHEEL) e.scroll.x = amount;
        else e.scroll.y = amount;
        fx__win_push(self, e);
        return true;
    }
    case WM_GETMINMAXINFO: {
        fx__size_limits l = win->limits;
        if (!l.min_width && !l.min_height && !l.max_width && !l.max_height) return false;
        MINMAXINFO *info = (MINMAXINFO *)lparam;
        RECT frame = {0};
        AdjustWindowRectEx(&frame, win->style, FALSE, 0);
        LONG extra_x = frame.right - frame.left, extra_y = frame.bottom - frame.top;
        if (l.min_width) info->ptMinTrackSize.x = (LONG)l.min_width + extra_x;
        if (l.min_height) info->ptMinTrackSize.y = (LONG)l.min_height + extra_y;
        if (l.max_width) info->ptMaxTrackSize.x = (LONG)l.max_width + extra_x;
        if (l.max_height) info->ptMaxTrackSize.y = (LONG)l.max_height + extra_y;
        return true;
    }
    case WM_DESTROY: return true;
    default: return false;
    }
}

LRESULT CALLBACK fx__win_window_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_NCCREATE) {
        CREATESTRUCTW *create = (CREATESTRUCTW *)lparam;
        if (create->lpCreateParams) SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)create->lpCreateParams);
        return DefWindowProcW(hwnd, message, wparam, lparam);
    }
    win_window *win = (win_window *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    LRESULT result;
    if (win && handle(win->impl, win, hwnd, message, wparam, lparam, &result)) return result;
    return DefWindowProcW(hwnd, message, wparam, lparam);
}
