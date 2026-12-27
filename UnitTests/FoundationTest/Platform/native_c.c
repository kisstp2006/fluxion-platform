/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The C API, end to end: the context with no windowing system and with this
 * machine's, text, polled input, controllers, dialogs; and in the other files
 * windows, the pointer, monitors, OpenGL, text input, the clipboard and the
 * backend's own events. */
#include "platform_test.h"

bool fixture_open(fixture *f, bool visible, const fx_platform_gl_config *gl) {
    if (!(f->ctx = fx_platform_create(FX_PLATFORM_BACKEND_AUTO, NULL))) return false;
    fx_platform_window_desc desc = fx_platform_window_desc_default();
    desc.title = "fluxion-platform test", desc.width = 400, desc.height = 300, desc.visible = visible, desc.gl = gl;
    if (fx_platform_window_create(f->ctx, &desc, &f->win) == FX_PLATFORM_OK) return true;
    fx_platform_destroy(f->ctx);
    return false;
}

void fixture_close(fixture *f) {
    fx_platform_destroy(f->ctx);
}

size_t pump_all(fx_platform_context *ctx, fx_platform_event *out, size_t cap) {
    fx_platform_pump(ctx);
    size_t n = 0;
    fx_platform_event e;
    while (fx_platform_poll(ctx, &e))
        if (n < cap) out[n++] = e;
    return n;
}

static fx_platform_context *headless(void) {
    fx_platform_error err = FX_PLATFORM_UNAVAILABLE;
    fx_platform_context *ctx = fx_platform_create(FX_PLATFORM_BACKEND_NONE, &err);
    FX_REQUIRE(ctx && err == FX_PLATFORM_OK);
    return ctx;
}

void test_context(void) {
    fx_platform_context *ctx = headless();
    FX_CHECK(fx_platform_backend_of(ctx) == FX_PLATFORM_BACKEND_NONE);
    FX_CHECK(fx_platform_window_count(ctx) == 0);
    fx_platform_event e;
    FX_CHECK(fx_platform_pump(ctx) == FX_PLATFORM_OK && !fx_platform_poll(ctx, &e));
    FX_CHECK(fx_platform_pump_wait(ctx, -1) == FX_PLATFORM_OK); /* no system to wait on: it returns */
    /* No system's settings: the usual ones. */
    fx_platform_scroll_lines lines = fx_platform_scroll_lines_get(ctx);
    FX_CHECK(lines.x == 3 && lines.y == 3 && !lines.page);
    FX_CHECK(fx_platform_double_click_time(ctx) == 400 && fx_platform_caret_blink_time(ctx) == 530);
    /* A window it cannot make, and an id that names nothing. */
    fx_platform_window w = 0;
    FX_CHECK(fx_platform_window_create(ctx, NULL, &w) == FX_PLATFORM_UNAVAILABLE && w == 0);
    FX_CHECK(!fx_platform_window_alive(ctx, 1) && fx_platform_window_should_close(ctx, 1));
    FX_CHECK(fx_platform_set_keep_awake(ctx, true) == FX_PLATFORM_UNAVAILABLE && !fx_platform_keep_awake(ctx));
    size_t count = 1;
    FX_CHECK(fx_platform_monitors(ctx, &count) == NULL && count == 0 && fx_platform_primary_monitor(ctx) == -1);
    FX_CHECK(fx_platform_vulkan_extensions(ctx, &count) == NULL && count == 0);
    fx_platform_destroy(ctx);

    /* A backend this build has not got, by name. */
    fx_platform_backend absent = FX_PLATFORM_WINDOWS ? FX_PLATFORM_BACKEND_WAYLAND : FX_PLATFORM_BACKEND_WIN32;
    fx_platform_error err = FX_PLATFORM_OK;
    FX_CHECK(fx_platform_create(absent, &err) == NULL && err == FX_PLATFORM_UNSUPPORTED);
    fx_platform_backend list[4];
    size_t supported = fx_platform_supported(list);
    for (size_t i = 0; i < supported; i++) FX_CHECK(list[i] != FX_PLATFORM_BACKEND_NONE && strcmp(fx_platform_backend_name(list[i]), "auto"));
    FX_CHECK(!strcmp(fx_platform_error_name(FX_PLATFORM_UNAVAILABLE), "unavailable") && !strcmp(fx_platform_error_name((fx_platform_error)99), "unknown"));
    FX_CHECK(fx_platform_abi_version() == FX_PLATFORM_ABI_VERSION);

    /* The machine's own: real settings. */
    if (!(ctx = fx_platform_create(FX_PLATFORM_BACKEND_AUTO, NULL))) return;
    lines = fx_platform_scroll_lines_get(ctx);
    FX_CHECK(lines.x >= 0 && lines.y >= 0 && (!lines.page || lines.y == 1));
    FX_CHECK(fx_platform_double_click_time(ctx) > 0);
    FX_CHECK(fx_platform_vulkan_extensions(ctx, &count) != NULL && count == 2);
    /* A window id names one window forever. */
    fx_platform_window_desc desc = fx_platform_window_desc_default();
    desc.visible = false;
    fx_platform_window a, b;
    if (fx_platform_window_create(ctx, &desc, &a) == FX_PLATFORM_OK) {
        FX_CHECK(fx_platform_window_alive(ctx, a) && fx_platform_window_count(ctx) == 1);
        fx_platform_window_destroy(ctx, a);
        FX_CHECK(!fx_platform_window_alive(ctx, a) && fx_platform_window_count(ctx) == 0);
        FX_REQUIRE(fx_platform_window_create(ctx, &desc, &b) == FX_PLATFORM_OK);
        FX_CHECK(b != a && !fx_platform_window_alive(ctx, a));
        /* A title that is not UTF-8 is refused before it reaches the system. */
        FX_CHECK(fx_platform_window_set_title(ctx, b, "caf\xE9") == FX_PLATFORM_UNAVAILABLE);
        FX_CHECK(fx_platform_window_set_title(ctx, b, "caf\xC3\xA9") == FX_PLATFORM_OK);
    }
    fx_platform_destroy(ctx);
}

