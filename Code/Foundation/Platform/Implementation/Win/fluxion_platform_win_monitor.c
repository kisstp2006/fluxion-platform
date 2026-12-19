/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Monitors: their geometry and current mode on enumeration, every mode only
 * when asked; and fullscreen, borderless or with a mode of its own. */
#include "fluxion_platform_win_internal.h"

static fx_platform_rect to_bounds(RECT r) {
    return (fx_platform_rect){r.left, r.top, (uint32_t)FX_MAX(0, r.right - r.left), (uint32_t)FX_MAX(0, r.bottom - r.top)};
}

static fx_platform_video_mode to_mode(const DEVMODEW *dm) {
    return (fx_platform_video_mode){dm->dmPelsWidth, dm->dmPelsHeight, dm->dmBitsPerPel, dm->dmDisplayFrequency > 1 ? dm->dmDisplayFrequency : 0};
}

static void name_from_wide(char out[64], const wchar_t *text) {
    char buf[64 * 3];
    size_t n = fx__utf16_to_utf8((const uint16_t *)text, wcslen(text), buf, sizeof buf, false);
    fx__set_name(out, 64, buf, n);
}

typedef struct monitor_walk {
    win_impl *self;
    fx__monitor_list *list;
    bool failed;
} monitor_walk;

static BOOL CALLBACK add_monitor(HMONITOR hmonitor, HDC hdc, LPRECT clip, LPARAM param) {
    (void)hdc, (void)clip;
    monitor_walk *walk = (monitor_walk *)param;
    MONITORINFOEXW info = {.cbSize = sizeof info};
    if (!GetMonitorInfoW(hmonitor, (MONITORINFO *)&info)) return TRUE;
    fx_platform_monitor m = {.bounds = to_bounds(info.rcMonitor), .work_area = to_bounds(info.rcWork), .scale_x = 1, .scale_y = 1};
    m.primary = (info.dwFlags & MONITORINFOF_PRIMARY) != 0;
    DISPLAY_DEVICEW display = {sizeof display};
    name_from_wide(m.name, EnumDisplayDevicesW(info.szDevice, 0, &display, 0) && display.DeviceString[0] ? display.DeviceString : info.szDevice);
    DEVMODEW current = {.dmSize = sizeof current};
    if (EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &current)) m.current = to_mode(&current);
    UINT dpi_x = 0, dpi_y = 0;
    if (walk->self->dpi_for_monitor && walk->self->dpi_for_monitor(hmonitor, 0, &dpi_x, &dpi_y) == S_OK && dpi_x)
        m.scale_x = (float)dpi_x / 96.0f, m.scale_y = (float)dpi_y / 96.0f;
    HDC dc = CreateDCW(L"DISPLAY", info.szDevice, NULL, NULL);
    if (dc) {
        int mm_x = GetDeviceCaps(dc, HORZSIZE), mm_y = GetDeviceCaps(dc, VERTSIZE);
        if (mm_x > 0) m.physical_width_mm = (uint32_t)mm_x;
        if (mm_y > 0) m.physical_height_mm = (uint32_t)mm_y;
        DeleteDC(dc);
    }
    if (!fx__monitor_push(walk->list, &m)) return walk->failed = true, FALSE;
    return TRUE;
}

fx_platform_error fx__win_monitors(void *impl, fx__monitor_list *out) {
    monitor_walk walk = {impl, out, false};
    EnumDisplayMonitors(NULL, NULL, add_monitor, (LPARAM)&walk);
    return walk.failed ? FX_PLATFORM_OUT_OF_MEMORY : FX_PLATFORM_OK;
}

typedef struct device_find {
    int32_t x, y;
    wchar_t found[32];
} device_find;

static BOOL CALLBACK find_device(HMONITOR hmonitor, HDC hdc, LPRECT clip, LPARAM param) {
    (void)hdc, (void)clip;
    device_find *it = (device_find *)param;
    MONITORINFOEXW info = {.cbSize = sizeof info};
    if (!GetMonitorInfoW(hmonitor, (MONITORINFO *)&info) || info.rcMonitor.left != it->x || info.rcMonitor.top != it->y) return TRUE;
    memcpy(it->found, info.szDevice, sizeof it->found);
    return FALSE;
}

static bool device_name_at(const fx_platform_monitor *m, wchar_t out[32]) {
    device_find it = {m->bounds.x, m->bounds.y, {0}};
    EnumDisplayMonitors(NULL, NULL, find_device, (LPARAM)&it);
    memcpy(out, it.found, sizeof it.found);
    return it.found[0] != 0;
}

