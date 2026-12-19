/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* What X11 and Wayland share on a Linux desktop, and the system's places
 * there. The files:
 *   fluxion_platform_linux_dbus.c      D-Bus's wire format: messages written and read
 *   fluxion_platform_linux_bus.c       the session bus: its socket, the login, calls
 *   fluxion_platform_linux_portal.c    what the desktop portal and zenity or kdialog are told
 *   fluxion_platform_linux_dialog.c    the open dialog, on a thread of its own
 *   fluxion_platform_linux_run.c       a program found on PATH, run and waited for
 *   fluxion_platform_linux_shell.c     a file, a folder or a link handed to the desktop
 *   fluxion_platform_linux_keys.c      the kernel's key codes, and what a keysym types
 *   fluxion_platform_linux_folders.c   the XDG base and user folders
 *   fluxion_platform_linux_trash.c     the freedesktop.org trash
 *   fluxion_platform_linux_fonts.c     fontconfig's answer, or the usual places
 *   fluxion_platform_linux_gamepad.c   controllers, from evdev
 *   fluxion_platform_linux_settings.c  the desktop's double click, caret and scroll settings
 *   fluxion_platform_linux_xkb.c       libxkbcommon: keys to keys and text
 *   fluxion_platform_linux_drop.c      text/uri-list, the list a drop carries */
#ifndef FLUXION_PLATFORM_LINUX_INTERNAL_H
#define FLUXION_PLATFORM_LINUX_INTERNAL_H

#include "../Posix/fluxion_platform_posix_internal.h"

#include <pthread.h>

/* --- D-Bus ------------------------------------------------------------------ */

enum { DBUS_METHOD_CALL = 1, DBUS_METHOD_RETURN, DBUS_ERROR, DBUS_SIGNAL };

typedef struct dbus_call {
    const char *destination, *path, *interface, *member, *signature;
    bool no_reply;
} dbus_call;

/* A message being written; failed once it ran out of memory, and then sends nothing. */
typedef struct dbus_writer {
    fx__bytes bytes;
    size_t body_start;
    bool failed;
} dbus_writer;

void dbus_begin(dbus_writer *w, uint32_t serial, const dbus_call *call);
void dbus_byte(dbus_writer *w, uint8_t value);
void dbus_uint32(dbus_writer *w, uint32_t value);
void dbus_bool(dbus_writer *w, bool value);
void dbus_string(dbus_writer *w, const char *value);
void dbus_signature(dbus_writer *w, const char *value);
void dbus_bytes_with_zero(dbus_writer *w, const char *value);
/* Where an array's length goes, and where its elements start. */
typedef struct dbus_array {
    size_t length_at, start;
} dbus_array;

dbus_array dbus_begin_array(dbus_writer *w, size_t element_alignment);
void dbus_end_array(dbus_writer *w, dbus_array array);
void dbus_begin_struct(dbus_writer *w);
/* A {sv} entry's key and the kind of its value. */
void dbus_option(dbus_writer *w, const char *key, const char *kind);
/* The message, its body's length set; NULL when it failed. */
const char *dbus_finish(dbus_writer *w, size_t *len);
void dbus_writer_free(dbus_writer *w);

/* A message being read: every call fails once one has. */
typedef struct dbus_reader {
    const char *bytes;
    size_t len, pos;
    bool big, bad;
} dbus_reader;

typedef struct dbus_string_view {
    const char *text;
    size_t len;
} dbus_string_view;

typedef struct dbus_header {
    uint8_t kind;
    uint32_t serial, reply_serial;
    dbus_string_view path, interface, member, error_name, sender, signature;
    dbus_reader body;
} dbus_header;

