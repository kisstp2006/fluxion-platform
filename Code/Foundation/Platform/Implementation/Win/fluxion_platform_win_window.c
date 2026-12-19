/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Windows: making them, their size, place, state and frame, and the user's
 * settings that go with them. */
#include "fluxion_platform_win_internal.h"

#include <shellapi.h>

#include <math.h>

#define FRAME_BITS (WS_POPUP | WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_THICKFRAME | WS_MAXIMIZEBOX)

static DWORD frame_style(bool decorated, bool resizable) {
    if (!decorated) return WS_POPUP;
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    if (resizable) style |= WS_THICKFRAME | WS_MAXIMIZEBOX;
    return style;
}

fx_platform_error fx__win_create_window(void *impl, fx_platform_window id, const fx__window_desc *desc, void **out) {
    win_impl *self = impl;
    win_window *win = calloc(1, sizeof *win);
    if (!win) return FX_PLATFORM_OUT_OF_MEMORY;
    wchar_t buf[256], *title = fx__win_wide_in(desc->title, false, buf, FX_COUNT(buf));
    if (!title) return free(win), FX_PLATFORM_UNAVAILABLE;
    DWORD style = WS_CLIPSIBLINGS | WS_CLIPCHILDREN | frame_style(desc->decorated, desc->resizable);
    if (desc->visible) style |= WS_VISIBLE;
    if (desc->maximized && desc->resizable) style |= WS_MAXIMIZE;
    RECT rect = {0, 0, (LONG)desc->width, (LONG)desc->height};
    AdjustWindowRectEx(&rect, style, FALSE, 0);
    win->id = id, win->impl = self, win->style = style, win->decorated = desc->decorated, win->resizable = desc->resizable;
    win->hwnd = CreateWindowExW(0, FX_WIN_CLASS, title, style, CW_USEDEFAULT, CW_USEDEFAULT, rect.right - rect.left, rect.bottom - rect.top, NULL,
                                NULL, self->instance, win);
    fx__win_wide_free(title, buf);
    if (!win->hwnd) return free(win), FX_PLATFORM_WINDOW_CREATION_FAILED;
    DragAcceptFiles(win->hwnd, TRUE);
    fx_platform_error err = desc->gl ? fx__win_attach_context(self, win, desc->gl, desc->gl_share) : FX_PLATFORM_OK;
    if (err) {
        DestroyWindow(win->hwnd);
        return free(win), err;
    }
    *out = win;
    return FX_PLATFORM_OK;
}

void fx__win_destroy_window(void *impl, void *native) {
    win_impl *self = impl;
    win_window *win = native;
    fx__win_dialog_owner_gone(self, win->hwnd);
    fx__win_let_go(win);
    fx__win_restore_display_mode(win);
    if (win->image) DestroyIcon(win->image);
    if (win->icon_small) DestroyIcon(win->icon_small);
    if (win->icon_big) DestroyIcon(win->icon_big);
    fx__win_destroy_context(self, win);
    SetWindowLongPtrW(win->hwnd, GWLP_USERDATA, 0);
    DestroyWindow(win->hwnd);
    free(win);
}

fx_platform_error fx__win_set_title(void *impl, void *native, const char *title) {
    (void)impl;
    wchar_t buf[256], *w = fx__win_wide_in(title, false, buf, FX_COUNT(buf));
    if (!w) return FX_PLATFORM_OUT_OF_MEMORY;
    SetWindowTextW(((win_window *)native)->hwnd, w);
    fx__win_wide_free(w, buf);
    return FX_PLATFORM_OK;
}

void fx__win_set_visible(void *impl, void *native, bool visible) {
    (void)impl;
    ShowWindow(((win_window *)native)->hwnd, visible ? SW_SHOW : SW_HIDE);
}

void fx__win_content_scale(void *impl, void *native, float out[2]) {
    win_impl *self = impl;
    UINT dpi = self->dpi_for_window ? self->dpi_for_window(((win_window *)native)->hwnd) : 0;
    out[0] = out[1] = dpi ? (float)dpi / 96.0f : 1.0f;
}

static void restored_size(win_window *win, uint32_t out[2]) {
    if (win->fb_width && win->fb_height) {
        out[0] = win->fb_width, out[1] = win->fb_height;
        return;
    }
    WINDOWPLACEMENT placement = {sizeof placement};
    if (!GetWindowPlacement(win->hwnd, &placement)) return;
    RECT frame = {0};
    AdjustWindowRectEx(&frame, win->style, FALSE, 0);
    RECT area = placement.rcNormalPosition;
    out[0] = (uint32_t)FX_MAX(0, (area.right - area.left) - (frame.right - frame.left));
    out[1] = (uint32_t)FX_MAX(0, (area.bottom - area.top) - (frame.bottom - frame.top));
}

