/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The backend's own: waking a wait from another thread, a short wait that is
 * short, and on Windows the messages a window gets turned into events. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L /* clock_gettime and nanosleep under -std=c11 */
#endif
#include "platform_test.h"

#if FX_PLATFORM_WINDOWS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
typedef HANDLE thread;
static double now_ms(void) {
    LARGE_INTEGER t, f;
    QueryPerformanceCounter(&t), QueryPerformanceFrequency(&f);
    return (double)t.QuadPart * 1000.0 / (double)f.QuadPart;
}
static void nap_ms(int ms) { Sleep((DWORD)ms); }
static DWORD WINAPI poster(void *ctx) {
    nap_ms(20);
    fx_platform_post(ctx);
    return 0;
}
static thread start(fx_platform_context *ctx) { return CreateThread(NULL, 0, poster, ctx, 0, NULL); }
static void join(thread t) { WaitForSingleObject(t, INFINITE), CloseHandle(t); }
#else
#include <pthread.h>
#include <time.h>
typedef pthread_t thread;
static double now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1000.0 + (double)t.tv_nsec / 1e6;
}
static void nap_ms(int ms) { nanosleep(&(struct timespec){0, ms * 1000000L}, NULL); }
static void *poster(void *ctx) {
    nap_ms(20);
    fx_platform_post(ctx);
    return NULL;
}
static thread start(fx_platform_context *ctx) {
    thread t;
    pthread_create(&t, NULL, poster, ctx);
    return t;
}
static void join(thread t) { pthread_join(t, NULL); }
#endif

static void (*no_loader(uintptr_t instance, const char *name))(void) {
    (void)instance, (void)name;
    return NULL;
}

static void test_waking(void) {
    fixture f;
    if (!fixture_open(&f, false, NULL)) return;
    for (int i = 0; i < 10; i++) fx_platform_pump(f.ctx);
    /* A post from another thread ends an endless wait. */
    thread t = start(f.ctx);
    double begun = now_ms();
    FX_CHECK(fx_platform_pump_wait(f.ctx, 5000) == FX_PLATFORM_OK);
    double waited = now_ms() - begun;
    join(t);
    FX_CHECK(waited >= 10 && waited < 1000);
    /* A post before the wait: the wait does not sleep. Two posts, one wake. */
    fx_platform_post(f.ctx), fx_platform_post(f.ctx);
    begun = now_ms();
    fx_platform_pump_wait(f.ctx, 1000);
    FX_CHECK(now_ms() - begun < 100);
    begun = now_ms();
    fx_platform_pump_wait(f.ctx, 30);
    FX_CHECK(now_ms() - begun >= 20); /* the second post was not left owed */
    /* A short wait is as short as asked, not the system's tick. */
    double best = 1e9;
    for (int i = 0; i < 5; i++) {
        begun = now_ms();
        fx_platform_pump_wait(f.ctx, 1);
        double took = now_ms() - begun;
        best = took < best ? took : best;
    }
    FX_CHECK(best < 8);
    uint64_t surface = 0;
    FX_CHECK(fx_platform_window_create_vulkan_surface(f.ctx, f.win, 0, no_loader, NULL, &surface) == FX_PLATFORM_UNAVAILABLE);
    fixture_close(&f);
}

#if FX_PLATFORM_WINDOWS
static size_t send_and_pump(fixture *f, UINT message, WPARAM wparam, LPARAM lparam, fx_platform_event *out, size_t cap) {
    SendMessageW((HWND)fx_platform_window_native(f->ctx, f->win), message, wparam, lparam);
    return pump_all(f->ctx, out, cap);
}

static const fx_platform_event *find(const fx_platform_event *events, size_t n, fx_platform_event_kind kind) {
    for (size_t i = 0; i < n; i++)
        if (events[i].kind == kind) return &events[i];
    return NULL;
}

