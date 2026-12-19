/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* A browser: a wasm32-wasi module whose windowing system is the page, reached
 * through the imports web.js supplies under "fluxion_platform" - a canvas a
 * window, what the page heard drained as records. The files:
 *   fluxion_platform_web.c          the module's imports, the pump and what the records say
 *   fluxion_platform_web_window.c   canvases: size, state, cursor, icon, the screen, WebGL
 *   fluxion_platform_web_input.c    keys by DOM code, buttons, the wheel, controllers
 *   fluxion_platform_web_text.c     the hidden text field and the text bar, the clipboard, file dialogs
 *   fluxion_platform_web_places.c   the folders and fonts web.js's file system has, links, the culture
 *   web.js                          the page's half */
#ifndef FLUXION_PLATFORM_WEB_INTERNAL_H
#define FLUXION_PLATFORM_WEB_INTERNAL_H

#include "../Posix/fluxion_platform_posix_internal.h"

/* --- What crosses to web.js: its records, laid out as it reads them ----------------- */

enum {
    REC_NONE, REC_KEY, REC_CHAR, REC_BUTTON, REC_CURSOR, REC_SCROLL, REC_ENTER, REC_FOCUS, REC_RESIZE, REC_VISIBILITY, REC_MAXIMIZE,
    REC_PREEDIT, REC_DROP_BEGIN, REC_DROP_FILE, REC_SURFACE_LOST, REC_SURFACE_CREATED, REC_DIALOG_BEGIN, REC_DIALOG_FILE, REC_SAFE_AREA,
    REC_TOUCH, REC_TEXT_EDITED, REC_TEXT_DONE,
};

typedef struct web_record {
    uint32_t kind, window;
    int32_t a, b, c, d;
    double x, y, dx, dy;
    uint32_t text_offset, text_len;
} web_record;

typedef struct web_window_info {
    double width, height;
    uint32_t fb_width, fb_height;
    double scale;
    uint32_t focused, gl_version, red_bits, green_bits, blue_bits, alpha_bits, depth_bits, stencil_bits, samples, reserved;
} web_window_info;

typedef struct web_monitor_info {
    double left, top, width, height, avail_left, avail_top, avail_width, avail_height, scale;
    uint32_t color_depth, refresh_hz;
} web_monitor_info;

typedef struct web_gamepad_record {
    uint32_t index, standard, axis_count, button_count, pressed, id_len;
    float axes[8], values[32];
    char id[128];
} web_gamepad_record;

enum { FIELD_PASSWORD = 1, FIELD_MULTILINE = 2, FIELD_LOOK = 4 };

typedef struct web_text_field {
    uint32_t selection_start, selection_end, flags, max_length;
    uint32_t bar, field_background, field_border, field_text, hint_color, button_background, button_border, button_text;
    float field_border_width, field_radius, field_padding_x, field_padding_y;
    float button_border_width, button_radius, button_padding_x, button_padding_y, font_size;
} web_text_field;

_Static_assert(sizeof(web_record) == 64 && sizeof(web_window_info) == 72 && sizeof(web_monitor_info) == 80 &&
                   sizeof(web_gamepad_record) == 312 && sizeof(web_text_field) == 84,
               "the records web.js reads");

/* --- web.js's calls --------------------------------------------------------------------- */

#define WEB_IMPORT(name) __attribute__((import_module("fluxion_platform"), import_name(#name)))
WEB_IMPORT(open) uint32_t web_open(void);
WEB_IMPORT(close) void web_close(void);
WEB_IMPORT(createWindow) uint32_t web_create_window(uint32_t id, const char *title, uint32_t title_len, uint32_t width, uint32_t height,
                                                   uint32_t flags, uint32_t gl_version, uint32_t gl_flags, web_window_info *info);
