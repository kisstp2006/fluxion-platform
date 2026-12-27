/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Fluxion Platform: windows, input and the event loop, on whatever this
 * machine has - Win32, X11 or Wayland (chosen when the program starts, not
 * when it is built), Android, and a browser's canvas.
 *
 *     fx_platform_context *ctx = fx_platform_create(FX_PLATFORM_BACKEND_AUTO, NULL);
 *     fx_platform_window_desc desc = fx_platform_window_desc_default();
 *     desc.title = "hello";
 *     fx_platform_window win;
 *     fx_platform_window_create(ctx, &desc, &win);
 *
 *     while (!fx_platform_window_should_close(ctx, win)) {
 *         fx_platform_pump(ctx);
 *         fx_platform_event e;
 *         while (fx_platform_poll(ctx, &e)) switch (e.kind) {
 *             case FX_PLATFORM_EVENT_CLOSE: fx_platform_window_set_should_close(ctx, e.window, true); break;
 *             case FX_PLATFORM_EVENT_FRAMEBUFFER_RESIZE: resize(e.size.width, e.size.height); break;
 *             default: break;
 *         }
 *         draw();
 *     }
 *     fx_platform_destroy(ctx);
 *
 * Events are pulled, not pushed: a pump talks to the system, and the events
 * it heard are read afterwards, at one point of the frame. A context is used
 * from the thread that made it; fx_platform_post is the one call that may be
 * made from anywhere. A window is a number a context gave it: one destroyed
 * is never named again, and a call naming it does nothing. Text is UTF-8. */
#ifndef FLUXION_PLATFORM_H
#define FLUXION_PLATFORM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "fluxion_basics.h"

#define FX_PLATFORM_ABI_VERSION 2u

#if !defined(FX_PLATFORM_SHARED)
#define FX_PLATFORM_API
#elif defined(FX_PLATFORM_BUILD)
#define FX_PLATFORM_API FX_EXPORT
#else
#define FX_PLATFORM_API FX_IMPORT
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* --- What can go wrong ---------------------------------------------------- */

typedef enum fx_platform_error {
    FX_PLATFORM_OK = 0,
    FX_PLATFORM_UNSUPPORTED,            /* this build cannot reach that windowing system */
    FX_PLATFORM_NO_DISPLAY,             /* none to connect to: a server with no screen */
    FX_PLATFORM_CONNECTION_FAILED,      /* one was there and refused */
    FX_PLATFORM_WINDOW_CREATION_FAILED,
    FX_PLATFORM_UNAVAILABLE,            /* this system, or this window, cannot do that */
    FX_PLATFORM_OUT_OF_MEMORY,
    FX_PLATFORM_NOT_FOUND,              /* nothing is at that path; the system has no such folder or font */
    FX_PLATFORM_NO_HANDLER,             /* nothing on this system opens that kind of file or address */
    FX_PLATFORM_REFUSED,                /* the system would not: no permission, in use, or no reason given */
    FX_PLATFORM_CANCELLED,              /* the system asked the person, who said no */
    FX_PLATFORM_OTHER_DRIVE,            /* the trash is on another drive: moving it there would be copying it */
} fx_platform_error;

FX_PLATFORM_API uint32_t fx_platform_abi_version(void);
FX_PLATFORM_API const char *fx_platform_error_name(fx_platform_error error);

/* --- Which windowing system ----------------------------------------------- */

typedef enum fx_platform_backend {
    FX_PLATFORM_BACKEND_WIN32 = 0,
    FX_PLATFORM_BACKEND_X11,
    FX_PLATFORM_BACKEND_WAYLAND,
    FX_PLATFORM_BACKEND_ANDROID,
    FX_PLATFORM_BACKEND_WEB,
    FX_PLATFORM_BACKEND_NONE,  /* opens everywhere, makes no windows: for tools and tests */
    FX_PLATFORM_BACKEND_AUTO = -1, /* the first of this build's that opens: on Linux Wayland, then X11 */
} fx_platform_backend;

FX_PLATFORM_API const char *fx_platform_backend_name(fx_platform_backend backend);
/* This build's backends in the order AUTO tries them; NONE is never among them. */
FX_PLATFORM_API size_t fx_platform_supported(fx_platform_backend out[4]);

typedef struct fx_platform_context fx_platform_context;
typedef uint32_t fx_platform_window; /* 0 is no window */
typedef uint32_t fx_platform_dialog; /* 0 is no dialog */

/* NULL with *error set when nothing opened; error may be NULL. */
FX_PLATFORM_API fx_platform_context *fx_platform_create(fx_platform_backend which, fx_platform_error *error);
/* Destroys what windows are left. */
FX_PLATFORM_API void fx_platform_destroy(fx_platform_context *ctx);
FX_PLATFORM_API fx_platform_backend fx_platform_backend_of(const fx_platform_context *ctx);

#if defined(__ANDROID__)
/* An Android program has no main of its own: it defines this, which runs on a
 * thread of its own once the activity is made, and the activity ends when it
 * returns. Contexts are made on that thread. */
extern void fx_platform_android_main(void);
#endif

/* --- Keys, buttons, modifiers --------------------------------------------- */

