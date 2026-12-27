/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Windows on this machine's windowing system: their state, frame, the pointer,
 * monitors and fullscreen, OpenGL, text input and the clipboard. Each call is
 * done or refused by name; a window that is not there refuses every one. */
#include "platform_test.h"

#if FX_PLATFORM_WINDOWS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

static void settle(fx_platform_context *ctx, int pumps, int32_t ms) {
    for (int i = 0; i < pumps; i++) fx_platform_pump_wait(ctx, ms);
}

void test_windows(void) {
    fixture f;
    if (!fixture_open(&f, false, NULL)) return;
    fx_platform_context *ctx = f.ctx;
    fx_platform_window w = f.win;
    ALLOWED(fx_platform_window_iconify(ctx, w));
    ALLOWED(fx_platform_window_restore(ctx, w));
    ALLOWED(fx_platform_window_maximize(ctx, w));
    ALLOWED(fx_platform_window_restore(ctx, w));
    ALLOWED(fx_platform_window_request_attention(ctx, w));
    ALLOWED(fx_platform_window_set_opacity(ctx, w, 0.5f));
    ALLOWED(fx_platform_window_set_opacity(ctx, w, 1));
    ALLOWED(fx_platform_window_set_size_limits(ctx, w, 200, 150, 0, 0));
    ALLOWED(fx_platform_window_set_size_limits(ctx, w, 0, 0, 0, 0));
    ALLOWED(fx_platform_window_set_position(ctx, w, 120, 80));
    ALLOWED(fx_platform_window_set_size(ctx, w, 320, 240));
    settle(ctx, 5, 0);

    /* The frame, the edges and the stack change, and the size does not. */
    FX_CHECK(fx_platform_window_decorated(ctx, w) && fx_platform_window_resizable(ctx, w) && !fx_platform_window_topmost(ctx, w));
    uint32_t before[2], after[2];
    fx_platform_window_size(ctx, w, &before[0], &before[1]);
    if (!fx_platform_window_set_decorated(ctx, w, false)) FX_CHECK(!fx_platform_window_decorated(ctx, w));
    if (!fx_platform_window_set_resizable(ctx, w, false)) FX_CHECK(!fx_platform_window_resizable(ctx, w));
    if (!fx_platform_window_set_topmost(ctx, w, true)) FX_CHECK(fx_platform_window_topmost(ctx, w));
    settle(ctx, 5, 0);
    fx_platform_window_size(ctx, w, &after[0], &after[1]);
    FX_CHECK(before[0] == after[0] && before[1] == after[1]);
    ALLOWED(fx_platform_window_set_decorated(ctx, w, true));
    ALLOWED(fx_platform_window_set_resizable(ctx, w, true));
    ALLOWED(fx_platform_window_set_topmost(ctx, w, false));
    settle(ctx, 5, 0);
    fx_platform_window_size(ctx, w, &after[0], &after[1]);
    FX_CHECK(before[0] == after[0] && before[1] == after[1]);

    /* Keeping the screen on, and letting it go. */
    if (!fx_platform_set_keep_awake(ctx, true)) {
        FX_CHECK(fx_platform_keep_awake(ctx));
        FX_CHECK(fx_platform_set_keep_awake(ctx, false) == FX_PLATFORM_OK && !fx_platform_keep_awake(ctx));
    }

    /* A size that was set reads back, scaled by the monitor's. */
    if (!fx_platform_window_set_size(ctx, w, 512, 384)) {
        float sx, sy;
        uint32_t fw = 0, fh = 0;
        for (int i = 0; i < 50 && !(fw == 512 && fh == 384); i++) settle(ctx, 1, 20), fx_platform_window_framebuffer_size(ctx, w, &fw, &fh);
        fx_platform_window_content_scale(ctx, w, &sx, &sy);
        FX_CHECK((fw == 512 && fh == 384) || (fw == (uint32_t)lroundf(512 * sx) && fh == (uint32_t)lroundf(384 * sy)));
    }
    /* A window outside new limits is brought inside them: at once on Windows, once the server has done it on X11. */
    if (!fx_platform_window_set_size_limits(ctx, w, 600, 450, 0, 0)) {
        float sx, sy;
        uint32_t fw = 0, fh = 0;
        fx_platform_window_content_scale(ctx, w, &sx, &sy);
        fx_platform_window_framebuffer_size(ctx, w, &fw, &fh);
        for (int i = 0; i < 50 && fw < 600; i++) settle(ctx, 1, 20), fx_platform_window_framebuffer_size(ctx, w, &fw, &fh);
        FX_CHECK((fw == 600 && fh == 450) || (fw == (uint32_t)lroundf(600 * sx) && fh == (uint32_t)lroundf(450 * sy)));
        fx_platform_window_set_size_limits(ctx, w, 0, 0, 0, 0);
    }
    /* Restoring a window iconified from maximized brings it back at its own size - where the
     * system says it was iconified: Wayland never tells a client, nor lets it come back itself. */
    if (!fx_platform_window_maximize(ctx, w)) {
        for (int i = 0; i < 20 && !fx_platform_window_is_maximized(ctx, w); i++) settle(ctx, 1, 10);
        if (fx_platform_window_is_maximized(ctx, w) && !fx_platform_window_iconify(ctx, w)) {
            for (int i = 0; i < 20 && !fx_platform_window_is_iconified(ctx, w); i++) settle(ctx, 1, 10);
            bool seen = fx_platform_window_is_iconified(ctx, w);
            FX_CHECK(fx_platform_window_restore(ctx, w) == FX_PLATFORM_OK);
            for (int i = 0; seen && i < 50 && (fx_platform_window_is_iconified(ctx, w) || fx_platform_window_is_maximized(ctx, w)); i++) settle(ctx, 1, 20);
            FX_CHECK(!seen || (!fx_platform_window_is_iconified(ctx, w) && !fx_platform_window_is_maximized(ctx, w)));
        }
    }
    /* Which monitor it is on. */
    size_t monitors;
    fx_platform_monitors(ctx, &monitors);
    ptrdiff_t on = fx_platform_window_monitor(ctx, w);
    FX_CHECK(monitors ? on >= 0 && (size_t)on < monitors : on == -1);
    /* An icon in every size, or none. */
    uint8_t small[16 * 16 * 4], large[32 * 32 * 4];
    memset(small, 0x20, sizeof small), memset(large, 0x90, sizeof large);
    fx_platform_image icons[2] = {{small, 16, 16, 0, 0}, {large, 32, 32, 0, 0}};
    if (!fx_platform_window_set_icon(ctx, w, icons, 2)) FX_CHECK(fx_platform_window_set_icon(ctx, w, NULL, 0) == FX_PLATFORM_OK);
    fx_platform_image too_big = {large, 257, 16, 0, 0};
    FX_CHECK(fx_platform_window_set_icon(ctx, w, &too_big, 1) == FX_PLATFORM_UNAVAILABLE);
    /* A desktop has no safe area to speak of. */
    fx_platform_insets edges = fx_platform_window_safe_area(ctx, w);
    FX_CHECK(!edges.left && !edges.top && !edges.right && !edges.bottom);
    FX_CHECK(fx_platform_window_native(ctx, w) != 0);
    fixture_close(&f);

    /* A position that was set reads back, on a window shown. */
    if (!fixture_open(&f, true, NULL)) return;
    settle(f.ctx, 20, 10);
    if (!fx_platform_window_set_position(f.ctx, f.win, 150, 120)) {
        int32_t x = 0, y = 0;
        for (int i = 0; i < 50 && !x && !y; i++) settle(f.ctx, 1, 20), fx_platform_window_position(f.ctx, f.win, &x, &y);
        FX_CHECK(x || y);
    }
    fixture_close(&f);

    /* A window that is not there refuses every call. */
    fx_platform_context *none = fx_platform_create(FX_PLATFORM_BACKEND_NONE, NULL);
    FX_REQUIRE(none);
    fx_platform_window stale = 999;
    FX_CHECK(fx_platform_window_set_position(none, stale, 0, 0) == FX_PLATFORM_UNAVAILABLE);
    FX_CHECK(fx_platform_window_set_size(none, stale, 1, 1) == FX_PLATFORM_UNAVAILABLE);
    FX_CHECK(fx_platform_window_iconify(none, stale) == FX_PLATFORM_UNAVAILABLE && fx_platform_window_maximize(none, stale) == FX_PLATFORM_UNAVAILABLE);
    FX_CHECK(fx_platform_window_restore(none, stale) == FX_PLATFORM_UNAVAILABLE && fx_platform_window_focus(none, stale) == FX_PLATFORM_UNAVAILABLE);
    FX_CHECK(fx_platform_window_request_attention(none, stale) == FX_PLATFORM_UNAVAILABLE);
    FX_CHECK(fx_platform_window_set_size_limits(none, stale, 0, 0, 0, 0) == FX_PLATFORM_UNAVAILABLE);
    FX_CHECK(fx_platform_window_set_opacity(none, stale, 1) == FX_PLATFORM_UNAVAILABLE);
    FX_CHECK(fx_platform_window_set_icon(none, stale, NULL, 0) == FX_PLATFORM_UNAVAILABLE);
    int32_t px = 7, py = 7;
    fx_platform_window_position(none, stale, &px, &py);
    FX_CHECK(px == 0 && py == 0 && !fx_platform_window_is_iconified(none, stale) && !fx_platform_window_is_maximized(none, stale));
    FX_CHECK(!fx_platform_window_is_focused(none, stale) && fx_platform_window_native(none, stale) == 0);
    fx_platform_destroy(none);
}