void test_text(void) {
    /* UTF-16 to UTF-8: a pair is one character, a lone half U+FFFD, or WTF-8. */
    const uint16_t smile[] = {'a', 0xD83D, 0xDE00, 0xD800, 'b'};
    char out[32];
    size_t n = fx__utf16_to_utf8(smile, 5, out, sizeof out, false);
    FX_CHECK(n == fx__utf16_to_utf8_len(smile, 5, false) && n == 1 + 4 + 3 + 1 && !memcmp(out, "a\xF0\x9F\x98\x80\xEF\xBF\xBD" "b", n));
    n = fx__utf16_to_utf8(smile, 5, out, sizeof out, true);
    FX_CHECK(n == 9 && !memcmp(out + 5, "\xED\xA0\x80", 3));
    /* And back: WTF-8 only when asked, \r before a lone \n when asked. */
    uint16_t units[16];
    FX_CHECK(fx__utf8_to_utf16(out, n, units, 16, false, false) == -1);
    FX_CHECK(fx__utf8_to_utf16(out, n, units, 16, false, true) == 5 && !memcmp(units, smile, sizeof smile));
    FX_CHECK(fx__utf8_to_utf16("a\nb\r\nc", 6, NULL, 0, true, false) == 7);
    FX_CHECK(fx__utf8_to_utf16("\xC0\x80", 2, NULL, 0, false, false) == -1); /* overlong */
    /* Cut on a character's edge, never through one. */
    FX_CHECK(fx__utf8_truncate("a\xC3\xA9", 3, 2) == 1 && fx__utf8_truncate("abc", 3, 5) == 3);
    /* What the clipboard gives back: \n lines, no trailing zeros, U+FFFD for each broken piece. */
    fx__bytes text = {0};
    FX_REQUIRE(fx__bytes_append(&text, "a\r\nb\xFF" "c\xE2\x82\0\0", 10));
    FX_REQUIRE(fx__normalize_text(&text));
    FX_CHECK(text.len == 10 && !memcmp(text.items, "a\nb\xEF\xBF\xBD" "c\xEF\xBF\xBD", 10));
    free(text.items);
    /* Keys: names, and the letter a layout puts on a key. */
    FX_CHECK(!strcmp(fx_platform_key_name(FX_PLATFORM_KEY_A), "a") && !strcmp(fx_platform_key_name(FX_PLATFORM_KEY_KP_ENTER), "kp_enter"));
    FX_CHECK(fx_platform_key_name((fx_platform_key)200) == NULL);
    FX_CHECK(fx__virtual_from_letter(FX_PLATFORM_KEY_Q, 'a') == FX_PLATFORM_KEY_A);   /* AZERTY */
    FX_CHECK(fx__virtual_from_letter(FX_PLATFORM_KEY_A, 0) == FX_PLATFORM_KEY_UNKNOWN); /* a letter key typing no letter */
    FX_CHECK(fx__virtual_from_letter(FX_PLATFORM_KEY_F1, 0) == FX_PLATFORM_KEY_F1);
    FX_CHECK(fx__virtual_from_typed(FX_PLATFORM_KEY_Y, 'z') == FX_PLATFORM_KEY_Z);    /* QWERTZ */
    FX_CHECK(fx__has_word("WGL_A WGL_B_tear WGL_C", "WGL_B_tear") && !fx__has_word("WGL_A WGL_B_tear", "WGL_B") && !fx__has_word("x", ""));
}