/* A key, named by where it is on a US keyboard, at GLFW's numbers. */
typedef enum fx_platform_key {
    FX_PLATFORM_KEY_UNKNOWN = -1,
    FX_PLATFORM_KEY_SPACE = 32, FX_PLATFORM_KEY_APOSTROPHE = 39, FX_PLATFORM_KEY_COMMA = 44,
    FX_PLATFORM_KEY_MINUS = 45, FX_PLATFORM_KEY_PERIOD = 46, FX_PLATFORM_KEY_SLASH = 47,
    FX_PLATFORM_KEY_0 = 48, FX_PLATFORM_KEY_1, FX_PLATFORM_KEY_2, FX_PLATFORM_KEY_3, FX_PLATFORM_KEY_4,
    FX_PLATFORM_KEY_5, FX_PLATFORM_KEY_6, FX_PLATFORM_KEY_7, FX_PLATFORM_KEY_8, FX_PLATFORM_KEY_9,
    FX_PLATFORM_KEY_SEMICOLON = 59, FX_PLATFORM_KEY_EQUAL = 61,
    FX_PLATFORM_KEY_A = 65, FX_PLATFORM_KEY_B, FX_PLATFORM_KEY_C, FX_PLATFORM_KEY_D, FX_PLATFORM_KEY_E,
    FX_PLATFORM_KEY_F, FX_PLATFORM_KEY_G, FX_PLATFORM_KEY_H, FX_PLATFORM_KEY_I, FX_PLATFORM_KEY_J,
    FX_PLATFORM_KEY_K, FX_PLATFORM_KEY_L, FX_PLATFORM_KEY_M, FX_PLATFORM_KEY_N, FX_PLATFORM_KEY_O,
    FX_PLATFORM_KEY_P, FX_PLATFORM_KEY_Q, FX_PLATFORM_KEY_R, FX_PLATFORM_KEY_S, FX_PLATFORM_KEY_T,
    FX_PLATFORM_KEY_U, FX_PLATFORM_KEY_V, FX_PLATFORM_KEY_W, FX_PLATFORM_KEY_X, FX_PLATFORM_KEY_Y,
    FX_PLATFORM_KEY_Z,
    FX_PLATFORM_KEY_LEFT_BRACKET = 91, FX_PLATFORM_KEY_BACKSLASH = 92, FX_PLATFORM_KEY_RIGHT_BRACKET = 93,
    FX_PLATFORM_KEY_GRAVE_ACCENT = 96, FX_PLATFORM_KEY_WORLD_1 = 161, FX_PLATFORM_KEY_WORLD_2 = 162,
    FX_PLATFORM_KEY_ESCAPE = 256, FX_PLATFORM_KEY_ENTER, FX_PLATFORM_KEY_TAB, FX_PLATFORM_KEY_BACKSPACE,
    FX_PLATFORM_KEY_INSERT, FX_PLATFORM_KEY_DELETE, FX_PLATFORM_KEY_RIGHT, FX_PLATFORM_KEY_LEFT,
    FX_PLATFORM_KEY_DOWN, FX_PLATFORM_KEY_UP, FX_PLATFORM_KEY_PAGE_UP, FX_PLATFORM_KEY_PAGE_DOWN,
    FX_PLATFORM_KEY_HOME, FX_PLATFORM_KEY_END,
    FX_PLATFORM_KEY_CAPS_LOCK = 280, FX_PLATFORM_KEY_SCROLL_LOCK, FX_PLATFORM_KEY_NUM_LOCK,
    FX_PLATFORM_KEY_PRINT_SCREEN, FX_PLATFORM_KEY_PAUSE,
    FX_PLATFORM_KEY_F1 = 290, FX_PLATFORM_KEY_F2, FX_PLATFORM_KEY_F3, FX_PLATFORM_KEY_F4, FX_PLATFORM_KEY_F5,
    FX_PLATFORM_KEY_F6, FX_PLATFORM_KEY_F7, FX_PLATFORM_KEY_F8, FX_PLATFORM_KEY_F9, FX_PLATFORM_KEY_F10,
    FX_PLATFORM_KEY_F11, FX_PLATFORM_KEY_F12, FX_PLATFORM_KEY_F13, FX_PLATFORM_KEY_F14, FX_PLATFORM_KEY_F15,
    FX_PLATFORM_KEY_F16, FX_PLATFORM_KEY_F17, FX_PLATFORM_KEY_F18, FX_PLATFORM_KEY_F19, FX_PLATFORM_KEY_F20,
    FX_PLATFORM_KEY_F21, FX_PLATFORM_KEY_F22, FX_PLATFORM_KEY_F23, FX_PLATFORM_KEY_F24, FX_PLATFORM_KEY_F25,
    FX_PLATFORM_KEY_KP_0 = 320, FX_PLATFORM_KEY_KP_1, FX_PLATFORM_KEY_KP_2, FX_PLATFORM_KEY_KP_3,
    FX_PLATFORM_KEY_KP_4, FX_PLATFORM_KEY_KP_5, FX_PLATFORM_KEY_KP_6, FX_PLATFORM_KEY_KP_7,
    FX_PLATFORM_KEY_KP_8, FX_PLATFORM_KEY_KP_9, FX_PLATFORM_KEY_KP_DECIMAL, FX_PLATFORM_KEY_KP_DIVIDE,
    FX_PLATFORM_KEY_KP_MULTIPLY, FX_PLATFORM_KEY_KP_SUBTRACT, FX_PLATFORM_KEY_KP_ADD,
    FX_PLATFORM_KEY_KP_ENTER, FX_PLATFORM_KEY_KP_EQUAL,
    FX_PLATFORM_KEY_LEFT_SHIFT = 340, FX_PLATFORM_KEY_LEFT_CONTROL, FX_PLATFORM_KEY_LEFT_ALT,
    FX_PLATFORM_KEY_LEFT_SUPER, FX_PLATFORM_KEY_RIGHT_SHIFT, FX_PLATFORM_KEY_RIGHT_CONTROL,
    FX_PLATFORM_KEY_RIGHT_ALT, FX_PLATFORM_KEY_RIGHT_SUPER, FX_PLATFORM_KEY_MENU,
} fx_platform_key;
#define FX_PLATFORM_KEY_LAST 348

FX_PLATFORM_API const char *fx_platform_key_name(fx_platform_key key); /* "a", "left_shift"; NULL if unnamed */

typedef enum fx_platform_mouse_button {
    FX_PLATFORM_MOUSE_LEFT = 0, FX_PLATFORM_MOUSE_RIGHT, FX_PLATFORM_MOUSE_MIDDLE,
    FX_PLATFORM_MOUSE_4, FX_PLATFORM_MOUSE_5, FX_PLATFORM_MOUSE_6, FX_PLATFORM_MOUSE_7, FX_PLATFORM_MOUSE_8,
} fx_platform_mouse_button;
#define FX_PLATFORM_MOUSE_LAST 7

typedef enum fx_platform_action {
    FX_PLATFORM_RELEASE = 0,
    FX_PLATFORM_PRESS,
    FX_PLATFORM_REPEAT,
} fx_platform_action;

/* What was held down when it happened: a set of these bits. */
enum {
    FX_PLATFORM_MOD_SHIFT = 1 << 0,
    FX_PLATFORM_MOD_CONTROL = 1 << 1,
    FX_PLATFORM_MOD_ALT = 1 << 2,
    FX_PLATFORM_MOD_SUPER = 1 << 3,
    FX_PLATFORM_MOD_CAPS_LOCK = 1 << 4,
    FX_PLATFORM_MOD_NUM_LOCK = 1 << 5,
    FX_PLATFORM_MOD_ALT_GRAPH = 1 << 6, /* AltGr: not counted as control and alt */
};

/* --- Events --------------------------------------------------------------- */