/* 0 while more is wanted, -1 when it cannot be one. */
ptrdiff_t dbus_message_length(const char *bytes, size_t len);
bool dbus_parse(const char *message, size_t len, dbus_header *out);
uint8_t dbus_read_byte(dbus_reader *r);
uint32_t dbus_read_uint32(dbus_reader *r);
dbus_string_view dbus_read_string(dbus_reader *r);
dbus_string_view dbus_read_signature(dbus_reader *r);
/* Where the array ends. */
size_t dbus_read_array(dbus_reader *r, const char *element);
void dbus_align(dbus_reader *r, size_t alignment);
void dbus_skip(dbus_reader *r, const char *kind, size_t kind_len);
bool dbus_is(dbus_string_view s, const char *text);

/* The first unix socket in a bus address list, unescaped: abstract or a path. */
bool dbus_parse_address(const char *list, char *out, size_t cap, size_t *len, bool *abstract);
size_t dbus_auth_line(char *out, size_t cap, uint32_t uid);

/* --- The session bus ---------------------------------------------------------- */

typedef enum bus_failure { BUS_OK, BUS_FAILED, BUS_CANCELLED, BUS_TIMED_OUT, BUS_CLOSED } bus_failure;

typedef struct linux_bus {
    int fd;
    uint32_t serial;
    fx__bytes buffer;
    size_t handed_out;
    char name[128];
} linux_bus;

bool linux_bus_open(linux_bus *bus);
void linux_bus_close(linux_bus *bus);
uint32_t linux_bus_serial(linux_bus *bus);
bool linux_bus_send(linux_bus *bus, dbus_writer *w);
/* The reply to w, sent; cancel is a descriptor whose being readable ends the wait, or -1. */
bus_failure linux_bus_call(linux_bus *bus, dbus_writer *w, int cancel, int timeout_ms, dbus_header *reply);
bus_failure linux_bus_next(linux_bus *bus, int cancel, int timeout_ms, dbus_header *out);
bool linux_bus_has_portal(linux_bus *bus);
/* A call on a bus of its own, written by write with what; whether it was taken. */
bool linux_bus_ask(void (*write)(dbus_writer *w, uint32_t serial, const char *what), const char *what);

/* --- The portal, zenity and kdialog --------------------------------------------- */

#define PORTAL_BUS "org.freedesktop.DBus"
#define PORTAL_BUS_PATH "/org/freedesktop/DBus"
#define PORTAL_SERVICE "org.freedesktop.portal.Desktop"
#define PORTAL_PATH "/org/freedesktop/portal/desktop"
#define PORTAL_FILE_CHOOSER "org.freedesktop.portal.FileChooser"
#define PORTAL_REQUEST "org.freedesktop.portal.Request"
#define PORTAL_PROPERTIES "org.freedesktop.DBus.Properties"
#define PORTAL_FOLDER_VERSION 3u

typedef enum linux_tool { TOOL_NONE, TOOL_ZENITY, TOOL_KDIALOG } linux_tool;

bool portal_request_path(char *out, size_t cap, const char *sender, const char *token);
bool portal_match_rule(char *out, size_t cap, const char *request_path);
void portal_write_open_file(dbus_writer *w, uint32_t serial, const fx__dialog_request *r, const char *parent, const char *token);
void portal_write_open_uri(dbus_writer *w, uint32_t serial, const char *uri);
void portal_write_show_items(dbus_writer *w, uint32_t serial, const char *uri);
/* "*.[pP][nN][gG]", or "*" for any. */
size_t portal_caseless_glob(char *out, size_t cap, const char *extension);
/* The local paths of a Response's uris, appended. */
bool portal_read_response(dbus_reader *body, char ***paths, size_t *count);
/* A file:// URI's path, unescaped; NULL for any other. */
char *portal_path_from_uri(const char *uri, size_t len);
char *portal_file_uri(const char *absolute);
/* The arguments for the tool, NULL-ended, and the strings in them, in one block to free. */
char **portal_tool_args(linux_tool tool, const fx__dialog_request *r);

/* --- The dialog ----------------------------------------------------------------- */

typedef struct linux_dialog linux_dialog;