static fx_platform_event key(fx_platform_key k, fx_platform_action action, uint32_t mods) {
    fx_platform_event e = {.kind = FX_PLATFORM_EVENT_KEY, .window = 1};
    e.key.key = k, e.key.action = action, e.key.mods = mods;
    return e;
}

void test_input(void) {
    fx_platform_context *ctx = headless();
    FX_CHECK(!fx_platform_key_down(ctx, FX_PLATFORM_KEY_W) && fx_platform_mods(ctx) == 0);
    fx_platform_event e = key(FX_PLATFORM_KEY_W, FX_PLATFORM_PRESS, FX_PLATFORM_MOD_SHIFT);
    fx__apply_input(ctx, &e);
    FX_CHECK(fx_platform_key_down(ctx, FX_PLATFORM_KEY_W) && fx_platform_mods(ctx) == FX_PLATFORM_MOD_SHIFT);
    e = key(FX_PLATFORM_KEY_W, FX_PLATFORM_REPEAT, 0);
    fx__apply_input(ctx, &e);
    FX_CHECK(fx_platform_key_down(ctx, FX_PLATFORM_KEY_W));
    e = key(FX_PLATFORM_KEY_W, FX_PLATFORM_RELEASE, 0);
    fx__apply_input(ctx, &e);
    FX_CHECK(!fx_platform_key_down(ctx, FX_PLATFORM_KEY_W)); /* a tap inside one frame is missed... */
    fx_platform_set_sticky_keys(ctx, true);
    e = key(FX_PLATFORM_KEY_E, FX_PLATFORM_PRESS, 0), fx__apply_input(ctx, &e);
    e = key(FX_PLATFORM_KEY_E, FX_PLATFORM_RELEASE, 0), fx__apply_input(ctx, &e);
    FX_CHECK(fx_platform_key_down(ctx, FX_PLATFORM_KEY_E) && !fx_platform_key_down(ctx, FX_PLATFORM_KEY_E)); /* ...but with sticky, read once */
    e = key((fx_platform_key)9999, FX_PLATFORM_PRESS, 0), fx__apply_input(ctx, &e);
    FX_CHECK(!fx_platform_key_down(ctx, (fx_platform_key)9999));
    /* The pointer. */
    e = (fx_platform_event){.kind = FX_PLATFORM_EVENT_MOUSE_BUTTON, .window = 1};
    e.button.button = FX_PLATFORM_MOUSE_RIGHT, e.button.action = FX_PLATFORM_PRESS, e.button.x = 10, e.button.y = 20;
    fx__apply_input(ctx, &e);
    double x, y;
    fx_platform_cursor_pos(ctx, &x, &y);
    FX_CHECK(fx_platform_mouse_down(ctx, FX_PLATFORM_MOUSE_RIGHT) && x == 10 && y == 20);
    e = (fx_platform_event){.kind = FX_PLATFORM_EVENT_CURSOR, .window = 1};
    e.cursor.x = 30, e.cursor.y = 40, fx__apply_input(ctx, &e);
    fx_platform_cursor_pos(ctx, &x, &y);
    FX_CHECK(x == 30 && y == 40);
    /* Losing focus lets go of everything. */
    e = key(FX_PLATFORM_KEY_A, FX_PLATFORM_PRESS, FX_PLATFORM_MOD_CONTROL), fx__apply_input(ctx, &e);
    e = (fx_platform_event){.kind = FX_PLATFORM_EVENT_FOCUS, .window = 1}, fx__apply_input(ctx, &e);
    FX_CHECK(!fx_platform_key_down(ctx, FX_PLATFORM_KEY_A) && !fx_platform_mouse_down(ctx, FX_PLATFORM_MOUSE_RIGHT) && fx_platform_mods(ctx) == 0);

    /* What is heard between pumps waits for the next one; paths do not. */
    fx_platform_event later = key(FX_PLATFORM_KEY_B, FX_PLATFORM_PRESS, 0);
    fx__push(ctx, &later);
    later = (fx_platform_event){.kind = FX_PLATFORM_EVENT_DROP, .window = 1};
    fx__push(ctx, &later);
    fx_platform_event got;
    FX_CHECK(!fx_platform_poll(ctx, &got)); /* not before the pump */
    fx_platform_pump(ctx);
    FX_CHECK(fx_platform_poll(ctx, &got) && got.kind == FX_PLATFORM_EVENT_KEY && got.key.key == FX_PLATFORM_KEY_B);
    FX_CHECK(!fx_platform_poll(ctx, &got));
    fx_platform_destroy(ctx);
}