typedef enum fx_platform_event_kind {
    FX_PLATFORM_EVENT_NONE = 0,
    FX_PLATFORM_EVENT_CLOSE,              /* the person asked; the window stays until destroyed */
    FX_PLATFORM_EVENT_REFRESH,            /* draw again: something was uncovered */
    FX_PLATFORM_EVENT_RESIZE,             /* size: in the system's units */
    FX_PLATFORM_EVENT_FRAMEBUFFER_RESIZE, /* size: in pixels */
    FX_PLATFORM_EVENT_MOVE,               /* position */
    FX_PLATFORM_EVENT_SCALE,              /* scale: the content scale changed */
    FX_PLATFORM_EVENT_FOCUS,              /* state */
    FX_PLATFORM_EVENT_ICONIFY,            /* state */
    FX_PLATFORM_EVENT_MAXIMIZE,           /* state */
    FX_PLATFORM_EVENT_CURSOR_ENTER,       /* state */
    FX_PLATFORM_EVENT_KEY,                /* key */
    FX_PLATFORM_EVENT_CHAR,               /* character: text typed, never a control character */
    FX_PLATFORM_EVENT_MOUSE_BUTTON,       /* button */
    FX_PLATFORM_EVENT_CURSOR,             /* cursor */
    FX_PLATFORM_EVENT_SCROLL,             /* scroll: in notches, 1 a click of a wheel */
    FX_PLATFORM_EVENT_TOUCH,              /* touch */
    FX_PLATFORM_EVENT_DROP,               /* paths: files dropped on the window */
    FX_PLATFORM_EVENT_FILE_DIALOG,        /* paths: what a dialog was answered with; none if cancelled */
    FX_PLATFORM_EVENT_SURFACE_LOST,       /* a phone took the window's surface away: stop drawing */
    FX_PLATFORM_EVENT_SURFACE_CREATED,    /* size: and gave one back */
    FX_PLATFORM_EVENT_SAFE_AREA,          /* insets */
    FX_PLATFORM_EVENT_SUSPENDED,          /* the program was sent to the background */
    FX_PLATFORM_EVENT_RESUMED,
    FX_PLATFORM_EVENT_LOW_MEMORY,
    FX_PLATFORM_EVENT_PREEDIT,            /* fx_platform_preedit changed */
    FX_PLATFORM_EVENT_TEXT_EDITED,        /* fx_platform_edited_text changed */
    FX_PLATFORM_EVENT_TEXT_DONE,          /* text_done */
    FX_PLATFORM_EVENT_GAMEPAD_CONNECTED,  /* gamepad */
    FX_PLATFORM_EVENT_GAMEPAD_DISCONNECTED,
} fx_platform_event_kind;

typedef enum fx_platform_touch_phase {
    FX_PLATFORM_TOUCH_DOWN = 0,
    FX_PLATFORM_TOUCH_MOVE,
    FX_PLATFORM_TOUCH_UP,
    FX_PLATFORM_TOUCH_CANCEL,
} fx_platform_touch_phase;

/* The edges of a window a phone draws over: the notch, the gesture bar. */
typedef struct fx_platform_insets {
    uint32_t left, top, right, bottom;
} fx_platform_insets;

typedef struct fx_platform_event {
    fx_platform_event_kind kind;
    fx_platform_window window; /* 0 for the process's own: suspended, resumed, low memory, gamepads */
    union {
        struct { uint32_t width, height; } size;
        struct { int32_t x, y; } position;
        struct { float x, y; } scale;
        struct { bool value; } state;
        struct {
            fx_platform_key key;     /* where it is */
            fx_platform_key virtual_key; /* what the layout says it is: Key A on AZERTY's Q */
            uint32_t scancode;
            fx_platform_action action;
            uint32_t mods;
        } key;
        struct { uint32_t codepoint; uint32_t mods; } character;
        struct {
            fx_platform_mouse_button button;
            fx_platform_action action;
            uint32_t mods;
            double x, y;
            bool double_click, from_touch;
        } button;
        struct { double x, y, dx, dy; bool from_touch; } cursor;
        struct { uint32_t finger; fx_platform_touch_phase phase; double x, y; float pressure; } touch;
        struct { double x, y; uint32_t mods; } scroll;
        /* Good until the next pump. A dialog's answer names the dialog asked. */
        struct { const char *const *paths; size_t count; double x, y; fx_platform_dialog dialog; } paths;
        fx_platform_insets insets;
        struct { bool submitted; } text_done;
        struct { size_t index; } gamepad;
    };
} fx_platform_event;

/* Takes what the system has said and returns: never waits. */
FX_PLATFORM_API fx_platform_error fx_platform_pump(fx_platform_context *ctx);
/* Sleeps until something comes or timeout_ms passes (-1: no limit), then pumps. */
FX_PLATFORM_API fx_platform_error fx_platform_pump_wait(fx_platform_context *ctx, int32_t timeout_ms);
/* Wakes a pump_wait. May be called from any thread while the context lives. */
FX_PLATFORM_API void fx_platform_post(fx_platform_context *ctx);
/* The next event of the last pump: false when all have been read. */
FX_PLATFORM_API bool fx_platform_poll(fx_platform_context *ctx, fx_platform_event *out);

/* --- Windows -------------------------------------------------------------- */

typedef enum fx_platform_gl_api { FX_PLATFORM_OPENGL = 0, FX_PLATFORM_OPENGL_ES } fx_platform_gl_api;
typedef enum fx_platform_gl_profile { FX_PLATFORM_GL_CORE = 0, FX_PLATFORM_GL_COMPATIBILITY, FX_PLATFORM_GL_ANY } fx_platform_gl_profile;

/* What OpenGL context a window is made with. fx_platform_gl_config_default:
 * OpenGL 3.3 core, RGBA8, 24-bit depth, 8-bit stencil, double-buffered. */
typedef struct fx_platform_gl_config {
    fx_platform_gl_api api;
    uint8_t major, minor;
    fx_platform_gl_profile profile;
    uint8_t red_bits, green_bits, blue_bits, alpha_bits, depth_bits, stencil_bits;
    uint8_t samples;
    bool srgb, double_buffer, debug, forward_compatible;
} fx_platform_gl_config;

FX_PLATFORM_API fx_platform_gl_config fx_platform_gl_config_default(void);

typedef struct fx_platform_window_desc {
    const char *title;    /* "fluxion" */
    uint32_t width, height; /* 1280 x 720, in the system's units */
    bool resizable, decorated, visible, maximized; /* true, true, true, false */
    const fx_platform_gl_config *gl; /* NULL: no OpenGL context */
    fx_platform_window share_gl_with; /* 0, or a window whose context shares objects with this one's */
} fx_platform_window_desc;

FX_PLATFORM_API fx_platform_window_desc fx_platform_window_desc_default(void);
FX_PLATFORM_API fx_platform_error fx_platform_window_create(fx_platform_context *ctx, const fx_platform_window_desc *desc, fx_platform_window *out);
FX_PLATFORM_API void fx_platform_window_destroy(fx_platform_context *ctx, fx_platform_window w);
FX_PLATFORM_API bool fx_platform_window_alive(const fx_platform_context *ctx, fx_platform_window w);
FX_PLATFORM_API size_t fx_platform_window_count(const fx_platform_context *ctx);

