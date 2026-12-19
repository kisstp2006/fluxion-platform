/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The pointer: its shape, a cursor image, window icons, and holding it in a
 * window (captured, disabled, confined) with raw motion. */
#include "fluxion_platform_win_internal.h"

#include <math.h>

static HCURSOR cursor_for(fx_platform_cursor_shape shape) {
    static const LPCWSTR ids[] = {
        (LPCWSTR)IDC_ARROW, (LPCWSTR)IDC_IBEAM, (LPCWSTR)IDC_CROSS, (LPCWSTR)IDC_HAND, (LPCWSTR)IDC_SIZEWE, (LPCWSTR)IDC_SIZENS,
        (LPCWSTR)IDC_SIZENWSE, (LPCWSTR)IDC_SIZENESW, (LPCWSTR)IDC_SIZEALL, (LPCWSTR)IDC_NO, (LPCWSTR)IDC_WAIT, (LPCWSTR)IDC_APPSTARTING,
        (LPCWSTR)IDC_HELP, (LPCWSTR)IDC_SIZEALL, NULL, (LPCWSTR)IDC_SIZENS, (LPCWSTR)IDC_SIZEWE,
    };
    return (unsigned)shape < FX_COUNT(ids) && ids[shape] ? LoadCursorW(NULL, ids[shape]) : NULL;
}

HCURSOR fx__win_pointer_shape(const win_window *win) {
    if (fx__pointer_hidden(win->mode, win->held)) return NULL;
    return win->image ? win->image : win->shape ? win->shape : LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
}

static HICON icon_from_pixels(const fx_platform_image *image, bool icon) {
    BITMAPV5HEADER header = {sizeof header};
    header.bV5Width = (LONG)image->width, header.bV5Height = -(LONG)image->height;
    header.bV5Planes = 1, header.bV5BitCount = 32, header.bV5Compression = BI_BITFIELDS;
    header.bV5RedMask = 0x00FF0000, header.bV5GreenMask = 0x0000FF00, header.bV5BlueMask = 0x000000FF, header.bV5AlphaMask = 0xFF000000;
    HDC dc = GetDC(NULL);
    if (!dc) return NULL;
    uint8_t *target = NULL;
    HBITMAP colour = CreateDIBSection(dc, (BITMAPINFO *)&header, DIB_RGB_COLORS, (void **)&target, NULL, 0);
    ReleaseDC(NULL, dc);
    if (!colour) return NULL;
    size_t pixels = (size_t)image->width * image->height;
    const uint8_t *from = image->pixels;
    for (size_t i = 0; i < pixels; i++)
        target[i * 4] = from[i * 4 + 2], target[i * 4 + 1] = from[i * 4 + 1], target[i * 4 + 2] = from[i * 4], target[i * 4 + 3] = from[i * 4 + 3];
    HBITMAP mask = CreateBitmap((int)image->width, (int)image->height, 1, 1, NULL);
    HICON made = NULL;
    if (mask) {
        ICONINFO info = {icon, icon ? 0 : image->hot_x, icon ? 0 : image->hot_y, mask, colour};
        made = CreateIconIndirect(&info);
        DeleteObject(mask);
    }
    DeleteObject(colour);
    return made;
}

fx_platform_error fx__win_set_cursor_shape(void *impl, void *native, fx_platform_cursor_shape shape) {
    (void)impl;
    win_window *win = native;
    HCURSOR wanted = cursor_for(shape);
    if (!wanted) return FX_PLATFORM_UNAVAILABLE;
    win->shape = wanted;
    if (!fx__pointer_hidden(win->mode, win->held)) SetCursor(fx__win_pointer_shape(win));
    return FX_PLATFORM_OK;
}

fx_platform_error fx__win_set_cursor_image(void *impl, void *native, const fx_platform_image *image) {
    (void)impl;
    win_window *win = native;
    HCURSOR made = NULL;
    if (image && !(made = icon_from_pixels(image, false))) return FX_PLATFORM_UNAVAILABLE;
    if (win->image) DestroyIcon(win->image);
    win->image = made;
    if (!fx__pointer_hidden(win->mode, win->held)) SetCursor(fx__win_pointer_shape(win));
    return FX_PLATFORM_OK;
}

static const fx_platform_image *best_image(const fx_platform_image *images, size_t count, uint32_t wanted) {
    const fx_platform_image *found = NULL;
    uint64_t found_score = 0;
    for (size_t i = 0; i < count; i++) {
        uint32_t w = images[i].width;
        uint64_t score = w < wanted ? (uint64_t)(wanted - w) + 1000000 : (uint64_t)(w - wanted);
        if (!found || score < found_score) found = &images[i], found_score = score;
    }
    return found;
}