void test_cursor(void) {
    fixture f;
    if (fixture_open(&f, false, NULL)) {
        fx_platform_context *ctx = f.ctx;
        fx_platform_window w = f.win;
        FX_CHECK(fx_platform_window_cursor_mode(ctx, w) == FX_PLATFORM_CURSOR_NORMAL);
        const fx_platform_cursor_mode modes[] = {FX_PLATFORM_CURSOR_HIDDEN, FX_PLATFORM_CURSOR_CAPTURED, FX_PLATFORM_CURSOR_DISABLED,
                                                 FX_PLATFORM_CURSOR_CONFINED_HIDDEN, FX_PLATFORM_CURSOR_NORMAL, FX_PLATFORM_CURSOR_NORMAL};
        for (size_t i = 0; i < FX_COUNT(modes); i++)
            if (!fx_platform_window_set_cursor_mode(ctx, w, modes[i])) FX_CHECK(fx_platform_window_cursor_mode(ctx, w) == modes[i]);
        bool granted = fx_platform_window_set_raw_mouse_motion(ctx, w, true);
        FX_CHECK(granted == fx_platform_window_raw_mouse_motion(ctx, w));
        fx_platform_window_set_raw_mouse_motion(ctx, w, false);
        FX_CHECK(!fx_platform_window_raw_mouse_motion(ctx, w));
        /* Every shape, or refused where the system has none like it. */
        for (int s = FX_PLATFORM_CURSOR_ARROW; s <= FX_PLATFORM_CURSOR_HSPLIT; s++) {
            fx_platform_error err = fx_platform_window_set_cursor_shape(ctx, w, (fx_platform_cursor_shape)s);
            FX_CHECK(!err || (err == FX_PLATFORM_UNAVAILABLE && (s == FX_PLATFORM_CURSOR_RESIZE_NWSE || s == FX_PLATFORM_CURSOR_RESIZE_NESW ||
                                                                  s == FX_PLATFORM_CURSOR_NOT_ALLOWED || s == FX_PLATFORM_CURSOR_CAN_DROP)));
        }
        uint8_t pixels[16 * 16 * 4];
        memset(pixels, 0xFF, sizeof pixels);
        fx_platform_image image = {pixels, 16, 16, 8, 8};
        ALLOWED(fx_platform_window_set_cursor_image(ctx, w, &image));
        ALLOWED(fx_platform_window_set_cursor_image(ctx, w, NULL));
        image.hot_x = 16; /* a hot spot outside the image */
        FX_CHECK(fx_platform_window_set_cursor_image(ctx, w, &image) == FX_PLATFORM_UNAVAILABLE);
        image.hot_x = 0, image.width = 257;
        FX_CHECK(fx_platform_window_set_cursor_image(ctx, w, &image) == FX_PLATFORM_UNAVAILABLE);
        ALLOWED(fx_platform_window_set_cursor_pos(ctx, w, 50, 40));
        fixture_close(&f);
    }
    /* A window that is not there: refused, and the mode left alone. */
    fx_platform_context *none = fx_platform_create(FX_PLATFORM_BACKEND_NONE, NULL);
    FX_REQUIRE(none);
    FX_CHECK(fx_platform_window_set_cursor_mode(none, 1, FX_PLATFORM_CURSOR_DISABLED) == FX_PLATFORM_UNAVAILABLE);
    FX_CHECK(fx_platform_window_cursor_mode(none, 1) == FX_PLATFORM_CURSOR_NORMAL);
    FX_CHECK(fx_platform_window_set_cursor_pos(none, 1, 0, 0) == FX_PLATFORM_UNAVAILABLE);
    FX_CHECK(fx_platform_window_set_cursor_shape(none, 1, FX_PLATFORM_CURSOR_IBEAM) == FX_PLATFORM_UNAVAILABLE);
    FX_CHECK(fx_platform_window_set_cursor_image(none, 1, NULL) == FX_PLATFORM_UNAVAILABLE);
    FX_CHECK(!fx_platform_window_set_raw_mouse_motion(none, 1, true) && !fx_platform_window_raw_mouse_motion(none, 1));
    fx_platform_destroy(none);
}