/* A flag the program owns: a close event does not set it. True for a window not there. */
FX_PLATFORM_API bool fx_platform_window_should_close(const fx_platform_context *ctx, fx_platform_window w);
FX_PLATFORM_API void fx_platform_window_set_should_close(fx_platform_context *ctx, fx_platform_window w, bool value);

FX_PLATFORM_API fx_platform_error fx_platform_window_set_title(fx_platform_context *ctx, fx_platform_window w, const char *title);
FX_PLATFORM_API void fx_platform_window_show(fx_platform_context *ctx, fx_platform_window w);
FX_PLATFORM_API void fx_platform_window_hide(fx_platform_context *ctx, fx_platform_window w);
/* In the system's units; a minimised window says the size it comes back at. */
FX_PLATFORM_API void fx_platform_window_size(fx_platform_context *ctx, fx_platform_window w, uint32_t *width, uint32_t *height);
FX_PLATFORM_API void fx_platform_window_framebuffer_size(fx_platform_context *ctx, fx_platform_window w, uint32_t *width, uint32_t *height);
FX_PLATFORM_API void fx_platform_window_content_scale(fx_platform_context *ctx, fx_platform_window w, float *x, float *y);
FX_PLATFORM_API void fx_platform_window_position(fx_platform_context *ctx, fx_platform_window w, int32_t *x, int32_t *y);
FX_PLATFORM_API fx_platform_error fx_platform_window_set_position(fx_platform_context *ctx, fx_platform_window w, int32_t x, int32_t y);
FX_PLATFORM_API fx_platform_error fx_platform_window_set_size(fx_platform_context *ctx, fx_platform_window w, uint32_t width, uint32_t height);

FX_PLATFORM_API fx_platform_error fx_platform_window_iconify(fx_platform_context *ctx, fx_platform_window w);
FX_PLATFORM_API fx_platform_error fx_platform_window_maximize(fx_platform_context *ctx, fx_platform_window w);
FX_PLATFORM_API fx_platform_error fx_platform_window_restore(fx_platform_context *ctx, fx_platform_window w);
FX_PLATFORM_API fx_platform_error fx_platform_window_focus(fx_platform_context *ctx, fx_platform_window w);
FX_PLATFORM_API fx_platform_error fx_platform_window_request_attention(fx_platform_context *ctx, fx_platform_window w);
FX_PLATFORM_API bool fx_platform_window_is_iconified(fx_platform_context *ctx, fx_platform_window w);
FX_PLATFORM_API bool fx_platform_window_is_maximized(fx_platform_context *ctx, fx_platform_window w);
FX_PLATFORM_API bool fx_platform_window_is_focused(fx_platform_context *ctx, fx_platform_window w);

/* 0 is no limit. A size already outside them is brought in. */
FX_PLATFORM_API fx_platform_error fx_platform_window_set_size_limits(fx_platform_context *ctx, fx_platform_window w,
                                                                     uint32_t min_width, uint32_t min_height, uint32_t max_width, uint32_t max_height);
FX_PLATFORM_API fx_platform_error fx_platform_window_set_opacity(fx_platform_context *ctx, fx_platform_window w, float opacity);
FX_PLATFORM_API fx_platform_error fx_platform_window_set_decorated(fx_platform_context *ctx, fx_platform_window w, bool on);
FX_PLATFORM_API bool fx_platform_window_decorated(const fx_platform_context *ctx, fx_platform_window w);
FX_PLATFORM_API fx_platform_error fx_platform_window_set_resizable(fx_platform_context *ctx, fx_platform_window w, bool on);
FX_PLATFORM_API bool fx_platform_window_resizable(const fx_platform_context *ctx, fx_platform_window w);
FX_PLATFORM_API fx_platform_error fx_platform_window_set_topmost(fx_platform_context *ctx, fx_platform_window w, bool on);
FX_PLATFORM_API bool fx_platform_window_topmost(const fx_platform_context *ctx, fx_platform_window w);
FX_PLATFORM_API fx_platform_insets fx_platform_window_safe_area(fx_platform_context *ctx, fx_platform_window w);
/* HWND, X11 Window, wl_surface*, ANativeWindow*, or the canvas's number. */
FX_PLATFORM_API uintptr_t fx_platform_window_native(fx_platform_context *ctx, fx_platform_window w);

/* RGBA8 pictures, rows top first, at most 256 a side; the best size each place is taken. */
typedef struct fx_platform_image {
    const uint8_t *pixels;
    uint32_t width, height;
    uint32_t hot_x, hot_y; /* a cursor's point; unused for an icon */
} fx_platform_image;

/* None: the program's own icon again. */
FX_PLATFORM_API fx_platform_error fx_platform_window_set_icon(fx_platform_context *ctx, fx_platform_window w, const fx_platform_image *images, size_t count);
/* Whether the program carries an icon of its own that windows get without asking. */
FX_PLATFORM_API bool fx_platform_program_icon(const fx_platform_context *ctx);

/* --- The cursor ----------------------------------------------------------- */

typedef enum fx_platform_cursor_mode {
    FX_PLATFORM_CURSOR_NORMAL = 0,
    FX_PLATFORM_CURSOR_HIDDEN,          /* not drawn over the window, free to leave it */
    FX_PLATFORM_CURSOR_CAPTURED,        /* drawn, kept inside the window */
    FX_PLATFORM_CURSOR_DISABLED,        /* gone: only motion comes, as dx and dy - a camera's */
    FX_PLATFORM_CURSOR_CONFINED_HIDDEN, /* not drawn, kept inside the window */
} fx_platform_cursor_mode;

typedef enum fx_platform_cursor_shape {
    FX_PLATFORM_CURSOR_ARROW = 0, FX_PLATFORM_CURSOR_IBEAM, FX_PLATFORM_CURSOR_CROSSHAIR,
    FX_PLATFORM_CURSOR_POINTING_HAND, FX_PLATFORM_CURSOR_RESIZE_EW, FX_PLATFORM_CURSOR_RESIZE_NS,
    FX_PLATFORM_CURSOR_RESIZE_NWSE, FX_PLATFORM_CURSOR_RESIZE_NESW, FX_PLATFORM_CURSOR_RESIZE_ALL,
    FX_PLATFORM_CURSOR_NOT_ALLOWED, FX_PLATFORM_CURSOR_WAIT, FX_PLATFORM_CURSOR_BUSY,
    FX_PLATFORM_CURSOR_HELP, FX_PLATFORM_CURSOR_DRAG, FX_PLATFORM_CURSOR_CAN_DROP,
    FX_PLATFORM_CURSOR_VSPLIT, FX_PLATFORM_CURSOR_HSPLIT,
} fx_platform_cursor_shape;

