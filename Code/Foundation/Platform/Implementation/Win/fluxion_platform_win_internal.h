/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* What the files of the Win32 backend share: its state, a window's, and the
 * calls one file makes into another. Each file has one part of it:
 *   fluxion_platform_win.c            opening, the pump, waking it, the table
 *   fluxion_platform_win_window.c     windows: size, place, state, frame
 *   fluxion_platform_win_messages.c   the window procedure: every event
 *   fluxion_platform_win_keys.c       scancodes, keys and modifiers
 *   fluxion_platform_win_cursor.c     the pointer, cursor images and icons
 *   fluxion_platform_win_monitor.c    monitors and fullscreen
 *   fluxion_platform_win_text.c       IMM32 composition
 *   fluxion_platform_win_clipboard.c  the clipboard
 *   fluxion_platform_win_dialog.c     the open dialog, on a thread of its own
 *   fluxion_platform_win_com.c        ole32, opened once for whatever wants COM
 *   fluxion_platform_win_shell.c      a file or an address handed to the shell
 *   fluxion_platform_win_folders.c    the known folders
 *   fluxion_platform_win_trash.c      the Recycle Bin
 *   fluxion_platform_win_fonts.c      the system's fonts, through the registry
 *   fluxion_platform_win_culture.c    the locale, the time zone, and ICU
 *   fluxion_platform_win_xinput.c     XInput controllers
 *   fluxion_platform_win_wgl.c        OpenGL through WGL
 *   fluxion_platform_win_vulkan.c     a Vulkan surface */
#ifndef FLUXION_PLATFORM_WIN_INTERNAL_H
#define FLUXION_PLATFORM_WIN_INTERNAL_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef UNICODE
#define UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "../fluxion_platform_internal.h"

#include <windows.h>

/* Every window keeps one DC for its life: an OpenGL context needs it, and the others are made, titled and resized faster with it. */
#define FX_WIN_CLASS L"fluxion.platform.window"
#define FX_WIN_WAKE (WM_APP + 0x0F1)
/* A window restored from iconified that Windows maximizes again is unmaximized
 * on a timer: every 50 ms, at most 20 times. */
#define FX_WIN_UNMAXIMIZE_TIMER 1
#define FX_WIN_UNMAXIMIZE_EVERY_MS 50
#define FX_WIN_UNMAXIMIZE_TRIES 20

typedef struct win_context {
    HDC hdc;
    HGLRC hglrc;
    fx_platform_gl_config config;
} win_context;

/* opengl32.dll, opened for the first window with a context. */
typedef struct win_gl {
    HMODULE lib;
    HGLRC(WINAPI *create)(HDC);
    BOOL(WINAPI *destroy)(HGLRC);
    BOOL(WINAPI *share)(HGLRC, HGLRC);
    BOOL(WINAPI *make_current)(HDC, HGLRC);
    PROC(WINAPI *get_proc)(LPCSTR);
    HGLRC(WINAPI *current_context)(void);
    HDC(WINAPI *current_dc)(void);
    /* Found through a context made the old way. */
    HGLRC(WINAPI *create_attribs)(HDC, HGLRC, const int *);
    BOOL(WINAPI *choose_format)(HDC, const int *, const FLOAT *, UINT, int *, UINT *);
    BOOL(WINAPI *swap_interval)(int);
    bool tried, probed, has_adaptive, has_srgb, has_es2;
} win_gl;

/* XInput: four slots. An empty one is slow to ask about, so a thread of its
 * own asks about those when a device arrives (and every few seconds besides),
 * and the pump reads only the ones with a pad in. */
typedef struct win_pads {
    HMODULE lib;
    FARPROC get_state, get_caps;
    HANDLE thread, stop, rescan;
    HDEVNOTIFY notify[2];
    atomic_uint present;
    bool tried;
} win_pads;

typedef struct win_dialog win_dialog;

/* ole32.dll's calls. */
typedef struct win_ole {
    HRESULT(WINAPI *ole_initialize)(void *);
    void(WINAPI *ole_uninitialize)(void);
    HRESULT(WINAPI *initialize)(void *, DWORD);
    void(WINAPI *uninitialize)(void);
    HRESULT(WINAPI *create)(const GUID *, void *, DWORD, const GUID *, void **);
    void *(WINAPI *alloc)(SIZE_T);
    void(WINAPI *free)(void *);
} win_ole;

typedef UINT(WINAPI *win_dpi_for_window_fn)(HWND);
typedef HRESULT(WINAPI *win_dpi_for_monitor_fn)(HMONITOR, int, UINT *, UINT *);

typedef struct win_impl {
    fx_platform_context *ctx;
    HINSTANCE instance;
    ATOM atom;
    HICON program_big, program_small;
    HWND wake; /* message-only: wakes the pump, and owns the clipboard */
    atomic_bool wake_owed;
    DWORD thread; /* the context's */
    DWORD clipboard_seq; /* the clipboard's change the answer below is for */
    bool clipboard_has_text;
    HANDLE timer; /* high-resolution, for short waits */
    win_dpi_for_window_fn dpi_for_window;
    win_dpi_for_monitor_fn dpi_for_monitor;
    HMODULE shcore;
    win_pads pads;
    win_gl gl;
    win_dialog *dialog;
    bool alt_graph;
} win_impl;