static const fx_platform_event *heard(const fx_platform_event *events, size_t n, fx_platform_event_kind kind) {
    for (size_t i = 0; i < n; i++)
        if (events[i].kind == kind) return &events[i];
    return NULL;
}

/* A window that another program shows: hidden, and none the wiser. */
void test_elsewhere(void) {
    fixture f;
    fx_platform_elsewhere there = {900, 600, 1.5f, false}, asked;
    if (fixture_open(&f, true, NULL)) {
        fx_platform_context *ctx = f.ctx;
        fx_platform_window w = f.win;
        fx_platform_event events[64];
        settle(ctx, 20, 10);
        uint32_t before[2], now[2];
        float scale[2];
        fx_platform_window_framebuffer_size(ctx, w, &before[0], &before[1]);
        FX_CHECK(!fx_platform_window_is_elsewhere(ctx, w, NULL));
        FX_CHECK(fx_platform_window_send(ctx, w, &(fx_platform_event){.kind = FX_PLATFORM_EVENT_KEY}) == FX_PLATFORM_UNAVAILABLE);
        ALLOWED(fx_platform_window_set_cursor_mode(ctx, w, FX_PLATFORM_CURSOR_DISABLED));
        pump_all(ctx, events, 64);
        fx_platform_error err = fx_platform_window_show_elsewhere(ctx, w, &there);
        if (err) { /* a system whose windows cannot be hidden */
            FX_CHECK(err == FX_PLATFORM_UNAVAILABLE && !fx_platform_window_is_elsewhere(ctx, w, NULL));
            fixture_close(&f);
            return;
        }
        FX_CHECK(fx_platform_window_is_elsewhere(ctx, w, &asked) && asked.width == 900 && asked.height == 600 && asked.scale == 1.5f && !asked.focused);
        /* It answers as the one that is seen, and says so. */
        fx_platform_window_framebuffer_size(ctx, w, &now[0], &now[1]);
        FX_CHECK(now[0] == 900 && now[1] == 600);
        fx_platform_window_size(ctx, w, &now[0], &now[1]);
        FX_CHECK(now[0] == 600 && now[1] == 400);
        fx_platform_window_content_scale(ctx, w, &scale[0], &scale[1]);
        FX_CHECK(scale[0] == 1.5f && scale[1] == 1.5f && !fx_platform_window_is_focused(ctx, w));
        size_t n = pump_all(ctx, events, 64);
        const fx_platform_event *e = heard(events, n, FX_PLATFORM_EVENT_FRAMEBUFFER_RESIZE);
        FX_CHECK(e && e->window == w && e->size.width == 900 && e->size.height == 600);
        FX_CHECK((e = heard(events, n, FX_PLATFORM_EVENT_SCALE)) || before[0] == 600);
#if FX_PLATFORM_WINDOWS
        HWND hwnd = (HWND)fx_platform_window_native(ctx, w);
        FX_CHECK(!IsWindowVisible(hwnd));
        POINT pointer, after;
        GetCursorPos(&pointer);
        RECT clip, desk = {GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN), 0, 0};
        DEVMODEW mode = {.dmSize = sizeof mode}, still = {.dmSize = sizeof still};
        EnumDisplaySettingsW(NULL, ENUM_CURRENT_SETTINGS, &mode);
#endif
        /* What the program asks is kept, and shows nothing. */
        FX_CHECK(fx_platform_window_cursor_mode(ctx, w) == FX_PLATFORM_CURSOR_DISABLED);
        FX_CHECK(fx_platform_window_set_cursor_mode(ctx, w, FX_PLATFORM_CURSOR_CAPTURED) == FX_PLATFORM_OK);
        FX_CHECK(fx_platform_window_cursor_mode(ctx, w) == FX_PLATFORM_CURSOR_CAPTURED);
        FX_CHECK(fx_platform_window_set_cursor_pos(ctx, w, 5, 5) == FX_PLATFORM_OK);
        FX_CHECK(fx_platform_window_set_cursor_shape(ctx, w, FX_PLATFORM_CURSOR_IBEAM) == FX_PLATFORM_OK && fx_platform_window_cursor_shape(ctx, w) == FX_PLATFORM_CURSOR_IBEAM);
        FX_CHECK(fx_platform_window_set_text_input_area(ctx, w, 10, 20, 2, 16) == FX_PLATFORM_OK && fx_platform_window_text_input_area(ctx, w).y == 20);
        fx_platform_window_show(ctx, w);
        FX_CHECK(fx_platform_window_focus(ctx, w) == FX_PLATFORM_OK && fx_platform_window_iconify(ctx, w) == FX_PLATFORM_OK && !fx_platform_window_is_iconified(ctx, w));
        FX_CHECK(fx_platform_window_maximize(ctx, w) == FX_PLATFORM_OK && fx_platform_window_is_maximized(ctx, w));
        FX_CHECK(fx_platform_window_restore(ctx, w) == FX_PLATFORM_OK && !fx_platform_window_is_maximized(ctx, w));
        size_t monitors;
        fx_platform_monitors(ctx, &monitors);
        if (monitors) {
            fx_platform_fullscreen whole = {FX_PLATFORM_EXCLUSIVE, 0, {640, 480, 32, 0}};
            FX_CHECK(fx_platform_window_set_fullscreen(ctx, w, &whole) == FX_PLATFORM_OK && fx_platform_window_fullscreen(ctx, w).kind == FX_PLATFORM_EXCLUSIVE);
            whole.kind = FX_PLATFORM_WINDOWED;
            FX_CHECK(fx_platform_window_set_fullscreen(ctx, w, &whole) == FX_PLATFORM_OK && fx_platform_window_fullscreen(ctx, w).kind == FX_PLATFORM_WINDOWED);
        }
        ALLOWED(fx_platform_window_set_size(ctx, w, 320, 240));
        n = pump_all(ctx, events, 64);
        FX_CHECK(!heard(events, n, FX_PLATFORM_EVENT_FRAMEBUFFER_RESIZE) && !heard(events, n, FX_PLATFORM_EVENT_FOCUS) && !heard(events, n, FX_PLATFORM_EVENT_MAXIMIZE));
#if FX_PLATFORM_WINDOWS
        FX_CHECK(!IsWindowVisible(hwnd) && GetForegroundWindow() != hwnd);
        EnumDisplaySettingsW(NULL, ENUM_CURRENT_SETTINGS, &still);
        FX_CHECK(mode.dmPelsWidth == still.dmPelsWidth && mode.dmPelsHeight == still.dmPelsHeight);
        GetCursorPos(&after), GetClipCursor(&clip);
        FX_CHECK(clip.left <= desk.left && clip.top <= desk.top); /* the pointer is free */
        (void)pointer, (void)after;
#endif
        /* What is done to its picture is heard as though it were done here, and only what a person does. */
        FX_CHECK(fx_platform_window_send(ctx, w, &(fx_platform_event){.kind = FX_PLATFORM_EVENT_KEY, .key = {FX_PLATFORM_KEY_A, FX_PLATFORM_KEY_A, 30, FX_PLATFORM_PRESS, 0}}) == FX_PLATFORM_OK);
        FX_CHECK(fx_platform_window_send(ctx, w, &(fx_platform_event){.kind = FX_PLATFORM_EVENT_CURSOR, .cursor = {120, 80, 4, 2, false}}) == FX_PLATFORM_OK);
        FX_CHECK(fx_platform_window_send(ctx, w, &(fx_platform_event){.kind = FX_PLATFORM_EVENT_DROP}) == FX_PLATFORM_UNAVAILABLE);
        /* It is there already, and nothing is waited for. */
        const int32_t forever = -1;
        FX_CHECK(fx_platform_pump_wait(ctx, forever) == FX_PLATFORM_OK);
        for (n = 0; n < FX_COUNT(events) && fx_platform_poll(ctx, &events[n]);) n++;
        e = heard(events, n, FX_PLATFORM_EVENT_KEY);
        FX_CHECK(e && e->window == w && e->key.key == FX_PLATFORM_KEY_A && fx_platform_key_down(ctx, FX_PLATFORM_KEY_A));
        double x, y;
        fx_platform_cursor_pos(ctx, &x, &y);
        FX_CHECK((e = heard(events, n, FX_PLATFORM_EVENT_CURSOR)) && e->cursor.dx == 4 && x == 120 && y == 80);
        /* The keys come and go, and a key held goes with them. */
        there.focused = true;
        FX_CHECK(fx_platform_window_show_elsewhere(ctx, w, &there) == FX_PLATFORM_OK && fx_platform_window_is_focused(ctx, w));
        n = pump_all(ctx, events, 64);
        FX_CHECK((e = heard(events, n, FX_PLATFORM_EVENT_FOCUS)) && e->state.value && !heard(events, n, FX_PLATFORM_EVENT_FRAMEBUFFER_RESIZE));
        there.focused = false;
        fx_platform_window_show_elsewhere(ctx, w, &there);
        n = pump_all(ctx, events, 64);
        FX_CHECK((e = heard(events, n, FX_PLATFORM_EVENT_FOCUS)) && !e->state.value && !fx_platform_key_down(ctx, FX_PLATFORM_KEY_A));
        there.width = 0;
        FX_CHECK(fx_platform_window_show_elsewhere(ctx, w, &there) == FX_PLATFORM_UNAVAILABLE && fx_platform_window_is_elsewhere(ctx, w, NULL));
        /* Back on the screen, as it was last asked to be. */
        fx_platform_window_set_cursor_mode(ctx, w, FX_PLATFORM_CURSOR_NORMAL);
        FX_CHECK(fx_platform_window_show_elsewhere(ctx, w, NULL) == FX_PLATFORM_OK && !fx_platform_window_is_elsewhere(ctx, w, NULL));
        FX_CHECK(fx_platform_window_show_elsewhere(ctx, w, NULL) == FX_PLATFORM_OK);
        n = pump_all(ctx, events, 64);
        FX_CHECK(heard(events, n, FX_PLATFORM_EVENT_FRAMEBUFFER_RESIZE) != NULL);
#if FX_PLATFORM_WINDOWS
        FX_CHECK(IsWindowVisible(hwnd));
        fx_platform_window_framebuffer_size(ctx, w, &now[0], &now[1]);
        FX_CHECK(now[0] == 320 && now[1] == 240);
#endif
        fixture_close(&f);
    }
    /* One never shown stays hidden through it. */
    if (fixture_open(&f, false, NULL)) {
        there = (fx_platform_elsewhere){640, 360, 0, true};
        if (!fx_platform_window_show_elsewhere(f.ctx, f.win, &there)) {
            float x, y;
            fx_platform_window_content_scale(f.ctx, f.win, &x, &y);
            FX_CHECK(x == 1 && y == 1 && fx_platform_window_is_focused(f.ctx, f.win));
            FX_CHECK(fx_platform_window_show_elsewhere(f.ctx, f.win, NULL) == FX_PLATFORM_OK && !fx_platform_window_is_focused(f.ctx, f.win));
#if FX_PLATFORM_WINDOWS
            FX_CHECK(!IsWindowVisible((HWND)fx_platform_window_native(f.ctx, f.win)));
#endif
        }
        fixture_close(&f);
    }
    fx_platform_context *none = fx_platform_create(FX_PLATFORM_BACKEND_NONE, NULL);
    FX_REQUIRE(none);
    there = (fx_platform_elsewhere){640, 360, 1, true};
    FX_CHECK(fx_platform_window_show_elsewhere(none, 1, &there) == FX_PLATFORM_UNAVAILABLE && !fx_platform_window_is_elsewhere(none, 1, &there) && !there.width);
    FX_CHECK(fx_platform_window_send(none, 1, &(fx_platform_event){.kind = FX_PLATFORM_EVENT_CLOSE}) == FX_PLATFORM_UNAVAILABLE);
    FX_CHECK(fx_platform_window_cursor_shape(none, 1) == FX_PLATFORM_CURSOR_ARROW && !fx_platform_window_text_input_area(none, 1).width);
    fx_platform_destroy(none);
}

