/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* What a backend answers to, and what the context keeps for all of them. A
 * backend is a table of calls (fx__backend) and its own state (impl); a
 * window is the backend's own pointer (native), kept by the context beside
 * what the program set on it. */
#ifndef FLUXION_PLATFORM_INTERNAL_H
#define FLUXION_PLATFORM_INTERNAL_H

#define FX_PLATFORM_BUILD 1
#include "fluxion_platform.h"

#include "fluxion_dyn.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#define FX_MIN(a, b) ((a) < (b) ? (a) : (b))
#define FX_MAX(a, b) ((a) > (b) ? (a) : (b))
#define FX_COUNT(a) (sizeof(a) / sizeof *(a))

/* A table of a library's calls from one list: X(ret, name, args) for each it
 * must have, O(...) for each it may lack (left NULL). FX_CALLS makes the
 * table, FX_CALL_FIELDS its fields for fx__bind. */
#define FX__CALL_MEMBER(ret, name, args) ret(*name) args;
#define FX__CALL_ONE(ret, name, args) +1
#define FX__CALL_FIELD(ret, name, args) {#name},
#define FX__CALL_OPTIONAL(ret, name, args) {#name, NULL, 0, 1},
#define FX_CALLS(type, LIST) \
    typedef union type { \
        struct { LIST(FX__CALL_MEMBER, FX__CALL_MEMBER) }; \
        fx_dyn_proc procs[0 LIST(FX__CALL_ONE, FX__CALL_ONE)]; \
    } type
#define FX_CALL_FIELDS(LIST) {LIST(FX__CALL_FIELD, FX__CALL_OPTIONAL)}
/* The first of names that opens and has every call fields needs, bound into
 * procs; NULL when none does. */
fx_dyn_handle fx__bind(const char *const *names, size_t count, const fx_dyn_field *fields, size_t n, fx_dyn_proc *procs);

/* Room for need items in a list that doubles as it grows. */
bool fx__grow(void **items, size_t *cap, size_t need, size_t size);
#define GROW(items, cap, need) fx__grow((void **)&(items), &(cap), (need), sizeof *(items))

/* Events heard between pumps wait for the next one, at most this many. */
#define FX_LATER_MAX 256

typedef struct fx__window_desc {
    const char *title;
    uint32_t width, height;
    bool resizable, decorated, visible, maximized;
    const fx_platform_gl_config *gl;
    void *gl_share; /* another window's native */
} fx__window_desc;

typedef enum fx__window_state {
    FX__ICONIFIED,
    FX__MAXIMIZED,
    FX__RESTORED,
    FX__FOCUSED,
    FX__ATTENTION,
} fx__window_state;

typedef struct fx__size_limits {
    uint32_t min_width, min_height, max_width, max_height;
} fx__size_limits;

/* A size brought within limits, 0 there being none. */
static inline void fx__clamp_size(const fx__size_limits *l, uint32_t *width, uint32_t *height) {
    *width = FX_MAX(*width, l->min_width), *height = FX_MAX(*height, l->min_height);
    if (l->max_width) *width = FX_MIN(*width, l->max_width);
    if (l->max_height) *height = FX_MIN(*height, l->max_height);
}

typedef struct fx__dialog_request {
    fx_platform_dialog id;
    void *owner; /* a native, or NULL */
    fx_platform_window window;
    bool folder, multiple;
    const char *title;
    const fx_platform_file_filter *filters;
    size_t filter_count;
    const char *initial_folder;
} fx__dialog_request;

/* A list a backend fills, growing as it must. */
typedef struct fx__monitor_list {
    fx_platform_monitor *items;
    size_t len, cap;
} fx__monitor_list;

typedef struct fx__mode_list {
    fx_platform_video_mode *items;
    size_t len, cap;
} fx__mode_list;

typedef struct fx__bytes {
    char *items;
    size_t len, cap;
} fx__bytes;

typedef struct fx_platform_context fx_platform_context;