FX_PLATFORM_API fx_platform_error fx_platform_window_set_cursor_mode(fx_platform_context *ctx, fx_platform_window w, fx_platform_cursor_mode mode);
FX_PLATFORM_API fx_platform_cursor_mode fx_platform_window_cursor_mode(const fx_platform_context *ctx, fx_platform_window w);
/* Unaccelerated motion while DISABLED, where the system has it: whether it is on. */
FX_PLATFORM_API bool fx_platform_window_set_raw_mouse_motion(fx_platform_context *ctx, fx_platform_window w, bool on);
FX_PLATFORM_API bool fx_platform_window_raw_mouse_motion(const fx_platform_context *ctx, fx_platform_window w);
FX_PLATFORM_API fx_platform_error fx_platform_window_set_cursor_pos(fx_platform_context *ctx, fx_platform_window w, double x, double y);
FX_PLATFORM_API fx_platform_error fx_platform_window_set_cursor_shape(fx_platform_context *ctx, fx_platform_window w, fx_platform_cursor_shape shape);
/* The last that was set, which a cursor image does not change. */
FX_PLATFORM_API fx_platform_cursor_shape fx_platform_window_cursor_shape(const fx_platform_context *ctx, fx_platform_window w);
/* NULL: back to the shape. */
FX_PLATFORM_API fx_platform_error fx_platform_window_set_cursor_image(fx_platform_context *ctx, fx_platform_window w, const fx_platform_image *image);

/* --- Monitors and fullscreen ---------------------------------------------- */

typedef struct fx_platform_video_mode {
    uint32_t width, height, bits, refresh_hz; /* refresh 0: not said */
} fx_platform_video_mode;

typedef struct fx_platform_rect {
    int32_t x, y;
    uint32_t width, height;
} fx_platform_rect;

typedef struct fx_platform_monitor {
    char name[64];
    fx_platform_rect bounds, work_area; /* on the desktop, in the system's units */
    uint32_t physical_width_mm, physical_height_mm;
    float scale_x, scale_y;
    fx_platform_video_mode current;
    bool primary;
} fx_platform_monitor;

/* Asked once and kept until refreshed; good until then. */
FX_PLATFORM_API const fx_platform_monitor *fx_platform_monitors(fx_platform_context *ctx, size_t *count);
FX_PLATFORM_API fx_platform_error fx_platform_refresh_monitors(fx_platform_context *ctx);
/* A monitor's modes, asked only when first wanted. */
FX_PLATFORM_API const fx_platform_video_mode *fx_platform_monitor_modes(fx_platform_context *ctx, size_t monitor, size_t *count);
/* -1 when there are none. */
FX_PLATFORM_API ptrdiff_t fx_platform_primary_monitor(fx_platform_context *ctx);
FX_PLATFORM_API ptrdiff_t fx_platform_monitor_at(fx_platform_context *ctx, int32_t x, int32_t y);

typedef enum fx_platform_fullscreen_kind {
    FX_PLATFORM_WINDOWED = 0,
    FX_PLATFORM_BORDERLESS, /* a window the size of the monitor, its mode untouched */
    FX_PLATFORM_EXCLUSIVE,  /* the monitor's mode changed to this one's */
} fx_platform_fullscreen_kind;

typedef struct fx_platform_fullscreen {
    fx_platform_fullscreen_kind kind;
    size_t monitor;
    fx_platform_video_mode mode; /* EXCLUSIVE's */
} fx_platform_fullscreen;

FX_PLATFORM_API fx_platform_error fx_platform_window_set_fullscreen(fx_platform_context *ctx, fx_platform_window w, const fx_platform_fullscreen *wanted);
FX_PLATFORM_API fx_platform_fullscreen fx_platform_window_fullscreen(const fx_platform_context *ctx, fx_platform_window w);
/* The monitor the window is mostly on: -1 when there are none. */
FX_PLATFORM_API ptrdiff_t fx_platform_window_monitor(fx_platform_context *ctx, fx_platform_window w);

/* --- A window shown by another program -------------------------------------- */

/* Where the picture of a window is seen that another program shows, as an
 * editor shows the game it plays in a view of its own. */
typedef struct fx_platform_elsewhere {
    uint32_t width, height; /* the picture's, in pixels */
    float scale;            /* the content scale there; 0 is 1 */
    bool focused;           /* whether the person's keys go to it */
} fx_platform_elsewhere;

/* Takes a window off the screen, for as long as another program shows it. It
 * answers as one of that size and scale, and says by its events when these
 * change, by another call. What the program asks of it, to be shown, to fill
 * the screen, to hold the pointer, is kept and not done: the program needs to
 * know nothing of it. The other program asks what it wants by
 * fx_platform_window_cursor_mode and the like. NULL: it stands by itself
 * again, as the program last asked. UNAVAILABLE where windows cannot be hidden. */
FX_PLATFORM_API fx_platform_error fx_platform_window_show_elsewhere(fx_platform_context *ctx, fx_platform_window w, const fx_platform_elsewhere *where);
/* Whether it is, and where. */
FX_PLATFORM_API bool fx_platform_window_is_elsewhere(const fx_platform_context *ctx, fx_platform_window w, fx_platform_elsewhere *where);
/* What the person did to its picture there: a key, a character, the pointer's or a finger's doing, or a wish to close it. It comes with the next
 * pump, as though the system had said it. UNAVAILABLE for another event, and for a window that is not elsewhere. */
FX_PLATFORM_API fx_platform_error fx_platform_window_send(fx_platform_context *ctx, fx_platform_window w, const fx_platform_event *e);

/* --- OpenGL and Vulkan ---------------------------------------------------- */

/* The calling convention of OpenGL's functions, APIENTRY: for casting a proc. */
#if defined(_WIN32) && !defined(_WIN64)
#define FX_PLATFORM_GL_CALL __stdcall
#else
#define FX_PLATFORM_GL_CALL
#endif
typedef void (*fx_platform_gl_proc)(void);

FX_PLATFORM_API fx_platform_error fx_platform_window_make_current(fx_platform_context *ctx, fx_platform_window w);
FX_PLATFORM_API void fx_platform_clear_current(fx_platform_context *ctx);
FX_PLATFORM_API fx_platform_error fx_platform_window_swap_buffers(fx_platform_context *ctx, fx_platform_window w);
/* 0 at once, 1 at each refresh, -1 at the refresh unless late. */
FX_PLATFORM_API fx_platform_error fx_platform_window_set_swap_interval(fx_platform_context *ctx, fx_platform_window w, int32_t interval);
FX_PLATFORM_API fx_platform_gl_proc fx_platform_window_get_proc_address(fx_platform_context *ctx, fx_platform_window w, const char *name);
/* The context the window got: false with none. */
FX_PLATFORM_API bool fx_platform_window_gl_config(fx_platform_context *ctx, fx_platform_window w, fx_platform_gl_config *out);

