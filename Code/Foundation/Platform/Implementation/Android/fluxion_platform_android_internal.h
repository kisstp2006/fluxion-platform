/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Android: a NativeActivity whose callbacks, on the system's thread, are
 * written to a pipe the program's thread reads as it pumps; one window, the
 * activity's; and FluxionActivity.java for what only Java can do. The files:
 *   fluxion_platform_android.c            the activity, its commands, the pump, the backend
 *   fluxion_platform_android_jni.c        the Java classes and methods used, found once; strings both ways
 *   fluxion_platform_android_window.c     the window: its size, density, the screen, insets
 *   fluxion_platform_android_egl.c        OpenGL through EGL, its context kept across a lost surface; Vulkan
 *   fluxion_platform_android_input.c      keys, and touches as fingers and a mouse
 *   fluxion_platform_android_gamepad.c    controllers
 *   fluxion_platform_android_text.c       the soft keyboard and the text bar
 *   fluxion_platform_android_clipboard.c  the ClipboardManager
 *   fluxion_platform_android_dialog.c     the document picker, and reading what it chose
 *   fluxion_platform_android_places.c     folders, fonts, links and the package's assets
 *   FluxionActivity.java                  the Java half */
#ifndef FLUXION_PLATFORM_ANDROID_INTERNAL_H
#define FLUXION_PLATFORM_ANDROID_INTERNAL_H

#include "../Posix/fluxion_platform_posix_internal.h"

#include <android/native_activity.h>
#include <jni.h>

/* What the system's thread tells the program's, a byte each. */
enum {
    CMD_START, CMD_RESUME, CMD_PAUSE, CMD_STOP, CMD_DESTROY, CMD_WINDOW_CREATED, CMD_WINDOW_RESIZED, CMD_WINDOW_REDRAW, CMD_WINDOW_DESTROYED,
    CMD_INPUT_CREATED, CMD_INPUT_DESTROYED, CMD_FOCUS_GAINED, CMD_FOCUS_LOST, CMD_LOW_MEMORY, CMD_CONFIG_CHANGED, CMD_DIALOG_ANSWERED,
    CMD_INSETS, CMD_TEXT_EDITED, CMD_TEXT_DONE,
};

/* What Java said, made C on its thread and taken by the next pump. */
typedef struct android_answer {
    int32_t id;
    size_t count;
    char **names, **uris;
} android_answer;

typedef struct android_change {
    fx__bytes text;
    size_t start, end; /* byte offsets */
} android_change;

/* Between the system's thread and the program's. The window and the input
 * queue are the program thread's, handed over through pending_* and the
 * pipe, which orders them; what Java's natives leave is swapped atomically. */
typedef struct android_glue {
    ANativeActivity *activity;
    int cmd[2], ack[2];
    ANativeWindow *pending_window, *window;
    AInputQueue *pending_input, *input;
    _Atomic(android_answer *) answer;
    _Atomic(android_change *) change;
    _Atomic uint64_t insets; /* 16 bits an edge */
    _Atomic uint8_t text_done; /* 1 dismissed, 2 submitted */
    atomic_bool running, destroyed;
} android_glue;

extern android_glue fx__android;

void android_write_cmd(uint8_t cmd);
/* The activity, while it lives. */
ANativeActivity *android_activity(void);

/* --- Java --------------------------------------------------------------------- */

#define ANDROID_CLASSES(X)                                                                                                             \
    X(key_event, "android/view/KeyEvent") X(string, "java/lang/String") X(object, "java/lang/Object")                                   \
    X(clipboard_manager, "android/content/ClipboardManager") X(clip_data, "android/content/ClipData")                                   \
    X(clip_item, "android/content/ClipData$Item") X(clip_description, "android/content/ClipDescription") X(uri, "android/net/Uri")      \
    X(intent, "android/content/Intent")