void test_monitors(void) {
    fixture f;
    if (!fixture_open(&f, false, NULL)) return;
    fx_platform_context *ctx = f.ctx;
    size_t n;
    const fx_platform_monitor *list = fx_platform_monitors(ctx, &n);
    for (size_t i = 0; i < n; i++) {
        const fx_platform_monitor *m = &list[i];
        FX_CHECK(m->bounds.width > 0 && m->bounds.height > 0 && m->scale_x > 0 && m->scale_y > 0);
        FX_CHECK(m->work_area.width <= m->bounds.width && m->work_area.height <= m->bounds.height);
        FX_CHECK(m->work_area.x >= m->bounds.x && m->work_area.y >= m->bounds.y);
        FX_CHECK(strlen(m->name) < sizeof m->name);
        size_t modes;
        const fx_platform_video_mode *mode = fx_platform_monitor_modes(ctx, i, &modes);
        FX_CHECK(modes > 0);
        for (size_t k = 0; k < modes; k++) FX_CHECK(mode[k].width > 0 && mode[k].height > 0);
        /* No two monitors claim the same pixel. */
        for (size_t j = i + 1; j < n; j++) {
            const fx_platform_rect a = m->bounds, b = list[j].bounds;
            FX_CHECK(a.x + (int64_t)a.width <= b.x || b.x + (int64_t)b.width <= a.x || a.y + (int64_t)a.height <= b.y || b.y + (int64_t)b.height <= a.y);
        }
    }
    FX_CHECK(fx_platform_monitor_modes(ctx, n, &n) == NULL && n == 0);
    /* Rebuilt, the list says the same. */
    fx_platform_monitors(ctx, &n);
    size_t before = n;
    FX_CHECK(fx_platform_refresh_monitors(ctx) == FX_PLATFORM_OK);
    list = fx_platform_monitors(ctx, &n);
    FX_CHECK(n == before);
    /* The primary is one of them. */
    ptrdiff_t primary = fx_platform_primary_monitor(ctx);
    FX_CHECK(n ? primary >= 0 && (size_t)primary < n : primary == -1);
    if (n) FX_CHECK(fx_platform_monitor_at(ctx, list[primary].bounds.x, list[primary].bounds.y) >= 0);
    /* Fullscreen and back, or refused. */
    fx_platform_fullscreen wanted = {FX_PLATFORM_BORDERLESS, n + 5, {0}};
    FX_CHECK(fx_platform_window_set_fullscreen(ctx, f.win, &wanted) == FX_PLATFORM_UNAVAILABLE);
    wanted.monitor = 0;
    fx_platform_error err = fx_platform_window_set_fullscreen(ctx, f.win, &wanted);
    FX_CHECK(err == FX_PLATFORM_OK || err == FX_PLATFORM_UNAVAILABLE);
    if (!err) {
        FX_CHECK(fx_platform_window_fullscreen(ctx, f.win).kind == FX_PLATFORM_BORDERLESS);
        settle(ctx, 20, 5);
        wanted.kind = FX_PLATFORM_WINDOWED;
        FX_CHECK(fx_platform_window_set_fullscreen(ctx, f.win, &wanted) == FX_PLATFORM_OK);
        FX_CHECK(fx_platform_window_fullscreen(ctx, f.win).kind == FX_PLATFORM_WINDOWED);
    }
    fixture_close(&f);
}