typedef void (*(*fx_platform_vk_get_instance_proc_addr)(uintptr_t instance, const char *name))(void);

/* The instance extensions a surface on this context's windows needs. */
FX_PLATFORM_API const char *const *fx_platform_vulkan_extensions(const fx_platform_context *ctx, size_t *count);
/* A VkSurfaceKHR for the window, from vkGetInstanceProcAddr; allocator is a VkAllocationCallbacks* or NULL. */
FX_PLATFORM_API fx_platform_error fx_platform_window_create_vulkan_surface(fx_platform_context *ctx, fx_platform_window w, uintptr_t instance,
                                                                           fx_platform_vk_get_instance_proc_addr get_proc, const void *allocator,
                                                                           uint64_t *surface);

/* --- Text ----------------------------------------------------------------- */

/* Whether keys make text and an input method may show itself. */
FX_PLATFORM_API fx_platform_error fx_platform_window_set_text_input(fx_platform_context *ctx, fx_platform_window w, bool on);
FX_PLATFORM_API bool fx_platform_window_text_input(const fx_platform_context *ctx, fx_platform_window w);
/* Where the caret is, in the window: where an input method puts its window. */
FX_PLATFORM_API fx_platform_error fx_platform_window_set_text_input_area(fx_platform_context *ctx, fx_platform_window w,
                                                                         int32_t x, int32_t y, uint32_t width, uint32_t height);
/* The last that was set. */
FX_PLATFORM_API fx_platform_rect fx_platform_window_text_input_area(const fx_platform_context *ctx, fx_platform_window w);

/* What an input method is composing, not yet typed. */
typedef struct fx_platform_preedit {
    char text[256]; /* ended with a 0 */
    size_t len;
    int32_t cursor_begin, cursor_end; /* byte offsets; -1 when it shows no caret */
} fx_platform_preedit;

FX_PLATFORM_API void fx_platform_preedit_get(const fx_platform_context *ctx, fx_platform_preedit *out);

/* A box drawn on a phone's text bar. Colours are 0xAARRGGBB. */
typedef struct fx_platform_text_box {
    uint32_t background, border;
    float border_width, corner_radius, padding_x, padding_y;
    uint32_t text;
} fx_platform_text_box;

typedef struct fx_platform_text_look {
    uint32_t bar;
    fx_platform_text_box field, button;
    uint32_t hint_color;
    float font_size;
    const char *font; /* a font file's path; NULL: the system's */
} fx_platform_text_look;

/* The field a phone's keyboard edits, where the system edits text itself. */
typedef struct fx_platform_text_field {
    const char *text;
    size_t selection_start, selection_end; /* byte offsets */
    bool password, multiline;
    size_t max_length;  /* 0: no limit */
    const char *hint;
    const fx_platform_text_look *look; /* NULL: the system's */
} fx_platform_text_field;

FX_PLATFORM_API fx_platform_error fx_platform_window_set_text_input_field(fx_platform_context *ctx, fx_platform_window w, const fx_platform_text_field *field);

/* What the system's field holds now: good until the next pump. */
typedef struct fx_platform_edited_text {
    const char *text;
    size_t len, selection_start, selection_end;
} fx_platform_edited_text;

FX_PLATFORM_API fx_platform_edited_text fx_platform_edited_text_get(const fx_platform_context *ctx);

/* --- The clipboard -------------------------------------------------------- */

/* Text, with lines ended by \n whatever the system keeps. */
FX_PLATFORM_API fx_platform_error fx_platform_set_clipboard_text(fx_platform_context *ctx, const char *text, size_t len);
/* Good until the next clipboard call; "" when it holds no text. */
FX_PLATFORM_API fx_platform_error fx_platform_clipboard_text(fx_platform_context *ctx, const char **text, size_t *len);
FX_PLATFORM_API bool fx_platform_has_clipboard_text(fx_platform_context *ctx);

/* --- Dialogs -------------------------------------------------------------- */

typedef struct fx_platform_file_filter {
    const char *name;                /* "Images" */
    const char *const *extensions;   /* "png", "jpg"; "*" for any */
    size_t count;
} fx_platform_file_filter;

typedef struct fx_platform_dialog_options {
    fx_platform_window window;   /* 0, or the window it belongs to */
    const char *title;           /* NULL: the system's */
    bool folder, multiple;
    const fx_platform_file_filter *filters;
    size_t filter_count;
    const char *initial_folder;  /* NULL: where it was last */
} fx_platform_dialog_options;

/* Shows the system's dialog and returns at once; its answer is a FILE_DIALOG
 * event naming the dialog. One at a time. */
FX_PLATFORM_API fx_platform_error fx_platform_open_dialog(fx_platform_context *ctx, const fx_platform_dialog_options *options, fx_platform_dialog *out);
/* A file of the last answer, read whole where a path cannot be (a phone's
 * content). The caller frees *data with fx_platform_free. */
FX_PLATFORM_API fx_platform_error fx_platform_chosen_file(fx_platform_context *ctx, size_t index, uint8_t **data, size_t *len);
/* A file of the last DROP, read whole: a page gets names, not paths.
 * UNAVAILABLE off the web, past the end, or for a file the browser would not
 * read. Freed with fx_platform_free. */
FX_PLATFORM_API fx_platform_error fx_platform_dropped_file(fx_platform_context *ctx, size_t index, uint8_t **data, size_t *len);
FX_PLATFORM_API void fx_platform_free(void *memory);

/* --- Polled input --------------------------------------------------------- */

/* Kept up to date by each pump. With sticky keys, a press released before it
 * was asked about is still told once. */
FX_PLATFORM_API bool fx_platform_key_down(fx_platform_context *ctx, fx_platform_key key);
FX_PLATFORM_API bool fx_platform_mouse_down(fx_platform_context *ctx, fx_platform_mouse_button button);
FX_PLATFORM_API void fx_platform_cursor_pos(const fx_platform_context *ctx, double *x, double *y);
FX_PLATFORM_API uint32_t fx_platform_mods(const fx_platform_context *ctx);
FX_PLATFORM_API void fx_platform_set_sticky_keys(fx_platform_context *ctx, bool on);

typedef struct fx_platform_scroll_lines {
    float x, y; /* lines or characters a notch: 3 */
    bool page;  /* a notch is a page */
} fx_platform_scroll_lines;