void fx__win_framebuffer_size(void *impl, void *native, uint32_t out[2]) {
    (void)impl;
    win_window *win = native;
    if (IsIconic(win->hwnd)) {
        restored_size(win, out);
        return;
    }
    RECT rect;
    if (!GetClientRect(win->hwnd, &rect)) return;
    out[0] = (uint32_t)FX_MAX(0, rect.right - rect.left), out[1] = (uint32_t)FX_MAX(0, rect.bottom - rect.top);
}

void fx__win_size(void *impl, void *native, uint32_t out[2]) {
    float scale[2];
    fx__win_framebuffer_size(impl, native, out);
    fx__win_content_scale(impl, native, scale);
    if (scale[0] <= 0 || scale[1] <= 0) return;
    out[0] = (uint32_t)lroundf((float)out[0] / scale[0]), out[1] = (uint32_t)lroundf((float)out[1] / scale[1]);
}

uintptr_t fx__win_native_handle(void *impl, void *native) {
    (void)impl;
    return (uintptr_t)((win_window *)native)->hwnd;
}

void fx__win_position(void *impl, void *native, int32_t out[2]) {
    (void)impl;
    POINT origin = {0, 0};
    if (ClientToScreen(((win_window *)native)->hwnd, &origin)) out[0] = origin.x, out[1] = origin.y;
}

fx_platform_error fx__win_set_position(void *impl, void *native, int32_t x, int32_t y) {
    (void)impl;
    win_window *win = native;
    RECT rect = {x, y, x, y};
    AdjustWindowRectEx(&rect, win->style, FALSE, 0);
    return SetWindowPos(win->hwnd, NULL, rect.left, rect.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE) ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}

fx_platform_error fx__win_set_size(void *impl, void *native, uint32_t width, uint32_t height) {
    (void)impl;
    win_window *win = native;
    RECT rect = {0, 0, (LONG)width, (LONG)height};
    AdjustWindowRectEx(&rect, win->style, FALSE, 0);
    return SetWindowPos(win->hwnd, NULL, 0, 0, rect.right - rect.left, rect.bottom - rect.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE)
               ? FX_PLATFORM_OK
               : FX_PLATFORM_UNAVAILABLE;
}

fx_platform_error fx__win_set_state(void *impl, void *native, fx__window_state wanted) {
    (void)impl;
    win_window *win = native;
    switch (wanted) {
    case FX__ICONIFIED: ShowWindow(win->hwnd, SW_MINIMIZE); break;
    case FX__MAXIMIZED: ShowWindow(win->hwnd, SW_MAXIMIZE); break;
    case FX__RESTORED: {
        WINDOWPLACEMENT placement = {sizeof placement};
        win->restore_to_normal = IsIconic(win->hwnd) && GetWindowPlacement(win->hwnd, &placement) && (placement.flags & WPF_RESTORETOMAXIMIZED);
        ShowWindow(win->hwnd, SW_RESTORE);
        break;
    }
    case FX__FOCUSED: ShowWindow(win->hwnd, SW_SHOW), SetForegroundWindow(win->hwnd); break;
    case FX__ATTENTION: FlashWindow(win->hwnd, TRUE); break;
    }
    return FX_PLATFORM_OK;
}

bool fx__win_get_state(void *impl, void *native, fx__window_state which) {
    (void)impl;
    HWND hwnd = ((win_window *)native)->hwnd;
    switch (which) {
    case FX__ICONIFIED: return IsIconic(hwnd);
    case FX__MAXIMIZED: return IsZoomed(hwnd);
    case FX__FOCUSED: return GetForegroundWindow() == hwnd;
    case FX__RESTORED: return !IsIconic(hwnd) && !IsZoomed(hwnd);
    default: return false;
    }
}

fx_platform_error fx__win_set_size_limits(void *impl, void *native, fx__size_limits limits) {
    win_window *win = native;
    win->limits = limits;
    if (win->is_fullscreen || IsIconic(win->hwnd) || IsZoomed(win->hwnd)) return FX_PLATFORM_OK;
    uint32_t now[2] = {0, 0};
    fx__win_framebuffer_size(impl, native, now);
    uint32_t w = now[0], h = now[1];
    fx__clamp_size(&limits, &w, &h);
    return w != now[0] || h != now[1] ? fx__win_set_size(impl, native, w, h) : FX_PLATFORM_OK;
}