/* Every call a backend answers. A NULL one is a thing it cannot do. */
typedef struct fx__backend {
    fx_platform_backend backend;
    fx_platform_error (*open)(fx_platform_context *ctx, void **impl);
    void (*close)(void *impl);
    fx_platform_error (*create_window)(void *impl, fx_platform_window id, const fx__window_desc *desc, void **native);
    void (*destroy_window)(void *impl, void *native);
    fx_platform_error (*pump)(void *impl);
    void (*wait)(void *impl, int32_t timeout_ms);
    void (*post)(void *impl);
    fx_platform_error (*set_title)(void *impl, void *native, const char *title);
    void (*set_visible)(void *impl, void *native, bool visible);
    void (*size)(void *impl, void *native, uint32_t out[2]);
    void (*framebuffer_size)(void *impl, void *native, uint32_t out[2]);
    void (*content_scale)(void *impl, void *native, float out[2]);
    void (*position)(void *impl, void *native, int32_t out[2]);
    fx_platform_error (*set_position)(void *impl, void *native, int32_t x, int32_t y);
    fx_platform_error (*set_size)(void *impl, void *native, uint32_t width, uint32_t height);
    fx_platform_error (*set_state)(void *impl, void *native, fx__window_state wanted);
    bool (*get_state)(void *impl, void *native, fx__window_state which);
    fx_platform_error (*set_size_limits)(void *impl, void *native, fx__size_limits limits);
    fx_platform_error (*set_opacity)(void *impl, void *native, float opacity);
    fx_platform_error (*set_decorated)(void *impl, void *native, bool on);
    fx_platform_error (*set_resizable)(void *impl, void *native, bool on);
    fx_platform_error (*set_topmost)(void *impl, void *native, bool on);
    fx_platform_error (*set_keep_awake)(void *impl, bool on);
    fx_platform_error (*set_cursor_mode)(void *impl, void *native, fx_platform_cursor_mode mode);
    bool (*set_raw_mouse_motion)(void *impl, void *native, bool on);
    fx_platform_error (*set_cursor_pos)(void *impl, void *native, double x, double y);
    fx_platform_error (*set_cursor_shape)(void *impl, void *native, fx_platform_cursor_shape shape);
    fx_platform_error (*set_cursor_image)(void *impl, void *native, const fx_platform_image *image);
    fx_platform_error (*set_icon)(void *impl, void *native, const fx_platform_image *images, size_t count);
    bool (*program_icon)(void *impl);
    fx_platform_insets (*safe_area)(void *impl, void *native);
    fx_platform_scroll_lines (*scroll_lines)(void *impl);
    uint32_t (*double_click_time)(void *impl);
    uint32_t (*caret_blink_time)(void *impl);
    fx_platform_error (*monitors)(void *impl, fx__monitor_list *out);
    fx_platform_error (*monitor_modes)(void *impl, const fx_platform_monitor *monitor, fx__mode_list *out);
    ptrdiff_t (*window_monitor)(void *impl, void *native, const fx_platform_monitor *list, size_t count);
    fx_platform_error (*set_fullscreen)(void *impl, void *native, const fx_platform_fullscreen *wanted, const fx_platform_monitor *target);
    void (*poll_gamepads)(void *impl, fx_platform_gamepad pads[FX_PLATFORM_MAX_GAMEPADS]);
    fx_platform_error (*make_current)(void *impl, void *native);
    void (*clear_current)(void *impl);
    fx_platform_error (*swap_buffers)(void *impl, void *native);
    fx_platform_error (*set_swap_interval)(void *impl, void *native, int32_t interval);
    fx_platform_gl_proc (*get_proc_address)(void *impl, void *native, const char *name);
    bool (*gl_config)(void *impl, void *native, fx_platform_gl_config *out);
    fx_platform_error (*create_vulkan_surface)(void *impl, void *native, uintptr_t instance, fx_platform_vk_get_instance_proc_addr get_proc,
                                               const void *allocator, uint64_t *surface);
    fx_platform_error (*set_text_input)(void *impl, void *native, bool on);
    fx_platform_error (*set_text_input_area)(void *impl, void *native, int32_t x, int32_t y, uint32_t width, uint32_t height);
    fx_platform_error (*set_text_input_field)(void *impl, void *native, const fx_platform_text_field *field);
    fx_platform_error (*set_clipboard_text)(void *impl, const char *text, size_t len);
    fx_platform_error (*clipboard_text)(void *impl, fx__bytes *out);
    bool (*has_clipboard_text)(void *impl);
    fx_platform_error (*show_dialog)(void *impl, const fx__dialog_request *request);
    fx_platform_error (*chosen_file)(void *impl, size_t index, const char *path, fx__bytes *out);
    fx_platform_error (*dropped_file)(void *impl, size_t index, fx__bytes *out);
    uintptr_t (*native_handle)(void *impl, void *native);
} fx__backend;

typedef struct fx__entry {
    fx_platform_window id;
    void *native;
    bool should_close, raw_motion, text_input, decorated, resizable, topmost;
    fx_platform_cursor_mode cursor_mode;
    fx_platform_cursor_shape cursor_shape;
    fx_platform_fullscreen fullscreen;
    fx_platform_rect text_area;
    bool shown;                  /* as the program last asked */
    bool is_elsewhere, maximized; /* maximized: what it is asked to be meanwhile */
    fx_platform_elsewhere where;
} fx__entry;