/* A backend's one open dialog, *slot NULL while there is none: started with
 * what the request says copied, parent the portal's name for the window
 * ("x11:1c00007", "wayland:handle" or ""), wake written to as it ends. */
fx_platform_error linux_dialog_show(linux_dialog **slot, const fx__dialog_request *request, const char *parent, int wake);
/* Once answered: pushed as a FILE_DIALOG, and the slot emptied. */
void linux_dialog_pump(fx_platform_context *ctx, linux_dialog **slot);
/* Its window destroyed: cancelled, so answered with nothing. */
void linux_dialog_window_gone(linux_dialog *d, fx_platform_window window);
/* Cancelled and waited for, as the backend closes. */
void linux_dialog_end(linux_dialog **slot);
/* The backend's chosen_file: what a chosen path holds. */
fx_platform_error linux_chosen_file(void *impl, size_t index, const char *path, fx__bytes *out);
/* What a chosen path holds, read whole. */
fx_platform_error linux_read_file(const char *path, fx__bytes *out);

/* --- Programs ----------------------------------------------------------------- */

typedef enum linux_outcome { RUN_DONE, RUN_NOT_FOUND, RUN_NO_HANDLER, RUN_REFUSED } linux_outcome;

bool linux_on_path(char out[512], const char *program);
/* Run with argv (argv[0] the program's name), waited for a while; xdg-open's
 * exit codes say how it ended. */
linux_outcome linux_run(const char *program, const char *const *argv);
fx_platform_error linux_outcome_error(linux_outcome outcome);

/* --- Keys --------------------------------------------------------------------- */

fx_platform_key linux_key_from_evdev(uint32_t code);
/* What an X keysym types, 0 for nothing: what a key is on this layout. */
uint32_t linux_typed_by_keysym(uint32_t sym);
/* The modifiers of X's and xkb's masks: held, and caps and num lock from locked. */
uint32_t linux_mods(uint32_t held, uint32_t locked);
/* A KEY: code the kernel's, base_sym what the key is on the layout with nothing held. */
void linux_push_key(fx_platform_context *ctx, fx_platform_window id, uint32_t code, uint32_t scancode, uint32_t base_sym, bool down, uint32_t mods);

/* --- xkb ---------------------------------------------------------------------- */

typedef struct linux_xkb linux_xkb;

/* libxkbcommon and the locale's compose table; NULL without the library. */
linux_xkb *linux_xkb_open(void);
void linux_xkb_close(linux_xkb *x);
/* The keymap the compositor sent, in its text format. */
void linux_xkb_set_keymap(linux_xkb *x, const char *source);
void linux_xkb_update_mods(linux_xkb *x, uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group);
/* What a press of the key (the kernel's code) types, composed, into out: its length, 0 while composing. */
size_t linux_xkb_key_text(linux_xkb *x, uint32_t code, char out[64]);
/* The key's keysym at the first level of its layout. */
uint32_t linux_xkb_base_sym(linux_xkb *x, uint32_t code);

/* --- Controllers, settings, drops --------------------------------------------- */

typedef struct linux_gamepads linux_gamepads;

linux_gamepads *linux_gamepads_open(void);
void linux_gamepads_close(linux_gamepads *g);
/* What each pad says now; nodes looked for again once a second of pumps. */
void linux_gamepads_poll(linux_gamepads *g, fx_platform_gamepad pads[FX_PLATFORM_MAX_GAMEPADS]);

/* The desktop's settings, as a backend's calls answer them. */
fx_platform_scroll_lines linux_scroll_lines(void *impl);
uint32_t linux_double_click_time(void *impl);
uint32_t linux_caret_blink_time(void *impl);

/* A text/uri-list dropped on a window, pushed as a DROP of its local paths:
 * how many, none pushed when there are none. */
size_t linux_push_drop(fx_platform_context *ctx, fx_platform_window id, const char *text, size_t len, double x, double y);

#endif