typedef struct win_window {
    HWND hwnd;
    fx_platform_window id;
    win_impl *impl;
    DWORD style;
    fx__size_limits limits;
    bool decorated, resizable, iconified, maximized, restore_to_normal, is_fullscreen;
    uint8_t unmaximize_left;
    uint32_t fb_width, fb_height;
    /* The pointer. */
    double last_x, last_y;
    bool has_position, inside, focused, held, frame_click, raw_motion, has_raw_last;
    fx_platform_cursor_mode mode;
    HCURSOR shape, image;
    HICON icon_small, icon_big;
    int32_t saved_x, saved_y, raw_last_x, raw_last_y;
    uint16_t pending_surrogate;
    /* Fullscreen. */
    WINDOWPLACEMENT saved_placement;
    DWORD saved_style;
    wchar_t mode_changed_on[32];
    win_context *context;
} win_window;

/* fluxion_platform_win.c */
void fx__win_push(win_impl *self, fx_platform_event e);
void fx__win_push_state(win_impl *self, fx_platform_event_kind kind, fx_platform_window id, bool value);
/* UTF-8 (WTF-8 when wtf) as a wide string: in buf when it fits, else malloc's; NULL when it is not. */
wchar_t *fx__win_wide_in(const char *text, bool wtf, wchar_t *buf, size_t cap);
#define fx__win_wide(text, wtf) fx__win_wide_in((text), (wtf), NULL, 0)
#define fx__win_wide_free(p, buf) ((p) != (buf) ? free(p) : (void)0)
/* A wide path handed back as fx_platform_folder_path says, in WTF-8. */
fx_platform_error fx__win_put_wide(char *out, size_t cap, size_t *len, const wchar_t *wide, size_t units);

/* fluxion_platform_win_messages.c */
LRESULT CALLBACK fx__win_window_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);

/* fluxion_platform_win_keys.c */
uint32_t fx__win_read_mods(win_impl *self);
bool fx__win_right_alt_next(void);
uint32_t fx__win_scancode(WPARAM wparam, LPARAM lparam);
fx_platform_key fx__win_key_from_scancode(uint32_t scancode);

/* fluxion_platform_win_cursor.c */
void fx__win_hold(win_window *win);
void fx__win_let_go(win_window *win);
void fx__win_clip_to_window(win_window *win, bool on);
HCURSOR fx__win_pointer_shape(const win_window *win);

/* fluxion_platform_win_window.c */
void fx__win_set_style(HWND hwnd, DWORD style);

/* fluxion_platform_win_monitor.c */
void fx__win_restore_display_mode(win_window *win);

/* fluxion_platform_win_text.c */
void fx__win_set_preedit(win_impl *self, win_window *win, const char *text, size_t len, int32_t caret);
void fx__win_read_composition(win_impl *self, win_window *win);

/* fluxion_platform_win_dialog.c */
void fx__win_dialog_owner_gone(win_impl *self, HWND owner);
void fx__win_dialog_pump(win_impl *self);
HANDLE fx__win_dialog_thread(win_impl *self);
void fx__win_dialogs_close(win_impl *self);

/* fluxion_platform_win_com.c: NULL when the system has no COM. */
const win_ole *fx__win_ole(void);
/* A single-threaded apartment, as the shell wants; a thread already in another keeps it. */
bool fx__win_com_enter(const win_ole *ole);
void fx__win_com_leave(const win_ole *ole, bool entered);

/* fluxion_platform_win_shell.c: the whole path, backslashed, with two zeros on its end (a list of one, as the shell's file calls take),
 * for the caller to free; NOT_FOUND when nothing is there. */
fx_platform_error fx__win_full_path(const char *path, wchar_t **out);

/* fluxion_platform_win_xinput.c */
void fx__win_pads_close(win_pads *pads);
/* A device came or went: the empty slots are asked about again. */
void fx__win_pads_rescan(win_pads *pads);

/* fluxion_platform_win_wgl.c */
fx_platform_error fx__win_attach_context(win_impl *self, win_window *win, const fx_platform_gl_config *config, win_window *share);
void fx__win_destroy_context(win_impl *self, win_window *win);
void fx__win_gl_close(win_gl *gl);