/* X(class, field, name, signature) for a method, S(...) for a static one; activity is FluxionActivity's. */
#define ANDROID_METHODS(X, S)                                                                                                          \
    X(activity, open_documents, "openDocuments", "(IZZ[Ljava/lang/String;)V")                                                          \
    X(activity, open_chosen, "openChosen", "(Ljava/lang/String;)I")                                                                    \
    X(activity, show_text_bar, "showTextBar", "(Ljava/lang/String;IIZZILjava/lang/String;)V")                                           \
    X(activity, hide_text_bar, "hideTextBar", "()V")                                                                                   \
    X(activity, set_text_bar_look, "setTextBarLook", "(ZIIIFFFFIIFIIFFFFI[B)V")                                                         \
    X(activity, get_system_service, "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;")                                     \
    X(activity, start_activity, "startActivity", "(Landroid/content/Intent;)V")                                                       \
    X(key_event, key_event_new, "<init>", "(JJIIII)V")                                                                                 \
    X(key_event, get_unicode_char, "getUnicodeChar", "(I)I")                                                                           \
    X(clipboard_manager, set_primary_clip, "setPrimaryClip", "(Landroid/content/ClipData;)V")                                         \
    X(clipboard_manager, get_primary_clip, "getPrimaryClip", "()Landroid/content/ClipData;")                                          \
    X(clipboard_manager, has_primary_clip, "hasPrimaryClip", "()Z")                                                                    \
    X(clipboard_manager, get_description, "getPrimaryClipDescription", "()Landroid/content/ClipDescription;")                         \
    S(clip_data, new_plain_text, "newPlainText", "(Ljava/lang/CharSequence;Ljava/lang/CharSequence;)Landroid/content/ClipData;")      \
    X(clip_data, item_count, "getItemCount", "()I")                                                                                    \
    X(clip_data, item_at, "getItemAt", "(I)Landroid/content/ClipData$Item;")                                                           \
    X(clip_item, coerce_to_text, "coerceToText", "(Landroid/content/Context;)Ljava/lang/CharSequence;")                               \
    X(clip_description, has_mime_type, "hasMimeType", "(Ljava/lang/String;)Z")                                                        \
    X(object, to_string, "toString", "()Ljava/lang/String;")                                                                           \
    S(uri, parse, "parse", "(Ljava/lang/String;)Landroid/net/Uri;")                                                                    \
    X(intent, intent_new, "<init>", "(Ljava/lang/String;Landroid/net/Uri;)V")                                                          \
    X(intent, add_flags, "addFlags", "(I)Landroid/content/Intent;")

#define ANDROID_CLASS_FIELD(field, name) jclass field;
#define ANDROID_METHOD_FIELD(cls, field, name, signature) jmethodID field;
/* Global references, found once; a NULL one is not there, and what needs it cannot be done. */
typedef struct android_java {
    jclass activity;
    ANDROID_CLASSES(ANDROID_CLASS_FIELD)
    ANDROID_METHODS(ANDROID_METHOD_FIELD, ANDROID_METHOD_FIELD)
} android_java;

/* This thread's JNIEnv, attached if it was not: leave it with what attached says. */
JNIEnv *android_env_enter(bool *attached);
void android_env_leave(bool attached);
/* The program thread's, attached as it started: NULL elsewhere. */
JNIEnv *android_env(void);
const android_java *android_java_of(JNIEnv *env);
/* Whether the last call threw, the exception cleared. */
bool android_threw(JNIEnv *env);
/* A local frame for a call's references: false when none could be had. */
bool android_frame(JNIEnv *env);
void android_frame_end(JNIEnv *env);
/* UTF-8 as a Java string, NULL when it cannot be; and a Java string onto out. */
jstring android_string(JNIEnv *env, const char *text, size_t len);
bool android_utf8(JNIEnv *env, jstring string, fx__bytes *out);
/* A String[]'s strings, each its own allocation; NULL with *count 0 when it fails. */
char **android_strings(JNIEnv *env, jobjectArray array, size_t *count);
void android_strings_free(char **strings, size_t count);

/* --- The backend ---------------------------------------------------------------- */

#define ANDROID_MAX_FINGERS 16

typedef struct android_finger {
    int32_t id;
    double x, y;
    float pressure;
} android_finger;

typedef struct android_window {
    fx_platform_window id;
    uint32_t width, height;
    bool wants_gl, text_input;
    fx_platform_gl_config gl;
    fx__egl_context *context;
} android_window;