typedef struct fx__mapping fx__mapping;

/* A bump allocator for what an event points at: paths. Emptied by each pump. */
typedef struct fx__arena {
    char *block;
    size_t used, cap;
    char **old;     /* blocks outgrown this pump, freed by the next */
    size_t old_len, old_cap;
} fx__arena;

struct fx_platform_context {
    const fx__backend *vt;
    void *impl;

    /* The events of the last pump [0, pumped), and after them those heard since. */
    fx_platform_event *events;
    size_t len, cap, read, pumped;
    bool push_failed;
    fx__arena arena;

    fx__entry *windows;
    size_t window_len, window_cap;
    uint32_t next_id, next_dialog;

    /* Polled input. */
    bool down[FX_PLATFORM_KEY_LAST + 1], latched[FX_PLATFORM_KEY_LAST + 1];
    bool buttons_down[FX_PLATFORM_MOUSE_LAST + 1], buttons_latched[FX_PLATFORM_MOUSE_LAST + 1];
    double cursor_x, cursor_y;
    uint32_t mods;
    bool sticky, keep_awake;

    fx__monitor_list monitors;
    bool monitors_known;
    fx__mode_list *modes; /* one a monitor, asked when first wanted */
    bool *modes_known;

    fx_platform_gamepad pads[FX_PLATFORM_MAX_GAMEPADS];
    fx__mapping *mappings;
    size_t mapping_len, mapping_cap;

    fx__bytes clipboard;
    char **chosen;
    size_t chosen_len;

    fx_platform_preedit preedit;
    fx_platform_edited_text edited;
};

/* Between the parts of the context. */
/* In the system's units, as the program sees it. */
void fx__elsewhere_size(const fx__entry *e, uint32_t out[2]);
fx__entry *fx__entry_of(const fx_platform_context *ctx, fx_platform_window w);
void fx__clear_input(fx_platform_context *ctx);
void fx__apply_input(fx_platform_context *ctx, const fx_platform_event *e);
void fx__refresh_gamepads(fx_platform_context *ctx);
void fx__forget_modes(fx_platform_context *ctx);
void fx__forget_chosen(fx_platform_context *ctx);
fx_platform_error fx__keep_chosen(fx_platform_context *ctx, const fx_platform_event *e);

/* A window's call: UNAVAILABLE for a window not there or a call the backend has not. */
#define WINDOW_CALL(call, ...)                                 \
    fx__entry *e = fx__entry_of(ctx, w);                       \
    if (!e || !ctx->vt->call) return FX_PLATFORM_UNAVAILABLE;  \
    return ctx->vt->call(ctx->impl, e->native, __VA_ARGS__)

/* A setting the context remembers once the backend took it. */
#define REMEMBERED(call, field, value)                                   \
    fx__entry *e = fx__entry_of(ctx, w);                                 \
    if (!e || !ctx->vt->call) return FX_PLATFORM_UNAVAILABLE;            \
    fx_platform_error err = ctx->vt->call(ctx->impl, e->native, value);  \
    if (!err) e->field = value;                                          \
    return err

/* An event of the library's own, whatever it is about. */
void fx__queue(fx_platform_context *ctx, const fx_platform_event *e);

/* For the backends: what the system said. */
void fx__push(fx_platform_context *ctx, const fx_platform_event *e);
/* Room for what an event of this pump points at; NULL sets push_failed. */
void *fx__arena_alloc(fx_platform_context *ctx, size_t size);
char *fx__arena_strdup(fx_platform_context *ctx, const char *text, size_t len);
bool fx__monitor_push(fx__monitor_list *list, const fx_platform_monitor *m);
bool fx__mode_push(fx__mode_list *list, fx_platform_video_mode m);
bool fx__bytes_append(fx__bytes *b, const void *data, size_t len);
bool fx__bytes_reserve(fx__bytes *b, size_t more);
void fx__set_name(char *out, size_t cap, const char *text, size_t len);
/* text into out, ended with a 0, as the place calls say: OUT_OF_MEMORY with *len
 * the room it wants when out is too small. */
fx_platform_error fx__put_text(char *out, size_t cap, size_t *len, const char *text, size_t n);

