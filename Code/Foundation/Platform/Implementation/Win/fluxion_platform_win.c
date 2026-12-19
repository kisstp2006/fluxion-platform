/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The Win32 backend: opening it, the pump, and the table of its calls. The
 * other parts are in the fluxion_platform_win_*.c beside this one.
 *
 * A wake from another thread is a message to a message-only window of the
 * context's own thread, made when the context is: at most one is waiting at a
 * time, and a wait does not sleep while one is owed. A wake from the context's
 * own thread needs no message: the wait it is for has not begun. A short wait sleeps on a
 * high-resolution timer, not on the system's 15.6 ms tick. */
#include "fluxion_platform_win_internal.h"

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

void fx__win_push(win_impl *self, fx_platform_event e) {
    fx__push(self->ctx, &e);
}

void fx__win_push_state(win_impl *self, fx_platform_event_kind kind, fx_platform_window id, bool value) {
    fx_platform_event e = {.kind = kind, .window = id};
    e.state.value = value;
    fx__push(self->ctx, &e);
}

wchar_t *fx__win_wide_in(const char *text, bool wtf, wchar_t *buf, size_t cap) {
    size_t len = strlen(text);
    ptrdiff_t units = buf ? fx__utf8_to_utf16(text, len, (uint16_t *)buf, cap - 1, false, wtf) : -1;
    if (units >= 0) return buf[units] = 0, buf;
    units = fx__utf8_to_utf16(text, len, NULL, 0, false, wtf);
    if (units < 0) return NULL;
    wchar_t *out = malloc(((size_t)units + 1) * sizeof *out);
    if (!out) return NULL;
    fx__utf8_to_utf16(text, len, (uint16_t *)out, (size_t)units, false, wtf);
    out[units] = 0;
    return out;
}

fx_platform_error fx__win_put_wide(char *out, size_t cap, size_t *len, const wchar_t *wide, size_t units) {
    size_t n = fx__utf16_to_utf8_len((const uint16_t *)wide, units, true);
    if (len) *len = n;
    if (!out || n >= cap) return FX_PLATFORM_OUT_OF_MEMORY;
    out[fx__utf16_to_utf8((const uint16_t *)wide, units, out, n, true)] = 0;
    return FX_PLATFORM_OK;
}

/* The program's own icon: the first icon group in its resources. */
typedef struct program_icons {
    int big_side, small_side;
    HICON big, small;
} program_icons;

static BOOL CALLBACK first_icon(HMODULE module, LPCWSTR kind, LPWSTR name, LONG_PTR param) {
    (void)kind;
    program_icons *found = (program_icons *)param;
    found->big = LoadImageW(module, name, IMAGE_ICON, found->big_side, found->big_side, 0);
    found->small = LoadImageW(module, name, IMAGE_ICON, found->small_side, found->small_side, 0);
    return FALSE;
}