fx_platform_error fx__win_monitor_modes(void *impl, const fx_platform_monitor *m, fx__mode_list *out) {
    (void)impl;
    wchar_t device[32];
    if (!device_name_at(m, device)) return FX_PLATFORM_UNAVAILABLE;
    DEVMODEW dm = {.dmSize = sizeof dm};
    for (DWORD i = 0; EnumDisplaySettingsW(device, i, &dm); i++)
        if (!fx__mode_push(out, to_mode(&dm))) return FX_PLATFORM_OUT_OF_MEMORY;
    return FX_PLATFORM_OK;
}

ptrdiff_t fx__win_window_monitor(void *impl, void *native, const fx_platform_monitor *list, size_t count) {
    (void)impl;
    MONITORINFO info = {.cbSize = sizeof info};
    HMONITOR hmonitor = MonitorFromWindow(((win_window *)native)->hwnd, MONITOR_DEFAULTTONEAREST);
    if (!hmonitor || !GetMonitorInfoW(hmonitor, &info)) return -1;
    for (size_t i = 0; i < count; i++)
        if (list[i].bounds.x == info.rcMonitor.left && list[i].bounds.y == info.rcMonitor.top) return (ptrdiff_t)i;
    return -1;
}

void fx__win_restore_display_mode(win_window *win) {
    if (!win->mode_changed_on[0]) return;
    ChangeDisplaySettingsExW(win->mode_changed_on, NULL, NULL, CDS_FULLSCREEN, NULL);
    win->mode_changed_on[0] = 0;
}

fx_platform_error fx__win_set_fullscreen(void *impl, void *native, const fx_platform_fullscreen *wanted, const fx_platform_monitor *target) {
    (void)impl;
    win_window *win = native;
    if (wanted->kind == FX_PLATFORM_WINDOWED) {
        if (!win->is_fullscreen) return FX_PLATFORM_OK;
        fx__win_restore_display_mode(win);
        fx__win_set_style(win->hwnd, win->saved_style);
        win->style = win->saved_style;
        SetWindowPos(win->hwnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        if (win->saved_placement.showCmd != SW_SHOWMAXIMIZED) win->saved_placement.showCmd = SW_SHOWNORMAL;
        SetWindowPlacement(win->hwnd, &win->saved_placement);
        win->is_fullscreen = false;
        return FX_PLATFORM_OK;
    }
    if (!target) return FX_PLATFORM_UNAVAILABLE;
    if (!win->is_fullscreen) {
        win->saved_placement = (WINDOWPLACEMENT){sizeof win->saved_placement};
        GetWindowPlacement(win->hwnd, &win->saved_placement);
        win->saved_style = win->style;
    }
    fx_platform_rect area = target->bounds;
    if (wanted->kind == FX_PLATFORM_EXCLUSIVE) {
        wchar_t device[32];
        if (!device_name_at(target, device)) return FX_PLATFORM_UNAVAILABLE;
        DEVMODEW dm = {.dmSize = sizeof dm};
        dm.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL | (wanted->mode.refresh_hz ? DM_DISPLAYFREQUENCY : 0);
        dm.dmPelsWidth = wanted->mode.width, dm.dmPelsHeight = wanted->mode.height;
        dm.dmBitsPerPel = wanted->mode.bits ? wanted->mode.bits : 32;
        dm.dmDisplayFrequency = wanted->mode.refresh_hz;
        if (ChangeDisplaySettingsExW(device, &dm, NULL, CDS_FULLSCREEN, NULL) != DISP_CHANGE_SUCCESSFUL) return FX_PLATFORM_UNAVAILABLE;
        memcpy(win->mode_changed_on, device, sizeof device);
        area.width = dm.dmPelsWidth, area.height = dm.dmPelsHeight;
    }
    DWORD style = (win->style & ~(DWORD)(WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_MAXIMIZE)) |
                  WS_POPUP | WS_VISIBLE;
    fx__win_set_style(win->hwnd, style);
    win->style = style;
    if (!SetWindowPos(win->hwnd, HWND_TOP, area.x, area.y, (int)area.width, (int)area.height,
                      SWP_NOZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW | SWP_NOCOPYBITS))
        return FX_PLATFORM_UNAVAILABLE;
    win->is_fullscreen = true;
    return FX_PLATFORM_OK;
}