void test_gamepads(void) {
    fx_platform_context *ctx = headless();
    const fx_platform_gamepad *pads = fx_platform_gamepads(ctx);
    FX_CHECK(!pads[0].connected && !strcmp(pads[0].guid, "00000000000000000000000000000000"));
    /* A made-up pad, read raw, then mapped by a database line. */
    fx_platform_gamepad *pad = &ctx->pads[0];
    pad->connected = true;
    memcpy(pad->guid, "0000000000000000000000000000ffff", 33);
    pad->axis_count = 3, pad->button_count = 2, pad->hat_count = 1;
    pad->raw_buttons[1] = true, pad->raw_axes[0] = 0.5f, pad->raw_axes[1] = -0.5f, pad->raw_axes[2] = 1, pad->raw_hats[0] = FX_PLATFORM_HAT_LEFT;
    const char db[] = "# A comment, a blank line, another system's line and ours.\n\n"
                      "0000000000000000000000000000ffff,Elsewhere,a:b0,platform:Plan 9,\n"
                      "0000000000000000000000000000ffff,Made up pad,a:b0,b:b1,leftx:a0,lefty:a1~,righty:-a1,lefttrigger:a2,dpleft:h0.8,dpup:h0.1,x:b9,\n"
                      "nonsense\n";
    FX_CHECK(fx_platform_update_gamepad_mappings(ctx, db, sizeof db - 1) == 1);
    FX_CHECK(fx_platform_update_gamepad_mappings(ctx, db, sizeof db - 1) == 1 && ctx->mapping_len == 1); /* one a device */
    FX_CHECK(pad->mapped && !pad->buttons[FX_PLATFORM_PAD_A] && pad->buttons[FX_PLATFORM_PAD_B]);
    FX_CHECK(pad->axes[FX_PLATFORM_PAD_LEFT_X] == 0.5f && pad->axes[FX_PLATFORM_PAD_LEFT_Y] == 0.5f); /* inverted */
    FX_CHECK(pad->axes[FX_PLATFORM_PAD_RIGHT_Y] == 0);                                                /* the negative half of -0.5: 0.5*2-1 */
    FX_CHECK(pad->axes[FX_PLATFORM_PAD_LEFT_TRIGGER] == 1);                                           /* (v+1)/2 */
    FX_CHECK(pad->buttons[FX_PLATFORM_PAD_DPAD_LEFT] && !pad->buttons[FX_PLATFORM_PAD_DPAD_UP]);
    FX_CHECK(!pad->buttons[FX_PLATFORM_PAD_X]); /* past the end of the device: not pressed */
    FX_CHECK(fx_platform_update_gamepad_mappings(ctx, "# nothing here\n", 15) == 0);
    /* Controller helpers. */
    FX_CHECK(fx_platform_axis_deadzone(0.1f, 0.2f) == 0 && fabsf(fx_platform_axis_deadzone(0.6f, 0.2f) - 0.5f) < 1e-6f);
    FX_CHECK(fx_platform_axis_deadzone(-1, 0.2f) == -1);
    char guid[33];
    fx__guid_from_usb(guid, 3, 0x045e, 0x028e, 0x0114);
    FX_CHECK(!strcmp(guid, "030000005e0400008e02000014010000"));
    FX_CHECK(fx__normalize_axis(0, 0, 255) == -1 && fx__normalize_axis(255, 0, 255) == 1 && fx__normalize_axis(5, 3, 3) == 0);
    fx__gamepad_clear(pad);
    FX_CHECK(!pad->connected && !pad->mapped && strlen(pad->guid) == 32);
    fx_platform_destroy(ctx);

    /* The machine's own: whatever is attached looks like a controller, and each was announced. */
    fixture f;
    if (!fixture_open(&f, false, NULL)) return;
    fx_platform_event events[64];
    size_t n = pump_all(f.ctx, events, 64), announced = 0, connected = 0;
    for (int i = 0; i < 8; i++) FX_CHECK(fx_platform_pump(f.ctx) == FX_PLATFORM_OK);
    for (size_t i = 0; i < n; i++) {
        FX_CHECK(events[i].kind != FX_PLATFORM_EVENT_GAMEPAD_DISCONNECTED);
        if (events[i].kind != FX_PLATFORM_EVENT_GAMEPAD_CONNECTED) continue;
        announced++;
        FX_CHECK(events[i].gamepad.index < FX_PLATFORM_MAX_GAMEPADS);
    }
    pads = fx_platform_gamepads(f.ctx);
    for (int i = 0; i < FX_PLATFORM_MAX_GAMEPADS; i++) {
        if (!pads[i].connected) continue;
        connected++;
        FX_CHECK(pads[i].name[0] && strlen(pads[i].guid) == 32);
        for (int a = 0; a < pads[i].axis_count; a++) FX_CHECK(pads[i].raw_axes[a] >= -1 && pads[i].raw_axes[a] <= 1);
        for (int a = 0; a < FX_PLATFORM_PAD_AXIS_COUNT; a++)
            FX_CHECK(pads[i].axes[a] >= (a >= FX_PLATFORM_PAD_LEFT_TRIGGER ? 0 : -1) && pads[i].axes[a] <= 1);
    }
    /* A pad found by the thread that looks is announced a pump or two later. */
    FX_CHECK(announced <= connected);
    fixture_close(&f);
}