/* The wake window's procedure: wakes are only for ending a wait, device notices for the controllers. */
static LRESULT CALLBACK wake_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    win_impl *self = (win_impl *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (message == WM_DEVICECHANGE && self) fx__win_pads_rescan(&self->pads);
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

fx_platform_error fx__win_open(fx_platform_context *ctx, void **out) {
    win_impl *self = calloc(1, sizeof *self);
    if (!self) return FX_PLATFORM_OUT_OF_MEMORY;
    self->ctx = ctx;
    self->instance = GetModuleHandleW(NULL);
    self->thread = GetCurrentThreadId();
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    BOOL(WINAPI *aware)(HANDLE) = (BOOL(WINAPI *)(HANDLE))(void (*)(void))GetProcAddress(user32, "SetProcessDpiAwarenessContext");
    if (aware) aware((HANDLE)(intptr_t)-4); /* per monitor, v2 */
    self->dpi_for_window = (win_dpi_for_window_fn)(void (*)(void))GetProcAddress(user32, "GetDpiForWindow");
    if ((self->shcore = LoadLibraryExW(L"shcore.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32)))
        self->dpi_for_monitor = (win_dpi_for_monitor_fn)(void (*)(void))GetProcAddress(self->shcore, "GetDpiForMonitor");

    program_icons icons = {FX_MAX(1, GetSystemMetrics(SM_CXICON)), FX_MAX(1, GetSystemMetrics(SM_CXSMICON)), NULL, NULL};
    EnumResourceNamesW(self->instance, RT_GROUP_ICON, first_icon, (LONG_PTR)&icons);
    self->program_big = icons.big, self->program_small = icons.small;

    WNDCLASSEXW wc = {sizeof wc};
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS | CS_OWNDC;
    wc.lpfnWndProc = fx__win_window_proc;
    wc.hInstance = self->instance;
    wc.hIcon = icons.big;
    wc.hIconSm = icons.small;
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.lpszClassName = FX_WIN_CLASS;
    self->atom = RegisterClassExW(&wc);
    if ((self->atom || GetLastError() == ERROR_CLASS_ALREADY_EXISTS) &&
        (self->wake = CreateWindowExW(0, L"Message", L"fluxion.wake", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, self->instance, NULL))) {
        SetWindowLongPtrW(self->wake, GWLP_USERDATA, (LONG_PTR)self);
        SetWindowLongPtrW(self->wake, GWLP_WNDPROC, (LONG_PTR)wake_proc);
        self->timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        *out = self;
        return FX_PLATFORM_OK;
    }
    fx__win_close(self);
    return FX_PLATFORM_CONNECTION_FAILED;
}

void fx__win_close(void *impl) {
    win_impl *self = impl;
    fx__win_dialogs_close(self);
    fx__win_pads_close(&self->pads);
    fx__win_gl_close(&self->gl);
    if (self->timer) CloseHandle(self->timer);
    if (self->wake) DestroyWindow(self->wake);
    if (self->atom) UnregisterClassW(FX_WIN_CLASS, self->instance);
    if (self->program_big) DestroyIcon(self->program_big);
    if (self->program_small) DestroyIcon(self->program_small);
    if (self->shcore) FreeLibrary(self->shcore);
    free(self);
}

bool fx__win_program_icon(void *impl) {
    return ((win_impl *)impl)->program_big != NULL;
}

fx_platform_error fx__win_pump(void *impl) {
    win_impl *self = impl;
    atomic_store(&self->wake_owed, false);
    MSG msg;
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.hwnd == self->wake) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    fx__win_dialog_pump(self);
    return FX_PLATFORM_OK;
}

void fx__win_wait(void *impl, int32_t timeout_ms) {
    win_impl *self = impl;
    if (atomic_load(&self->wake_owed)) return;
    HANDLE handles[2];
    DWORD count = 0, timeout = timeout_ms < 0 ? INFINITE : (DWORD)timeout_ms;
    /* A dialog's thread ending is as much a reason to pump as a message. */
    if ((handles[count] = fx__win_dialog_thread(self))) count++;
    if (timeout_ms > 0 && self->timer) {
        LARGE_INTEGER due = {.QuadPart = -(LONGLONG)timeout_ms * 10000};
        if (SetWaitableTimer(self->timer, &due, 0, NULL, NULL, FALSE)) handles[count++] = self->timer, timeout = INFINITE;
    }
    MsgWaitForMultipleObjects(count, handles, FALSE, timeout, QS_ALLINPUT);
}

void fx__win_post(void *impl) {
    win_impl *self = impl;
    if (GetCurrentThreadId() == self->thread) atomic_store(&self->wake_owed, true);
    else if (!atomic_exchange(&self->wake_owed, true)) PostMessageW(self->wake, FX_WIN_WAKE, 0, 0);
}

#define FX_WIN_ENTRY(ret, name, ...) .name = fx__win_##name,
const fx__backend fx__win32_backend = {.backend = FX_PLATFORM_BACKEND_WIN32, FX_WIN_CALLS(FX_WIN_ENTRY)};