static void test_messages(void) {
    fixture f;
    if (!fixture_open(&f, false, NULL)) return;
    fx_platform_event events[64];
    pump_all(f.ctx, events, 64);
    /* Keys by scancode: the physical key, the extended bit telling the two enters apart. */
    size_t n = send_and_pump(&f, WM_KEYDOWN, 'A', 1 | 0x1E << 16, events, 64);
    const fx_platform_event *e = find(events, n, FX_PLATFORM_EVENT_KEY);
    FX_CHECK(e && e->key.key == FX_PLATFORM_KEY_A && e->key.action == FX_PLATFORM_PRESS && e->key.scancode == 0x1E && e->key.virtual_key == FX_PLATFORM_KEY_A);
    FX_CHECK(fx_platform_key_down(f.ctx, FX_PLATFORM_KEY_A));
    n = send_and_pump(&f, WM_KEYUP, 'A', 1 | 0x1E << 16 | 3u << 30, events, 64);
    FX_CHECK((e = find(events, n, FX_PLATFORM_EVENT_KEY)) && e->key.action == FX_PLATFORM_RELEASE && !fx_platform_key_down(f.ctx, FX_PLATFORM_KEY_A));
    n = send_and_pump(&f, WM_KEYDOWN, VK_RETURN, 1 | 0x1C << 16 | 1 << 24, events, 64);
    FX_CHECK((e = find(events, n, FX_PLATFORM_EVENT_KEY)) && e->key.key == FX_PLATFORM_KEY_KP_ENTER);
    n = send_and_pump(&f, WM_KEYDOWN, VK_RETURN, 1 | 0x1C << 16 | 1 << 30, events, 64);
    FX_CHECK((e = find(events, n, FX_PLATFORM_EVENT_KEY)) && e->key.key == FX_PLATFORM_KEY_ENTER && e->key.action == FX_PLATFORM_REPEAT);
    n = send_and_pump(&f, WM_KEYDOWN, 0, 1 | 0x7F << 16, events, 64);
    FX_CHECK((e = find(events, n, FX_PLATFORM_EVENT_KEY)) && e->key.key == FX_PLATFORM_KEY_UNKNOWN);
    /* Characters: a surrogate pair is one, a broken pair and a control character none. */
    SendMessageW((HWND)fx_platform_window_native(f.ctx, f.win), WM_CHAR, 0xD83D, 0);
    n = send_and_pump(&f, WM_CHAR, 0xDE00, 0, events, 64);
    FX_CHECK((e = find(events, n, FX_PLATFORM_EVENT_CHAR)) && e->character.codepoint == 0x1F600);
    n = send_and_pump(&f, WM_CHAR, 0xE9, 0, events, 64);
    FX_CHECK((e = find(events, n, FX_PLATFORM_EVENT_CHAR)) && e->character.codepoint == 0xE9);
    SendMessageW((HWND)fx_platform_window_native(f.ctx, f.win), WM_CHAR, 0xD83D, 0);
    n = send_and_pump(&f, WM_CHAR, 'x', 0, events, 64);
    FX_CHECK(!find(events, n, FX_PLATFORM_EVENT_CHAR));
    n = send_and_pump(&f, WM_CHAR, 0x08, 0, events, 64);
    FX_CHECK(!find(events, n, FX_PLATFORM_EVENT_CHAR));
    /* Windows' own double click is a press that says so; an extra button's too. */
    n = send_and_pump(&f, WM_LBUTTONDBLCLK, 0, 10 | 20 << 16, events, 64);
    FX_CHECK((e = find(events, n, FX_PLATFORM_EVENT_MOUSE_BUTTON)) && e->button.double_click && e->button.action == FX_PLATFORM_PRESS && e->button.x == 10 && e->button.y == 20);
    n = send_and_pump(&f, WM_XBUTTONDBLCLK, 2 << 16, 0, events, 64);
    FX_CHECK((e = find(events, n, FX_PLATFORM_EVENT_MOUSE_BUTTON)) && e->button.button == FX_PLATFORM_MOUSE_5 && e->button.double_click);
    n = send_and_pump(&f, WM_LBUTTONUP, 0, 0, events, 64);
    FX_CHECK((e = find(events, n, FX_PLATFORM_EVENT_MOUSE_BUTTON)) && e->button.action == FX_PLATFORM_RELEASE && !e->button.double_click);
    /* A wheel with Ctrl in the message's own key state, as a touchpad's pinch is sent. */
    n = send_and_pump(&f, WM_MOUSEWHEEL, MK_CONTROL | (WPARAM)(uint16_t)-240 << 16, 0, events, 64);
    FX_CHECK((e = find(events, n, FX_PLATFORM_EVENT_SCROLL)) && e->scroll.y == -2 && (e->scroll.mods & FX_PLATFORM_MOD_CONTROL));
    n = send_and_pump(&f, WM_MOUSEHWHEEL, (WPARAM)120 << 16, 0, events, 64);
    FX_CHECK((e = find(events, n, FX_PLATFORM_EVENT_SCROLL)) && e->scroll.x == 1 && e->scroll.y == 0);
    /* The pointer moves, and says by how much. */
    send_and_pump(&f, WM_MOUSEMOVE, 0, 5 | 5 << 16, events, 64);
    n = send_and_pump(&f, WM_MOUSEMOVE, 0, 8 | 9 << 16, events, 64);
    FX_CHECK((e = find(events, n, FX_PLATFORM_EVENT_CURSOR)) && e->cursor.x == 8 && e->cursor.dx == 3 && e->cursor.dy == 4);
    /* A button held keeps the mouse, so its release is heard outside the window too, until the last one is up. */
    HWND hwnd = (HWND)fx_platform_window_native(f.ctx, f.win);
    send_and_pump(&f, WM_LBUTTONDOWN, MK_LBUTTON, 5 | 5 << 16, events, 64);
    FX_CHECK(GetCapture() == hwnd);
    send_and_pump(&f, WM_RBUTTONDOWN, MK_LBUTTON | MK_RBUTTON, 5 | 5 << 16, events, 64);
    send_and_pump(&f, WM_LBUTTONUP, MK_RBUTTON, 5 | 5 << 16, events, 64);
    FX_CHECK(GetCapture() == hwnd);
    send_and_pump(&f, WM_RBUTTONUP, 0, 5 | 5 << 16, events, 64);
    FX_CHECK(GetCapture() != hwnd);
    /* The pointer says when it leaves the window, and when it is back. */
    n = send_and_pump(&f, WM_MOUSELEAVE, 0, 0, events, 64);
    FX_CHECK((e = find(events, n, FX_PLATFORM_EVENT_CURSOR_ENTER)) && !e->state.value);
    n = send_and_pump(&f, WM_MOUSEMOVE, 0, 8 | 9 << 16, events, 64);
    FX_CHECK((e = find(events, n, FX_PLATFORM_EVENT_CURSOR_ENTER)) && e->state.value && find(events, n, FX_PLATFORM_EVENT_CURSOR));
    /* Closing asks; it does not close. */
    n = send_and_pump(&f, WM_CLOSE, 0, 0, events, 64);
    FX_CHECK(find(events, n, FX_PLATFORM_EVENT_CLOSE) && fx_platform_window_alive(f.ctx, f.win));
    /* Iconifying is one iconify and no size; coming back says what it left. */
    ShowWindow((HWND)fx_platform_window_native(f.ctx, f.win), SW_SHOWMINNOACTIVE);
    n = pump_all(f.ctx, events, 64);
    FX_CHECK((e = find(events, n, FX_PLATFORM_EVENT_ICONIFY)) && e->state.value && !find(events, n, FX_PLATFORM_EVENT_RESIZE));
    ShowWindow((HWND)fx_platform_window_native(f.ctx, f.win), SW_RESTORE);
    n = pump_all(f.ctx, events, 64);
    FX_CHECK((e = find(events, n, FX_PLATFORM_EVENT_ICONIFY)) && !e->state.value);
    /* A title is the window's text, as Windows reads it back. */
    wchar_t title[16];
    FX_CHECK(fx_platform_window_set_title(f.ctx, f.win, "h\xC3\xA9llo") == FX_PLATFORM_OK);
    FX_CHECK(GetWindowTextW((HWND)fx_platform_window_native(f.ctx, f.win), title, 16) == 5 && !wcscmp(title, L"héllo"));
    /* The program's icon: a test has none. */
    FX_CHECK(!fx_platform_program_icon(f.ctx));
    fixture_close(&f);
}
#endif

void test_backend(void) {
    test_waking();
#if FX_PLATFORM_WINDOWS
    test_messages();
#endif
}

FILE_FAILURES(backend)