typedef struct android_impl {
    fx_platform_context *ctx;
    ALooper *looper;
    android_window win;
    bool has_window, focused;
    float density;

    fx__egl egl;
    void *egl_config;
    int32_t visual;

    android_finger fingers[ANDROID_MAX_FINGERS];
    size_t finger_count;
    android_finger mouse;
    bool has_mouse;
    fx__clicks taps;

    fx_platform_gamepad pads[FX_PLATFORM_MAX_GAMEPADS];
    int32_t pad_devices[FX_PLATFORM_MAX_GAMEPADS];

    jobject clipboard; /* the ClipboardManager, global */

    fx_platform_dialog dialog; /* the one asked, 0 for none */
    fx_platform_window dialog_window;
    char **chosen; /* its answer's content URIs */
    size_t chosen_len;

    bool bar_field;       /* the bar edits the program's field; else what it types is keys */
    uint64_t look_given;  /* the look last given the bar, hashed; 0 none */
    fx__bytes bar_text, edited;
} android_impl;

/* What the commands, input and the backend's parts call. */
void android_push_window(android_impl *self, fx_platform_event_kind kind);
float android_read_density(void);
void android_surface_created(android_impl *self);
void android_surface_resized(android_impl *self, bool redraw);
void android_surface_lost(android_impl *self);
void android_config_changed(android_impl *self);
fx_platform_error android_gl_attach(android_impl *self);
void android_gl_lose_surface(android_impl *self);
void android_gl_destroy(android_impl *self);
void android_drain_input(android_impl *self, AInputQueue *queue);
bool android_pad_event(android_impl *self, const AInputEvent *event);
uint32_t android_unicode_char(int32_t action, int32_t code, int32_t meta);
void android_take_change(android_impl *self);
void android_take_answer(android_impl *self);
void android_text_close(android_impl *self);
void android_clipboard_close(android_impl *self, JNIEnv *env);
void android_dialog_close(android_impl *self);

/* Java's natives, registered as the activity starts. */
void android_answered(JNIEnv *env, jclass cls, jint id, jobjectArray names, jobjectArray uris);
void android_text_edited(JNIEnv *env, jclass cls, jstring text, jint start, jint end);
void android_text_finished(JNIEnv *env, jclass cls, jboolean submitted);

#define ANDROID_CALLS(X)                                                                                                                   \
    X(fx_platform_error, create_window, void *impl, fx_platform_window id, const fx__window_desc *desc, void **out)                        \
    X(void, destroy_window, void *impl, void *native)                                                                                      \
    X(void, size, void *impl, void *native, uint32_t out[2])                                                                               \
    X(void, content_scale, void *impl, void *native, float out[2])                                                                         \
    X(bool, get_state, void *impl, void *native, fx__window_state which)                                                                   \
    X(fx_platform_insets, safe_area, void *impl, void *native)                                                                             \
    X(uint32_t, double_click_time, void *impl)                                                                                             \
    X(uint32_t, caret_blink_time, void *impl)                                                                                              \
    X(fx_platform_error, monitors, void *impl, fx__monitor_list *out)                                                                      \
    X(ptrdiff_t, window_monitor, void *impl, void *native, const fx_platform_monitor *list, size_t count)                                  \
    X(fx_platform_error, set_fullscreen, void *impl, void *native, const fx_platform_fullscreen *wanted, const fx_platform_monitor *target) \
    X(uintptr_t, native_handle, void *impl, void *native)                                                                                  \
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
    X(fx_platform_error, set_text_input_area, void *impl, void *native, int32_t x, int32_t y, uint32_t width, uint32_t height)            \
    X(fx_platform_error, set_text_input_field, void *impl, void *native, const fx_platform_text_field *field)                             \
    X(fx_platform_error, set_clipboard_text, void *impl, const char *text, size_t len)                                                     \
    X(fx_platform_error, clipboard_text, void *impl, fx__bytes *out)                                                                       \
    X(bool, has_clipboard_text, void *impl)                                                                                                \
    X(fx_platform_error, show_dialog, void *impl, const fx__dialog_request *request)                                                       \
    X(fx_platform_error, chosen_file, void *impl, size_t index, const char *path, fx__bytes *out)

#define ANDROID_DECLARE(ret, name, ...) ret fx__android_##name(__VA_ARGS__);
ANDROID_CALLS(ANDROID_DECLARE)
#undef ANDROID_DECLARE

#endif