typedef void(FX_PLATFORM_GL_CALL *gen_textures_fn)(int, uint32_t *);
typedef void(FX_PLATFORM_GL_CALL *bind_texture_fn)(uint32_t, uint32_t);
typedef uint8_t(FX_PLATFORM_GL_CALL *is_texture_fn)(uint32_t);

void test_gl(void) {
    fixture f;
    if (fixture_open(&f, false, NULL)) {
        fx_platform_gl_config config;
        FX_CHECK(fx_platform_window_make_current(f.ctx, f.win) == FX_PLATFORM_UNAVAILABLE);
        FX_CHECK(fx_platform_window_swap_buffers(f.ctx, f.win) == FX_PLATFORM_UNAVAILABLE);
        FX_CHECK(fx_platform_window_set_swap_interval(f.ctx, f.win, 1) == FX_PLATFORM_UNAVAILABLE);
        FX_CHECK(!fx_platform_window_gl_config(f.ctx, f.win, &config));
        /* The Vulkan surface, refused when the loader has no entry point. */
        uint64_t surface = 0;
        FX_CHECK(fx_platform_window_create_vulkan_surface(f.ctx, f.win, 0, NULL, NULL, &surface) == FX_PLATFORM_UNAVAILABLE);
        fixture_close(&f);
    }
    fx_platform_gl_config wanted = fx_platform_gl_config_default();
    if (!fixture_open(&f, false, &wanted)) return; /* no OpenGL 3.3 here */
    fx_platform_gl_config config;
    FX_CHECK(fx_platform_window_make_current(f.ctx, f.win) == FX_PLATFORM_OK);
    FX_CHECK(fx_platform_window_gl_config(f.ctx, f.win, &config) && config.api == FX_PLATFORM_OPENGL && config.major == 3);
    FX_CHECK(fx_platform_window_get_proc_address(f.ctx, f.win, "glClear") != NULL);      /* 1.1: opengl32's own */
    FX_CHECK(fx_platform_window_get_proc_address(f.ctx, f.win, "glGenBuffers") != NULL); /* past 1.1: the driver's */
    FX_CHECK(fx_platform_window_swap_buffers(f.ctx, f.win) == FX_PLATFORM_OK);
    ALLOWED(fx_platform_window_set_swap_interval(f.ctx, f.win, 1));
    ALLOWED(fx_platform_window_set_swap_interval(f.ctx, f.win, 0));
    ALLOWED(fx_platform_window_set_swap_interval(f.ctx, f.win, -1));
    fx_platform_clear_current(f.ctx);
    /* A second window sharing the first's objects. */
    fx_platform_window_desc desc = fx_platform_window_desc_default();
    desc.visible = false, desc.width = 64, desc.height = 64, desc.gl = &wanted, desc.share_gl_with = f.win;
    fx_platform_window second;
    if (fx_platform_window_create(f.ctx, &desc, &second) == FX_PLATFORM_OK) {
        FX_REQUIRE(fx_platform_window_make_current(f.ctx, f.win) == FX_PLATFORM_OK);
        gen_textures_fn gen = (gen_textures_fn)fx_platform_window_get_proc_address(f.ctx, f.win, "glGenTextures");
        bind_texture_fn bind = (bind_texture_fn)fx_platform_window_get_proc_address(f.ctx, f.win, "glBindTexture");
        uint32_t name = 0;
        gen(1, &name), bind(0x0DE1, name);
        FX_REQUIRE(fx_platform_window_make_current(f.ctx, second) == FX_PLATFORM_OK);
        is_texture_fn is = (is_texture_fn)fx_platform_window_get_proc_address(f.ctx, second, "glIsTexture");
        FX_CHECK(is(name));
        fx_platform_clear_current(f.ctx);
        fx_platform_window_destroy(f.ctx, second);
    }
    /* Destroyed, it refuses every GL call. */
    fx_platform_window_destroy(f.ctx, f.win);
    FX_CHECK(fx_platform_window_make_current(f.ctx, f.win) == FX_PLATFORM_UNAVAILABLE);
    FX_CHECK(fx_platform_window_get_proc_address(f.ctx, f.win, "glClear") == NULL);
    fixture_close(&f);
}