static void put_icon(win_window *win, WPARAM which, HICON made) {
    SendMessageW(win->hwnd, WM_SETICON, which, (LPARAM)made);
    HICON *old = which == ICON_SMALL ? &win->icon_small : &win->icon_big;
    if (*old) DestroyIcon(*old);
    *old = made;
}

fx_platform_error fx__win_set_icon(void *impl, void *native, const fx_platform_image *images, size_t count) {
    (void)impl;
    win_window *win = native;
    if (!count) {
        put_icon(win, ICON_SMALL, NULL), put_icon(win, ICON_BIG, NULL);
        return FX_PLATFORM_OK;
    }
    HICON small = icon_from_pixels(best_image(images, count, (uint32_t)FX_MAX(1, GetSystemMetrics(SM_CXSMICON))), true);
    if (!small) return FX_PLATFORM_UNAVAILABLE;
    HICON big = icon_from_pixels(best_image(images, count, (uint32_t)FX_MAX(1, GetSystemMetrics(SM_CXICON))), true);
    if (!big) return DestroyIcon(small), FX_PLATFORM_UNAVAILABLE;
    put_icon(win, ICON_SMALL, small), put_icon(win, ICON_BIG, big);
    return FX_PLATFORM_OK;
}

void fx__win_clip_to_window(win_window *win, bool on) {
    if (!on) {
        ClipCursor(NULL);
        return;
    }
    RECT rect;
    POINT origin = {0, 0};
    if (!GetClientRect(win->hwnd, &rect) || !ClientToScreen(win->hwnd, &origin)) return;
    OffsetRect(&rect, origin.x, origin.y);
    ClipCursor(&rect);
}

static bool register_raw_mouse(win_window *win, bool on) {
    RAWINPUTDEVICE device = {0x01, 0x02, on ? 0 : RIDEV_REMOVE, on ? win->hwnd : NULL};
    return RegisterRawInputDevices(&device, 1, sizeof device);
}

void fx__win_hold(win_window *win) {
    if (win->held || !fx__mode_confines(win->mode)) return;
    win->held = true;
    if (win->mode == FX_PLATFORM_CURSOR_DISABLED) {
        POINT at;
        if (GetCursorPos(&at)) win->saved_x = at.x, win->saved_y = at.y;
        win->has_raw_last = false;
        if (win->raw_motion) register_raw_mouse(win, true);
        RECT rect;
        if (GetClientRect(win->hwnd, &rect)) {
            POINT middle = {rect.right / 2, rect.bottom / 2};
            if (ClientToScreen(win->hwnd, &middle)) SetCursorPos(middle.x, middle.y);
        }
    }
    fx__win_clip_to_window(win, true);
    SetCursor(fx__win_pointer_shape(win));
}

void fx__win_let_go(win_window *win) {
    if (!win->held) return;
    win->held = false;
    fx__win_clip_to_window(win, false);
    if (win->mode == FX_PLATFORM_CURSOR_DISABLED) {
        if (win->raw_motion) register_raw_mouse(win, false);
        SetCursorPos(win->saved_x, win->saved_y);
    }
    SetCursor(fx__win_pointer_shape(win));
}

fx_platform_error fx__win_set_cursor_mode(void *impl, void *native, fx_platform_cursor_mode mode) {
    (void)impl;
    win_window *win = native;
    if (win->mode == mode) return FX_PLATFORM_OK;
    fx__win_let_go(win);
    win->mode = mode;
    if (win->focused && !win->frame_click) fx__win_hold(win);
    SetCursor(fx__win_pointer_shape(win));
    return FX_PLATFORM_OK;
}

bool fx__win_set_raw_mouse_motion(void *impl, void *native, bool on) {
    (void)impl;
    win_window *win = native;
    if (win->raw_motion == on) return on;
    if (win->mode == FX_PLATFORM_CURSOR_DISABLED && win->held && !register_raw_mouse(win, on)) return false;
    win->raw_motion = on, win->has_raw_last = false;
    return true;
}

fx_platform_error fx__win_set_cursor_pos(void *impl, void *native, double x, double y) {
    (void)impl;
    win_window *win = native;
    POINT origin = {(LONG)lround(x), (LONG)lround(y)};
    if (!ClientToScreen(win->hwnd, &origin) || !SetCursorPos(origin.x, origin.y)) return FX_PLATFORM_UNAVAILABLE;
    win->last_x = x, win->last_y = y, win->has_position = true;
    return FX_PLATFORM_OK;
}