fx_platform_error fx__win_set_opacity(void *impl, void *native, float opacity) {
    (void)impl;
    HWND hwnd = ((win_window *)native)->hwnd;
    LONG_PTR current = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    float clamped = opacity < 0 ? 0 : opacity > 1 ? 1 : opacity;
    LONG_PTR wanted = clamped < 1 ? current | WS_EX_LAYERED : current & ~(LONG_PTR)WS_EX_LAYERED;
    if (wanted != current) SetWindowLongPtrW(hwnd, GWL_EXSTYLE, wanted);
    if (clamped < 1 && !SetLayeredWindowAttributes(hwnd, 0, (BYTE)lroundf(clamped * 255), LWA_ALPHA)) return FX_PLATFORM_UNAVAILABLE;
    return FX_PLATFORM_OK;
}

void fx__win_set_style(HWND hwnd, DWORD style) {
    DWORD now = (DWORD)GetWindowLongPtrW(hwnd, GWL_STYLE);
    SetWindowLongPtrW(hwnd, GWL_STYLE, (LONG_PTR)(style | (now & WS_VISIBLE)));
}

static fx_platform_error apply_frame(win_window *win) {
    DWORD frame = frame_style(win->decorated, win->resizable);
    if (win->is_fullscreen) {
        DWORD style = (win->saved_style & ~(DWORD)FRAME_BITS) | frame;
        RECT before = {0}, after = {0};
        AdjustWindowRectEx(&before, win->saved_style, FALSE, 0);
        AdjustWindowRectEx(&after, style, FALSE, 0);
        RECT *normal = &win->saved_placement.rcNormalPosition;
        normal->left += after.left - before.left, normal->top += after.top - before.top;
        normal->right += after.right - before.right, normal->bottom += after.bottom - before.bottom;
        win->saved_style = style;
        return FX_PLATFORM_OK;
    }
    DWORD style = (win->style & ~(DWORD)FRAME_BITS) | frame;
    bool still = IsIconic(win->hwnd) || IsZoomed(win->hwnd);
    RECT client = {0};
    POINT origin = {0, 0};
    if (!still && (!GetClientRect(win->hwnd, &client) || !ClientToScreen(win->hwnd, &origin))) return FX_PLATFORM_UNAVAILABLE;
    fx__win_set_style(win->hwnd, style);
    win->style = style;
    RECT rect = {origin.x, origin.y, origin.x + client.right, origin.y + client.bottom};
    AdjustWindowRectEx(&rect, style, FALSE, 0);
    UINT keep = still ? SWP_NOMOVE | SWP_NOSIZE : 0;
    return SetWindowPos(win->hwnd, NULL, rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top,
                        keep | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED)
               ? FX_PLATFORM_OK
               : FX_PLATFORM_UNAVAILABLE;
}

fx_platform_error fx__win_set_decorated(void *impl, void *native, bool on) {
    (void)impl;
    ((win_window *)native)->decorated = on;
    return apply_frame(native);
}

fx_platform_error fx__win_set_resizable(void *impl, void *native, bool on) {
    (void)impl;
    ((win_window *)native)->resizable = on;
    return apply_frame(native);
}

fx_platform_error fx__win_set_topmost(void *impl, void *native, bool on) {
    (void)impl;
    return SetWindowPos(((win_window *)native)->hwnd, on ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE)
               ? FX_PLATFORM_OK
               : FX_PLATFORM_UNAVAILABLE;
}

fx_platform_error fx__win_set_keep_awake(void *impl, bool on) {
    (void)impl;
    EXECUTION_STATE wanted = on ? ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED : ES_CONTINUOUS;
    return SetThreadExecutionState(wanted) ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}

fx_platform_scroll_lines fx__win_scroll_lines(void *impl) {
    (void)impl;
    UINT lines = 3, chars = 3;
    SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
    SystemParametersInfoW(SPI_GETWHEELSCROLLCHARS, 0, &chars, 0);
    if (lines == WHEEL_PAGESCROLL) return (fx_platform_scroll_lines){(float)chars, 1, true};
    return (fx_platform_scroll_lines){(float)chars, (float)lines, false};
}

uint32_t fx__win_double_click_time(void *impl) {
    (void)impl;
    return GetDoubleClickTime();
}

uint32_t fx__win_caret_blink_time(void *impl) {
    (void)impl;
    UINT time = GetCaretBlinkTime();
    return time == INFINITE ? 0 : time == 0 ? 530 : time;
}