void test_text_input(void) {
    fixture f;
    if (!fixture_open(&f, false, NULL)) return;
    fx_platform_context *ctx = f.ctx;
    fx_platform_window w = f.win;
    FX_CHECK(!fx_platform_window_text_input(ctx, w));
    if (!fx_platform_window_set_text_input(ctx, w, true)) {
        FX_CHECK(fx_platform_window_text_input(ctx, w));
        FX_CHECK(fx_platform_window_set_text_input(ctx, w, true) == FX_PLATFORM_OK); /* twice is not an error */
        FX_CHECK(fx_platform_window_set_text_input(ctx, w, false) == FX_PLATFORM_OK && !fx_platform_window_text_input(ctx, w));
        FX_CHECK(fx_platform_window_set_text_input(ctx, w, false) == FX_PLATFORM_OK);
    }
    ALLOWED(fx_platform_window_set_text_input_area(ctx, w, 100, 50, 2, 18));
    ALLOWED(fx_platform_window_set_text_input_area(ctx, w, -5000, -5000, 1, 1));
    fx_platform_preedit composing;
    fx_platform_preedit_get(ctx, &composing);
    FX_CHECK(composing.len == 0 && composing.text[0] == 0 && composing.cursor_begin == -1);
    fx_platform_pump(ctx);
    fx_platform_preedit_get(ctx, &composing);
    FX_CHECK(composing.len == 0);
    fx_platform_window_destroy(ctx, w);
    FX_CHECK(fx_platform_window_set_text_input(ctx, w, true) == FX_PLATFORM_UNAVAILABLE && !fx_platform_window_text_input(ctx, w));
    FX_CHECK(fx_platform_window_set_text_input_area(ctx, w, 0, 0, 0, 0) == FX_PLATFORM_UNAVAILABLE);
    fixture_close(&f);
}