/* The table's calls, each in the file of its part. */
#define FX_WIN_CALLS(X)                                                                                                                    \
    X(fx_platform_error, open, fx_platform_context *ctx, void **out)                                                                       \
    X(void, close, void *impl)                                                                                                             \
    X(fx_platform_error, create_window, void *impl, fx_platform_window id, const fx__window_desc *desc, void **out)                        \
    X(void, destroy_window, void *impl, void *native)                                                                                      \
    X(fx_platform_error, pump, void *impl)                                                                                                 \
    X(void, wait, void *impl, int32_t timeout_ms)                                                                                          \
    X(void, post, void *impl)                                                                                                              \
    X(fx_platform_error, set_title, void *impl, void *native, const char *title)                                                           \
    X(void, set_visible, void *impl, void *native, bool visible)                                                                           \
    X(void, size, void *impl, void *native, uint32_t out[2])                                                                               \
    X(void, framebuffer_size, void *impl, void *native, uint32_t out[2])                                                                   \
    X(void, content_scale, void *impl, void *native, float out[2])                                                                   \
    X(void, position, void *impl, void *native, int32_t out[2])                                                                            \
    X(fx_platform_error, set_position, void *impl, void *native, int32_t x, int32_t y)                                                     \
    X(fx_platform_error, set_size, void *impl, void *native, uint32_t width, uint32_t height)                                              \
    X(fx_platform_error, set_state, void *impl, void *native, fx__window_state wanted)                                                      \
    X(bool, get_state, void *impl, void *native, fx__window_state which)                                                                   \
    X(fx_platform_error, set_size_limits, void *impl, void *native, fx__size_limits limits)                                                \
    X(fx_platform_error, set_opacity, void *impl, void *native, float opacity)                                                             \
    X(fx_platform_error, set_decorated, void *impl, void *native, bool on)                                                                 \
    X(fx_platform_error, set_resizable, void *impl, void *native, bool on)                                                                 \
    X(fx_platform_error, set_topmost, void *impl, void *native, bool on)                                                                   \
    X(fx_platform_error, set_keep_awake, void *impl, bool on)                                                                              \
    X(fx_platform_error, set_cursor_mode, void *impl, void *native, fx_platform_cursor_mode mode)                                          \
    X(bool, set_raw_mouse_motion, void *impl, void *native, bool on)                                                                       \
    X(fx_platform_error, set_cursor_pos, void *impl, void *native, double x, double y)                                                     \
    X(fx_platform_error, set_cursor_shape, void *impl, void *native, fx_platform_cursor_shape shape)                                       \
    X(fx_platform_error, set_cursor_image, void *impl, void *native, const fx_platform_image *image)                                       \
    X(fx_platform_error, set_icon, void *impl, void *native, const fx_platform_image *images, size_t count)                                \
    X(bool, program_icon, void *impl)                                                                                                      \
    X(fx_platform_scroll_lines, scroll_lines, void *impl)                                                                                  \
    X(uint32_t, double_click_time, void *impl)                                                                                             \
    X(uint32_t, caret_blink_time, void *impl)                                                                                              \
    X(fx_platform_error, monitors, void *impl, fx__monitor_list *out)                                                                      \
    X(fx_platform_error, monitor_modes, void *impl, const fx_platform_monitor *monitor, fx__mode_list *out)                                \
    X(ptrdiff_t, window_monitor, void *impl, void *native, const fx_platform_monitor *list, size_t count)                                 \
    X(fx_platform_error, set_fullscreen, void *impl, void *native, const fx_platform_fullscreen *wanted, const fx_platform_monitor *target) \
    X(void, poll_gamepads, void *impl, fx_platform_gamepad pads[FX_PLATFORM_MAX_GAMEPADS])                                                 \
    X(fx_platform_error, make_current, void *impl, void *native)                                                                           \
    X(void, clear_current, void *impl)                                                                                                     \
    X(fx_platform_error, swap_buffers, void *impl, void *native)                                                                           \
    X(fx_platform_error, set_swap_interval, void *impl, void *native, int32_t interval)                                                    \
    X(fx_platform_gl_proc, get_proc_address, void *impl, void *native, const char *name)                                                   \
    X(bool, gl_config, void *impl, void *native, fx_platform_gl_config *out)                                                               \
    X(fx_platform_error, create_vulkan_surface, void *impl, void *native, uintptr_t instance, fx_platform_vk_get_instance_proc_addr get_proc, \
      const void *allocator, uint64_t *surface)                                                                                            \
    X(fx_platform_error, set_text_input, void *impl, void *native, bool on)                                                                \
    X(fx_platform_error, set_text_input_area, void *impl, void *native, int32_t x, int32_t y, uint32_t width, uint32_t height)             \
    X(fx_platform_error, set_clipboard_text, void *impl, const char *text, size_t len)                                                     \
    X(fx_platform_error, clipboard_text, void *impl, fx__bytes *out)                                                                       \
    X(bool, has_clipboard_text, void *impl)                                                                                                \
    X(fx_platform_error, show_dialog, void *impl, const fx__dialog_request *request)                                                       \
    X(fx_platform_error, chosen_file, void *impl, size_t index, const char *path, fx__bytes *out)                                          \
    X(uintptr_t, native_handle, void *impl, void *native)

#define FX_WIN_DECLARE(ret, name, ...) ret fx__win_##name(__VA_ARGS__);
FX_WIN_CALLS(FX_WIN_DECLARE)
#undef FX_WIN_DECLARE

#endif