FX_PLATFORM_API fx_platform_scroll_lines fx_platform_scroll_lines_get(fx_platform_context *ctx);
FX_PLATFORM_API uint32_t fx_platform_double_click_time(fx_platform_context *ctx); /* ms */
/* ms a caret shows; 0 when it never blinks. */
FX_PLATFORM_API uint32_t fx_platform_caret_blink_time(fx_platform_context *ctx);
/* The screen kept on and the machine awake. */
FX_PLATFORM_API fx_platform_error fx_platform_set_keep_awake(fx_platform_context *ctx, bool on);
FX_PLATFORM_API bool fx_platform_keep_awake(const fx_platform_context *ctx);

/* --- Controllers ---------------------------------------------------------- */

#define FX_PLATFORM_MAX_GAMEPADS 16

typedef enum fx_platform_gamepad_button {
    FX_PLATFORM_PAD_A = 0, FX_PLATFORM_PAD_B, FX_PLATFORM_PAD_X, FX_PLATFORM_PAD_Y,
    FX_PLATFORM_PAD_LEFT_BUMPER, FX_PLATFORM_PAD_RIGHT_BUMPER, FX_PLATFORM_PAD_BACK, FX_PLATFORM_PAD_START,
    FX_PLATFORM_PAD_GUIDE, FX_PLATFORM_PAD_LEFT_THUMB, FX_PLATFORM_PAD_RIGHT_THUMB,
    FX_PLATFORM_PAD_DPAD_UP, FX_PLATFORM_PAD_DPAD_RIGHT, FX_PLATFORM_PAD_DPAD_DOWN, FX_PLATFORM_PAD_DPAD_LEFT,
    FX_PLATFORM_PAD_BUTTON_COUNT,
} fx_platform_gamepad_button;

typedef enum fx_platform_gamepad_axis {
    FX_PLATFORM_PAD_LEFT_X = 0, FX_PLATFORM_PAD_LEFT_Y, FX_PLATFORM_PAD_RIGHT_X, FX_PLATFORM_PAD_RIGHT_Y,
    FX_PLATFORM_PAD_LEFT_TRIGGER, FX_PLATFORM_PAD_RIGHT_TRIGGER,
    FX_PLATFORM_PAD_AXIS_COUNT,
} fx_platform_gamepad_axis;

/* A hat's directions, as bits. */
enum { FX_PLATFORM_HAT_UP = 1, FX_PLATFORM_HAT_RIGHT = 2, FX_PLATFORM_HAT_DOWN = 4, FX_PLATFORM_HAT_LEFT = 8 };

typedef struct fx_platform_gamepad {
    bool connected;
    bool mapped;            /* state is a standard layout's; unmapped, only raw says */
    char name[64];
    char guid[33];          /* SDL's form, ended with a 0 */
    uint8_t axis_count, button_count, hat_count;
    float raw_axes[8];      /* -1 to 1 */
    bool raw_buttons[32];
    uint8_t raw_hats[4];
    float axes[FX_PLATFORM_PAD_AXIS_COUNT]; /* sticks -1 to 1, down positive; triggers 0 to 1 */
    bool buttons[FX_PLATFORM_PAD_BUTTON_COUNT];
} fx_platform_gamepad;

/* All FX_PLATFORM_MAX_GAMEPADS slots, as of the last pump. */
FX_PLATFORM_API const fx_platform_gamepad *fx_platform_gamepads(const fx_platform_context *ctx);
/* Lines of SDL's gamecontrollerdb.txt: how many were for this system and taken. */
FX_PLATFORM_API size_t fx_platform_update_gamepad_mappings(fx_platform_context *ctx, const char *text, size_t len);
/* value past dead is stretched to fill -1 to 1 again. */
FX_PLATFORM_API float fx_platform_axis_deadzone(float value, float dead);

/* --- The system's places ---------------------------------------------------
 * These need no context, and a missing folder is not made. A path is written
 * into out, ended with a 0; *len says how long it is - or how much room it
 * wants when out was too small, which is then FX_PLATFORM_OUT_OF_MEMORY. */

typedef enum fx_platform_folder {
    FX_PLATFORM_FOLDER_HOME = 0,
    FX_PLATFORM_FOLDER_DOCUMENTS,
    FX_PLATFORM_FOLDER_CONFIG, /* settings: %APPDATA%, ~/.config */
    FX_PLATFORM_FOLDER_DATA,   /* what a program keeps: %LOCALAPPDATA%, ~/.local/share */
    FX_PLATFORM_FOLDER_CACHE,  /* what can be made again: %LOCALAPPDATA%, ~/.cache */
} fx_platform_folder;

FX_PLATFORM_API fx_platform_error fx_platform_folder_path(fx_platform_folder which, char *out, size_t cap, size_t *len);
/* The file or folder to the system's trash, where the person can take it back from. */
FX_PLATFORM_API fx_platform_error fx_platform_trash(const char *path);
/* Opened with the program the system opens it with. */
FX_PLATFORM_API fx_platform_error fx_platform_open_path(const char *path);
/* The file manager, at the folder it is in, with it selected. */
FX_PLATFORM_API fx_platform_error fx_platform_show_in_folder(const char *path);
FX_PLATFORM_API fx_platform_error fx_platform_open_url(const char *url);

/* A file the program was shipped with where it has no path: an Android
 * package's asset. Read len bytes of fd from start; the descriptor is the
 * caller's to close. UNAVAILABLE for one stored compressed, NOT_FOUND for none,
 * UNSUPPORTED where the program's files are plain files. */
typedef struct fx_platform_bundled {
    int32_t fd;
    uint64_t start, len;
} fx_platform_bundled;

FX_PLATFORM_API fx_platform_error fx_platform_bundle_open(const char *name, fx_platform_bundled *out);

typedef enum fx_platform_font {
    FX_PLATFORM_FONT_UI = 0,     /* what the system draws its own interface in */
    FX_PLATFORM_FONT_MONO,       /* and its code */
    FX_PLATFORM_FONT_EMOJI,      /* emoji in colour; NOT_FOUND where none a font library can draw */
    FX_PLATFORM_FONT_EMOJI_FLAGS, /* flags, where a system keeps them apart from the rest */
} fx_platform_font;

/* A file a font library can open, and the face in it (a .ttc's index). */
FX_PLATFORM_API fx_platform_error fx_platform_font_path(fx_platform_font which, char *out, size_t cap, size_t *len, uint32_t *index);

/* --- The person's culture -------------------------------------------------
 * Asked of the system's own ICU (icu.dll on Windows 10 and 11, libicu on
 * Android 12 and on a Linux that has it), so a culture says what the rest of
 * the machine says, with the choices the person made in its settings. Where
 * there is none it is English as the United States writes it. Patterns are
 * CLDR's letters: "y. MMMM d.", "h:mm a". Text is written into out, cut at a
 * whole character, ended with a 0; the length written is returned. Not for
 * two threads at once. */