void test_clipboard(void) {
    fx_platform_context *none = fx_platform_create(FX_PLATFORM_BACKEND_NONE, NULL);
    FX_REQUIRE(none);
    const char *text;
    size_t len;
    FX_CHECK(fx_platform_set_clipboard_text(none, "text", 4) == FX_PLATFORM_UNAVAILABLE);
    FX_CHECK(fx_platform_clipboard_text(none, &text, &len) == FX_PLATFORM_UNAVAILABLE && len == 0 && !strcmp(text, ""));
    FX_CHECK(!fx_platform_has_clipboard_text(none));
    fx_platform_destroy(none);

    fx_platform_context *ctx = fx_platform_create(FX_PLATFORM_BACKEND_AUTO, NULL);
    if (!ctx) return;
    FX_CHECK(fx_platform_set_clipboard_text(ctx, "caf\xE9", 4) == FX_PLATFORM_UNAVAILABLE);
    FX_CHECK(fx_platform_set_clipboard_text(ctx, "\xFF", 1) == FX_PLATFORM_UNAVAILABLE);
    /* Read, not written: the clipboard is the user's. */
    if (!fx_platform_clipboard_text(ctx, &text, &len)) FX_CHECK(fx__utf8_valid(text, len) && !strstr(text, "\r\n") && strlen(text) == len);
    (void)fx_platform_has_clipboard_text(ctx);
    fx_platform_destroy(ctx);
}

FILE_FAILURES(window)