/* Text. */
bool fx__utf8_valid(const char *text, size_t len);
size_t fx__utf8_truncate(const char *text, size_t len, size_t limit);
/* UTF-16 or WTF-16 to UTF-8, lone halves as U+FFFD (or as WTF-8 when wtf): the bytes written. */
size_t fx__utf16_to_utf8(const uint16_t *units, size_t count, char *out, size_t cap, bool wtf);
size_t fx__utf16_to_utf8_len(const uint16_t *units, size_t count, bool wtf);
/* UTF-8 (WTF-8 when wtf) to UTF-16: the units, -1 when it is not; crlf puts \r before a lone \n. */
ptrdiff_t fx__utf8_to_utf16(const char *text, size_t len, uint16_t *out, size_t cap, bool crlf, bool wtf);
/* A CHAR for each code point of UTF-8 text that is not a control character. */
void fx__push_text(fx_platform_context *ctx, fx_platform_window id, const char *text, size_t len, uint32_t mods);
/* Lines ended by \n, no trailing zeros, invalid bytes replaced. */
bool fx__normalize_text(fx__bytes *text);

/* A double click, where the system does not say: the second press of a
 * button on one window close enough in time and place. time_ms is the
 * system's own clock for the event, which wraps. */
typedef struct fx__clicks {
    fx_platform_window window;
    int button; /* -1: none */
    uint32_t time_ms;
    double x, y;
} fx__clicks;

bool fx__clicks_press(fx__clicks *c, fx_platform_window window, int button, double x, double y, uint32_t time_ms, uint32_t limit_ms, double distance);
/* For a rule that times the pair from the first release, as Android's double tap does. */
void fx__clicks_release(fx__clicks *c, int button, uint32_t time_ms);

/* Cursor modes: which hide the pointer, and which keep it in the window. */
static inline bool fx__mode_hides(fx_platform_cursor_mode m) {
    return m == FX_PLATFORM_CURSOR_HIDDEN || m == FX_PLATFORM_CURSOR_DISABLED || m == FX_PLATFORM_CURSOR_CONFINED_HIDDEN;
}
static inline bool fx__mode_confines(fx_platform_cursor_mode m) {
    return m == FX_PLATFORM_CURSOR_CAPTURED || m == FX_PLATFORM_CURSOR_DISABLED || m == FX_PLATFORM_CURSOR_CONFINED_HIDDEN;
}
/* A window that has let go - a confining mode in the background - shows the pointer again. */
static inline bool fx__pointer_hidden(fx_platform_cursor_mode m, bool held) {
    return fx__mode_hides(m) && (m == FX_PLATFORM_CURSOR_HIDDEN || held);
}

/* Keys. */
fx_platform_key fx__virtual_from_letter(fx_platform_key physical, int letter);
fx_platform_key fx__virtual_from_typed(fx_platform_key physical, uint32_t typed);

/* Controllers. */
void fx__gamepad_clear(fx_platform_gamepad *pad);
void fx__guid_from_usb(char out[33], uint16_t bus, uint16_t vendor, uint16_t product, uint16_t version);
float fx__normalize_axis(int32_t value, int32_t minimum, int32_t maximum);

/* OpenGL: what a context is asked for, and a name in a list of extensions. */
bool fx__gl_wants_profile(const fx_platform_gl_config *config);
bool fx__gl_wants_forward_compatible(const fx_platform_gl_config *config);
bool fx__has_word(const char *list, const char *word);

/* Dialogs: "*.png;*.jpg" for a filter, in out: its length. */
size_t fx__filter_pattern(const fx_platform_file_filter *filter, char *out, size_t cap);
const char *fx__bare_extension(const char *extension);

/* The culture's part each system has: where its ICU is (the resolver set, and
 * the suffix its C names carry, "" for none), and without one the locale the
 * person chose and the time zone's offset. */
bool fx__icu_open(fx_dyn_resolver *resolver, char suffix[8]);
size_t fx__native_locale(char out[FX_PLATFORM_MAX_TAG]);
int32_t fx__native_offset(int64_t unix_ms);
#if FX_PLATFORM_WEB
/* The page's time zone, which has no ICU to ask. */
size_t fx__native_zone(char *out, size_t cap);
#endif

/* The backends this build has. */
extern const fx__backend fx__none_backend;
#if FX_PLATFORM_WINDOWS
extern const fx__backend fx__win32_backend;
#endif
#if FX_PLATFORM_LINUX && !FX_PLATFORM_ANDROID
extern const fx__backend fx__x11_backend;
extern const fx__backend fx__wayland_backend;
#endif
#if FX_PLATFORM_ANDROID
extern const fx__backend fx__android_backend;
#endif
#if FX_PLATFORM_WEB
extern const fx__backend fx__web_backend;
#endif

#endif