#define FX_PLATFORM_MAX_TAG 64

/* The person's language and region, as a BCP 47 tag: "hu-HU"; "en-US" when the system does not say. */
FX_PLATFORM_API size_t fx_platform_user_locale(char out[FX_PLATFORM_MAX_TAG]);
/* Seconds east of UTC in the system's time zone at that moment, summer time included. */
FX_PLATFORM_API int32_t fx_platform_utc_offset(int64_t unix_ms);
/* The system's time zone as an IANA name, "Europe/Budapest"; empty where it does not say. */
FX_PLATFORM_API size_t fx_platform_time_zone_name(char *out, size_t cap);

typedef struct fx_platform_culture fx_platform_culture;

typedef enum fx_platform_width { FX_PLATFORM_WIDE = 0, FX_PLATFORM_ABBREVIATED, FX_PLATFORM_NARROW } fx_platform_width;
/* A name inside a date, or on its own: Polish "25 września", over a calendar "wrzesień". */
typedef enum fx_platform_name_context { FX_PLATFORM_IN_FORMAT = 0, FX_PLATFORM_STANDALONE } fx_platform_name_context;
typedef enum fx_platform_style { FX_PLATFORM_STYLE_FULL = 0, FX_PLATFORM_STYLE_LONG, FX_PLATFORM_STYLE_MEDIUM, FX_PLATFORM_STYLE_SHORT } fx_platform_style;
typedef enum fx_platform_time_unit {
    FX_PLATFORM_SECONDS = 0, FX_PLATFORM_MINUTES, FX_PLATFORM_HOURS, FX_PLATFORM_DAYS,
    FX_PLATFORM_WEEKS, FX_PLATFORM_MONTHS, FX_PLATFORM_QUARTERS, FX_PLATFORM_YEARS,
} fx_platform_time_unit;
/* Which form a noun takes after a number: English has one and other, Polish one, few, many and other. */
typedef enum fx_platform_plural {
    FX_PLATFORM_PLURAL_ZERO = 0, FX_PLATFORM_PLURAL_ONE, FX_PLATFORM_PLURAL_TWO,
    FX_PLATFORM_PLURAL_FEW, FX_PLATFORM_PLURAL_MANY, FX_PLATFORM_PLURAL_OTHER,
} fx_platform_plural;

/* The culture for a tag, or the person's own for NULL or "". A tag the system
 * does not know is the nearest one it does. NULL only when out of memory. */
FX_PLATFORM_API fx_platform_culture *fx_platform_culture_open(const char *tag);
/* English as the United States writes it, whatever the system has. */
FX_PLATFORM_API fx_platform_culture *fx_platform_culture_open_english(void);
FX_PLATFORM_API void fx_platform_culture_close(fx_platform_culture *culture);

/* What follows is the culture's, good while it is open. */
FX_PLATFORM_API const char *fx_platform_culture_tag(const fx_platform_culture *culture);
/* Whether it came from the system rather than the English fallback. */
FX_PLATFORM_API bool fx_platform_culture_from_system(const fx_platform_culture *culture);
/* month 1 to 12. */
FX_PLATFORM_API const char *fx_platform_culture_month(const fx_platform_culture *culture, uint32_t month, fx_platform_width width, fx_platform_name_context context);
/* day 1 for Monday to 7 for Sunday. */
FX_PLATFORM_API const char *fx_platform_culture_weekday(const fx_platform_culture *culture, uint32_t day, fx_platform_width width, fx_platform_name_context context);
/* 0 before noon, 1 after: "de.", "du."; "AM", "PM". */
FX_PLATFORM_API const char *fx_platform_culture_day_period(const fx_platform_culture *culture, uint32_t which);
/* 0 before the common era, 1 in it; WIDE or ABBREVIATED. */
FX_PLATFORM_API const char *fx_platform_culture_era(const fx_platform_culture *culture, uint32_t which, fx_platform_width width);
/* quarter 1 to 4; WIDE or ABBREVIATED. */
FX_PLATFORM_API const char *fx_platform_culture_quarter(const fx_platform_culture *culture, uint32_t quarter, fx_platform_width width);
FX_PLATFORM_API const char *fx_platform_culture_date_pattern(const fx_platform_culture *culture, fx_platform_style style);
FX_PLATFORM_API const char *fx_platform_culture_time_pattern(const fx_platform_culture *culture, fx_platform_style style);
/* A date and a time together, as the culture joins them. */
FX_PLATFORM_API const char *fx_platform_culture_date_time_pattern(const fx_platform_culture *culture, fx_platform_style date, fx_platform_style time);
/* The day a week starts on, 1 for Monday to 7 for Sunday. */
FX_PLATFORM_API uint32_t fx_platform_culture_first_weekday(const fx_platform_culture *culture);
/* How many of its days the first week of a year must have. */
FX_PLATFORM_API uint32_t fx_platform_culture_minimal_days(const fx_platform_culture *culture);
FX_PLATFORM_API bool fx_platform_culture_twelve_hours(const fx_platform_culture *culture);

/* The best pattern for a skeleton, the letters wanted in any order: "MMMMd"
 * is "MMMM d." in Hungarian and "MMMM d" in English. The fallback gives the
 * skeleton back. */
FX_PLATFORM_API size_t fx_platform_culture_best_pattern(fx_platform_culture *culture, const char *skeleton, char *out, size_t cap);
/* How long ago or from now: -1 days is "tegnap", "yesterday"; numeric, "1 day ago". */
FX_PLATFORM_API size_t fx_platform_culture_relative(fx_platform_culture *culture, double value, fx_platform_time_unit unit,
                                                    fx_platform_width width, bool numeric, char *out, size_t cap);
FX_PLATFORM_API fx_platform_plural fx_platform_culture_plural(fx_platform_culture *culture, double n);
/* A value with its unit's name: "5 óra", "5 hours", "5 hr". */
FX_PLATFORM_API size_t fx_platform_culture_amount(fx_platform_culture *culture, double value, fx_platform_time_unit unit,
                                                  fx_platform_width width, char *out, size_t cap);
/* Items one after another as the culture lists them: "1 hour, 5 minutes". */
FX_PLATFORM_API size_t fx_platform_culture_list(fx_platform_culture *culture, const char *const *items, size_t count,
                                                fx_platform_width width, char *out, size_t cap);
/* The system time zone's name at that moment: "Central European Summer Time", short "CEST". Empty for the fallback. */
FX_PLATFORM_API size_t fx_platform_culture_zone_name(const fx_platform_culture *culture, int64_t unix_ms, bool long_name, char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif /* FLUXION_PLATFORM_H */