void test_dialogs(void) {
    fx_platform_context *ctx = headless();
    fx_platform_dialog_options options = {.multiple = true};
    FX_CHECK(fx_platform_open_dialog(ctx, &options, NULL) == FX_PLATFORM_UNAVAILABLE);
    options = (fx_platform_dialog_options){.window = 9};
    FX_CHECK(fx_platform_open_dialog(ctx, &options, NULL) == FX_PLATFORM_UNAVAILABLE);
    options = (fx_platform_dialog_options){.title = "\xFF"};
    FX_CHECK(fx_platform_open_dialog(ctx, &options, NULL) == FX_PLATFORM_UNAVAILABLE);
    uint8_t *data;
    size_t len;
    FX_CHECK(fx_platform_chosen_file(ctx, 0, &data, &len) == FX_PLATFORM_UNAVAILABLE && !data && !len);
    /* An answer's paths outlive its pump. */
    const char *paths[] = {"a.png", "b.png"};
    fx_platform_event e = {.kind = FX_PLATFORM_EVENT_FILE_DIALOG};
    e.paths.paths = paths, e.paths.count = 2;
    FX_REQUIRE(fx__keep_chosen(ctx, &e) == FX_PLATFORM_OK);
    FX_CHECK(ctx->chosen_len == 2 && !strcmp(ctx->chosen[1], "b.png") && ctx->chosen[1] != paths[1]);
    FX_CHECK(fx_platform_chosen_file(ctx, 1, &data, &len) == FX_PLATFORM_UNAVAILABLE); /* no backend to read it with */
    e.paths.count = 1;
    FX_REQUIRE(fx__keep_chosen(ctx, &e) == FX_PLATFORM_OK);
    FX_CHECK(ctx->chosen_len == 1);
    fx_platform_destroy(ctx);
    /* Filters: the dot goes, and a pattern is how Windows writes one. */
    FX_CHECK(!strcmp(fx__bare_extension(".png"), "png") && !strcmp(fx__bare_extension("png"), "png"));
    const char *const extensions[] = {".png", "jpg", "*"};
    fx_platform_file_filter filter = {"Images", extensions, 3};
    char pattern[64];
    FX_CHECK(fx__filter_pattern(&filter, pattern, sizeof pattern) == 15 && !strcmp(pattern, "*.png;*.jpg;*.*"));
}

int main(void) {
    test_context();
    test_text();
    test_input();
    test_gamepads();
    test_dialogs();
    test_windows();
    test_cursor();
    test_elsewhere();
    test_monitors();
    test_gl();
    test_text_input();
    test_clipboard();
    test_backend();
    test_places();
    fx_test_failures += window_failures() + backend_failures() + places_failures();
    return fx_test_result("fluxion_platform.h");
}