WEB_IMPORT(destroyWindow) void web_destroy_window(uint32_t handle);
WEB_IMPORT(setTitle) void web_set_title(uint32_t handle, const char *text, uint32_t len);
WEB_IMPORT(setVisible) void web_set_visible(uint32_t handle, uint32_t visible);
WEB_IMPORT(setSize) void web_set_size(uint32_t handle, uint32_t width, uint32_t height);
WEB_IMPORT(setSizeLimits) void web_set_size_limits(uint32_t handle, uint32_t min_w, uint32_t min_h, uint32_t max_w, uint32_t max_h);
WEB_IMPORT(setOpacity) void web_set_opacity(uint32_t handle, float opacity);
WEB_IMPORT(setState) uint32_t web_set_state(uint32_t handle, uint32_t state);
WEB_IMPORT(getState) uint32_t web_get_state(uint32_t handle, uint32_t state);
WEB_IMPORT(setCursorMode) uint32_t web_set_cursor_mode(uint32_t handle, uint32_t mode);
WEB_IMPORT(setRawMouseMotion) uint32_t web_set_raw_mouse_motion(uint32_t handle, uint32_t on);
WEB_IMPORT(setCursorShape) uint32_t web_set_cursor_shape(uint32_t handle, uint32_t shape);
WEB_IMPORT(safeArea) void web_safe_area(uint32_t handle, uint32_t out[4]);
WEB_IMPORT(setIcon) uint32_t web_set_icon(uint32_t handle, const uint8_t *pixels, uint32_t len, uint32_t width, uint32_t height);
WEB_IMPORT(setCursorImage) uint32_t web_set_cursor_image(uint32_t handle, const uint8_t *pixels, uint32_t len, uint32_t width, uint32_t height,
                                                         uint32_t hot_x, uint32_t hot_y);
WEB_IMPORT(setFullscreen) uint32_t web_set_fullscreen(uint32_t handle, uint32_t on);
WEB_IMPORT(setTextInput) uint32_t web_set_text_input(uint32_t handle, uint32_t on);
WEB_IMPORT(setTextInputArea) void web_set_text_input_area(uint32_t handle, int32_t x, int32_t y, uint32_t width, uint32_t height);
WEB_IMPORT(setTextInputField) void web_set_text_input_field(uint32_t handle, const web_text_field *field, const char *text, uint32_t text_len,
                                                            const char *hint, uint32_t hint_len, const uint8_t *font, uint32_t font_len);
WEB_IMPORT(monitor) uint32_t web_monitor(web_monitor_info *info);
WEB_IMPORT(gamepads) uint32_t web_gamepads(web_gamepad_record *out, uint32_t capacity);
WEB_IMPORT(drain) uint32_t web_drain(web_record *records, uint32_t capacity, char *heap, uint32_t heap_capacity);
WEB_IMPORT(sync) void web_sync(void);
WEB_IMPORT(wait) void web_wait(double timeout_ms);
WEB_IMPORT(post) void web_post(void);
WEB_IMPORT(droppedSize) int32_t web_dropped_size(uint32_t index);
WEB_IMPORT(droppedRead) uint32_t web_dropped_read(uint32_t index, char *out, uint32_t len);
WEB_IMPORT(setClipboard) uint32_t web_set_clipboard(const char *text, uint32_t len);
WEB_IMPORT(clipboardSize) int32_t web_clipboard_size(void);
WEB_IMPORT(clipboardRead) uint32_t web_clipboard_read(char *out, uint32_t len);
WEB_IMPORT(openFileDialog) uint32_t web_open_file_dialog(uint32_t window, uint32_t id, uint32_t flags, const char *accept, uint32_t len);
WEB_IMPORT(chosenSize) int32_t web_chosen_size(uint32_t index);
WEB_IMPORT(chosenRead) uint32_t web_chosen_read(uint32_t index, char *out, uint32_t len);
WEB_IMPORT(openUrl) uint32_t web_open_url(const char *url, uint32_t len);
WEB_IMPORT(localeTag) uint32_t web_locale_tag(char *out, uint32_t len);
WEB_IMPORT(utcOffset) int32_t web_utc_offset(double unix_ms);
WEB_IMPORT(timeZone) uint32_t web_time_zone(char *out, uint32_t len);

/* --- The backend -------------------------------------------------------------------------- */

typedef struct web_window {
    fx_platform_window id;
    uint32_t handle, width, height, fb_width, fb_height;
    float scale;
    bool has_gl, context_lost;
    fx_platform_gl_config gl;
} web_window;

/* A drop's or a dialog's names, as their records come one by one. */
typedef struct web_files {
    fx_platform_window window;
    fx_platform_dialog dialog;
    const char **names;
    size_t len, expected;
    double x, y;
} web_files;

typedef struct web_impl {
    fx_platform_context *ctx;
    web_window **windows;
    size_t window_len, window_cap;
    fx__clicks clicks;
    web_files drop, chosen;
    fx__bytes edited, edited_pieces;
    web_record records[64];
    char heap[4096];
    web_gamepad_record pads[FX_PLATFORM_MAX_GAMEPADS];
} web_impl;

web_window *web_find(web_impl *self, fx_platform_window id);
/* A DOM KeyboardEvent.code: the key and a USB HID usage as its scancode. */
fx_platform_key web_key(const char *code, size_t len, uint32_t *scancode);
fx_platform_mouse_button web_button(int32_t dom);
/* A wheel's deltas in notches, by WheelEvent.deltaMode. */
void web_wheel(int32_t mode, double dx, double dy, double out[2]);
/* A code point typed: none for a control character or half a pair. */
bool web_char(int32_t value, uint32_t *out);
uint32_t web_css_pixels(double value);

#define WEB_CALLS(X)                                                                                                                       \
    X(fx_platform_error, create_window, void *impl, fx_platform_window id, const fx__window_desc *desc, void **out)                        \
    X(void, destroy_window, void *impl, void *native)                                                                                      \
    X(fx_platform_error, set_title, void *impl, void *native, const char *title)                                                           \
    X(void, set_visible, void *impl, void *native, bool visible)                                                                           \
    X(void, size, void *impl, void *native, uint32_t out[2])                                                                               \
    X(void, framebuffer_size, void *impl, void *native, uint32_t out[2])                                                                   \
    X(void, content_scale, void *impl, void *native, float out[2])                                                                         \
    X(fx_platform_error, set_size, void *impl, void *native, uint32_t width, uint32_t height)                                              \
    X(fx_platform_error, set_state, void *impl, void *native, fx__window_state wanted)                                                      \
    X(bool, get_state, void *impl, void *native, fx__window_state which)                                                                   \
    X(fx_platform_error, set_size_limits, void *impl, void *native, fx__size_limits limits)                                                \
    X(fx_platform_error, set_opacity, void *impl, void *native, float opacity)                                                             \
    X(fx_platform_error, set_cursor_mode, void *impl, void *native, fx_platform_cursor_mode mode)                                          \
    X(bool, set_raw_mouse_motion, void *impl, void *native, bool on)                                                                       \
    X(fx_platform_error, set_cursor_shape, void *impl, void *native, fx_platform_cursor_shape shape)                                       \
    X(fx_platform_error, set_cursor_image, void *impl, void *native, const fx_platform_image *image)                                       \
    X(fx_platform_error, set_icon, void *impl, void *native, const fx_platform_image *images, size_t count)                                \
    X(fx_platform_insets, safe_area, void *impl, void *native)                                                                             \
    X(uint32_t, double_click_time, void *impl)                                                                                             \
    X(uint32_t, caret_blink_time, void *impl)                                                                                              \
    X(fx_platform_error, monitors, void *impl, fx__monitor_list *out)                                                                      \
    X(ptrdiff_t, window_monitor, void *impl, void *native, const fx_platform_monitor *list, size_t count)                                  \
    X(fx_platform_error, set_fullscreen, void *impl, void *native, const fx_platform_fullscreen *wanted, const fx_platform_monitor *target) \
    X(uintptr_t, native_handle, void *impl, void *native)                                                                                  \
    X(void, poll_gamepads, void *impl, fx_platform_gamepad pads[FX_PLATFORM_MAX_GAMEPADS])                                                 \
    X(fx_platform_error, make_current, void *impl, void *native)                                                                           \
    X(fx_platform_error, swap_buffers, void *impl, void *native)                                                                           \
    X(fx_platform_error, set_swap_interval, void *impl, void *native, int32_t interval)                                                    \
    X(bool, gl_config, void *impl, void *native, fx_platform_gl_config *out)                                                               \
    X(fx_platform_error, set_text_input, void *impl, void *native, bool on)                                                                \
    X(fx_platform_error, set_text_input_area, void *impl, void *native, int32_t x, int32_t y, uint32_t width, uint32_t height)            \
    X(fx_platform_error, set_text_input_field, void *impl, void *native, const fx_platform_text_field *field)                             \
    X(fx_platform_error, set_clipboard_text, void *impl, const char *text, size_t len)                                                     \
    X(fx_platform_error, clipboard_text, void *impl, fx__bytes *out)                                                                       \
    X(bool, has_clipboard_text, void *impl)                                                                                                \
    X(fx_platform_error, show_dialog, void *impl, const fx__dialog_request *request)                                                       \
    X(fx_platform_error, chosen_file, void *impl, size_t index, const char *path, fx__bytes *out)                                          \
    X(fx_platform_error, dropped_file, void *impl, size_t index, fx__bytes *out)

#define WEB_DECLARE(ret, name, ...) ret fx__web_##name(__VA_ARGS__);
WEB_CALLS(WEB_DECLARE)
#undef WEB_DECLARE

#endif
