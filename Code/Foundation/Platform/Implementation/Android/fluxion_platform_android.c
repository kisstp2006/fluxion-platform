/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The activity: its callbacks, on the system's thread, become a byte on a
 * pipe the program's thread reads as it pumps, and those that hand something
 * over wait until it was taken. fx_platform_android_main runs on a thread of
 * its own, and the activity finishes when it returns. The looper the program's
 * thread waits on hears the pipe and the input queue. */
#include "fluxion_platform_android_internal.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <unistd.h>

enum { IDENT_CMD = 1, IDENT_INPUT };

android_glue fx__android = {.cmd = {-1, -1}, .ack = {-1, -1}};

ANativeActivity *android_activity(void) {
    return atomic_load(&fx__android.destroyed) ? NULL : fx__android.activity;
}

void android_write_cmd(uint8_t cmd) {
    while (write(fx__android.cmd[1], &cmd, 1) < 0 && errno == EINTR) {}
}

/* For a callback that hands something over: until the program's thread took it, or has ended. */
static void write_and_wait(uint8_t cmd) {
    android_write_cmd(cmd);
    if (!atomic_load(&fx__android.running)) return;
    uint8_t byte;
    while (read(fx__android.ack[0], &byte, 1) < 0 && errno == EINTR) {}
}

static void ack(void) {
    uint8_t byte = 0;
    while (write(fx__android.ack[1], &byte, 1) < 0 && errno == EINTR) {}
}

/* --- The system's thread ------------------------------------------------------------- */

static void on_start(ANativeActivity *a) { (void)a, android_write_cmd(CMD_START); }
static void on_resume(ANativeActivity *a) { (void)a, android_write_cmd(CMD_RESUME); }
static void on_pause(ANativeActivity *a) { (void)a, android_write_cmd(CMD_PAUSE); }
static void on_stop(ANativeActivity *a) { (void)a, android_write_cmd(CMD_STOP); }
static void on_destroy(ANativeActivity *a) { (void)a, write_and_wait(CMD_DESTROY); }
static void on_low_memory(ANativeActivity *a) { (void)a, android_write_cmd(CMD_LOW_MEMORY); }
static void on_configuration(ANativeActivity *a) { (void)a, android_write_cmd(CMD_CONFIG_CHANGED); }
static void on_focus(ANativeActivity *a, int focused) { (void)a, android_write_cmd(focused ? CMD_FOCUS_GAINED : CMD_FOCUS_LOST); }
static void on_window_resized(ANativeActivity *a, ANativeWindow *w) { (void)a, (void)w, android_write_cmd(CMD_WINDOW_RESIZED); }
static void on_window_redraw(ANativeActivity *a, ANativeWindow *w) { (void)a, (void)w, write_and_wait(CMD_WINDOW_REDRAW); }
static void on_window_destroyed(ANativeActivity *a, ANativeWindow *w) { (void)a, (void)w, write_and_wait(CMD_WINDOW_DESTROYED); }
static void on_input_destroyed(ANativeActivity *a, AInputQueue *q) { (void)a, (void)q, write_and_wait(CMD_INPUT_DESTROYED); }

static void on_window_created(ANativeActivity *a, ANativeWindow *window) {
    (void)a;
    fx__android.pending_window = window;
    write_and_wait(CMD_WINDOW_CREATED);
}

static void on_input_created(ANativeActivity *a, AInputQueue *queue) {
    (void)a;
    fx__android.pending_input = queue;
    write_and_wait(CMD_INPUT_CREATED);
}

static void *on_save(ANativeActivity *a, size_t *size) {
    (void)a;
    *size = 0;
    return NULL;
}

static void insets_changed(JNIEnv *env, jclass cls, jint left, jint top, jint right, jint bottom) {
    (void)env, (void)cls;
#define EDGE(v) ((uint64_t)FX_MIN(FX_MAX(v, 0), 0xFFFF))
    uint64_t packed = EDGE(left) | EDGE(top) << 16 | EDGE(right) << 32 | EDGE(bottom) << 48;
#undef EDGE
    if (atomic_exchange(&fx__android.insets, packed) != packed) android_write_cmd(CMD_INSETS);
}

static void *program(void *unused) {
    (void)unused;
    JavaVM *vm = fx__android.activity->vm;
    JNIEnv *env = NULL;
    bool attached = (*vm)->AttachCurrentThread(vm, &env, NULL) == JNI_OK;
    fx_platform_android_main();
    ANativeActivity *activity = android_activity();
    if (activity) ANativeActivity_finish(activity);
    if (attached) (*vm)->DetachCurrentThread(vm);
    atomic_store(&fx__android.running, false);
    ack(); /* a callback waiting on a thread that will not answer again */
    return NULL;
}

JNIEXPORT void ANativeActivity_onCreate(ANativeActivity *activity, void *saved, size_t saved_size) {
    (void)saved, (void)saved_size;
    static const ANativeActivityCallbacks callbacks = {
        .onStart = on_start,
        .onResume = on_resume,
        .onSaveInstanceState = on_save,
        .onPause = on_pause,
        .onStop = on_stop,
        .onDestroy = on_destroy,
        .onWindowFocusChanged = on_focus,
        .onNativeWindowCreated = on_window_created,
        .onNativeWindowResized = on_window_resized,
        .onNativeWindowRedrawNeeded = on_window_redraw,
        .onNativeWindowDestroyed = on_window_destroyed,
        .onInputQueueCreated = on_input_created,
        .onInputQueueDestroyed = on_input_destroyed,
        .onConfigurationChanged = on_configuration,
        .onLowMemory = on_low_memory,
    };
    *activity->callbacks = callbacks;
    fx__android.activity = activity;
    atomic_store(&fx__android.destroyed, false);
    if (pipe2(fx__android.cmd, O_CLOEXEC) || pipe2(fx__android.ack, O_CLOEXEC)) return;
    fcntl(fx__android.cmd[0], F_SETFL, O_NONBLOCK);
    /* What FluxionActivity calls; a plain NativeActivity has none of them, which is no harm. */
    static const JNINativeMethod natives[] = {
        {"answered", "(I[Ljava/lang/String;[Ljava/lang/String;)V", (void *)android_answered},
        {"insetsChanged", "(IIII)V", (void *)insets_changed},
        {"textBarEdited", "(Ljava/lang/String;II)V", (void *)android_text_edited},
        {"textBarDone", "(Z)V", (void *)android_text_finished},
    };
    JNIEnv *env = activity->env;
    jclass cls = (*env)->GetObjectClass(env, activity->clazz);
    if (cls) (*env)->RegisterNatives(env, cls, natives, (jint)FX_COUNT(natives));
    android_threw(env);
    atomic_store(&fx__android.running, true);
    pthread_t thread;
    if (pthread_create(&thread, NULL, program, NULL)) atomic_store(&fx__android.running, false);
    else pthread_detach(thread);
}

/* --- The program's thread ------------------------------------------------------------- */

void android_push_window(android_impl *self, fx_platform_event_kind kind) {
    fx__push(self->ctx, &(fx_platform_event){.kind = kind, .window = self->has_window ? self->win.id : 0});
}

static void push_state(android_impl *self, fx_platform_event_kind kind, bool value) {
    fx_platform_event e = {.kind = kind, .window = self->has_window ? self->win.id : 0};
    e.state.value = value;
    fx__push(self->ctx, &e);
}

static void command(android_impl *self, uint8_t cmd) {
    switch (cmd) {
    case CMD_WINDOW_CREATED:
        fx__android.window = fx__android.pending_window, fx__android.pending_window = NULL;
        if (fx__android.window) android_surface_created(self);
        ack();
        break;
    case CMD_WINDOW_DESTROYED:
        android_surface_lost(self);
        fx__android.window = NULL;
        ack();
        break;
    case CMD_WINDOW_RESIZED: android_surface_resized(self, false); break;
    case CMD_WINDOW_REDRAW:
        android_surface_resized(self, true);
        ack();
        break;
    case CMD_INPUT_CREATED:
        fx__android.input = fx__android.pending_input, fx__android.pending_input = NULL;
        if (fx__android.input) AInputQueue_attachLooper(fx__android.input, self->looper, IDENT_INPUT, NULL, NULL);
        ack();
        break;
    case CMD_INPUT_DESTROYED:
        if (fx__android.input) AInputQueue_detachLooper(fx__android.input);
        fx__android.input = NULL;
        ack();
        break;
    case CMD_FOCUS_GAINED:
    case CMD_FOCUS_LOST:
        self->focused = cmd == CMD_FOCUS_GAINED;
        push_state(self, FX_PLATFORM_EVENT_FOCUS, self->focused);
        break;
    case CMD_START:
    case CMD_RESUME: fx__push(self->ctx, &(fx_platform_event){.kind = FX_PLATFORM_EVENT_RESUMED}); break;
    case CMD_PAUSE:
    case CMD_STOP: fx__push(self->ctx, &(fx_platform_event){.kind = FX_PLATFORM_EVENT_SUSPENDED}); break;
    case CMD_LOW_MEMORY: fx__push(self->ctx, &(fx_platform_event){.kind = FX_PLATFORM_EVENT_LOW_MEMORY}); break;
    case CMD_CONFIG_CHANGED: android_config_changed(self); break;
    case CMD_DIALOG_ANSWERED: android_take_answer(self); break;
    case CMD_TEXT_EDITED: android_take_change(self); break;
    case CMD_TEXT_DONE: {
        uint8_t done = atomic_exchange(&fx__android.text_done, 0);
        fx_platform_event e = {.kind = FX_PLATFORM_EVENT_TEXT_DONE, .window = self->has_window ? self->win.id : 0};
        e.text_done.submitted = done == 2;
        if (done) fx__push(self->ctx, &e);
        break;
    }
    case CMD_INSETS: {
        fx_platform_event e = {.kind = FX_PLATFORM_EVENT_SAFE_AREA, .window = self->has_window ? self->win.id : 0};
        e.insets = fx__android_safe_area(self, NULL);
        fx__push(self->ctx, &e);
        break;
    }
    case CMD_DESTROY:
        android_push_window(self, FX_PLATFORM_EVENT_CLOSE);
        atomic_store(&fx__android.destroyed, true);
        ack();
        break;
    }
}

static fx_platform_error android_pump(void *impl) {
    android_impl *self = impl;
    uint8_t cmds[64];
    for (ssize_t n; (n = read(fx__android.cmd[0], cmds, sizeof cmds)) > 0;)
        for (ssize_t i = 0; i < n; i++) command(self, cmds[i]);
    if (fx__android.input) android_drain_input(self, fx__android.input);
    return FX_PLATFORM_OK;
}

static void android_wait(void *impl, int32_t timeout_ms) {
    (void)impl;
    ALooper_pollOnce(timeout_ms, NULL, NULL, NULL);
}

static void android_post(void *impl) {
    ALooper_wake(((android_impl *)impl)->looper);
}

static fx_platform_error android_open(fx_platform_context *ctx, void **out) {
    if (!android_activity() || fx__android.cmd[0] < 0) return FX_PLATFORM_NO_DISPLAY;
    android_impl *self = calloc(1, sizeof *self);
    if (!self) return FX_PLATFORM_OUT_OF_MEMORY;
    self->ctx = ctx;
    self->looper = ALooper_prepare(ALOOPER_PREPARE_ALLOW_NON_CALLBACKS);
    ALooper_acquire(self->looper);
    ALooper_addFd(self->looper, fx__android.cmd[0], IDENT_CMD, ALOOPER_EVENT_INPUT, NULL, NULL);
    if (fx__android.input) AInputQueue_attachLooper(fx__android.input, self->looper, IDENT_INPUT, NULL, NULL);
    self->density = android_read_density();
    self->taps.button = -1;
    *out = self;
    return FX_PLATFORM_OK;
}

static void android_close(void *impl) {
    android_impl *self = impl;
    if (self->has_window) fx__android_destroy_window(self, &self->win);
    android_text_close(self);
    android_clipboard_close(self, android_env());
    android_dialog_close(self);
    fx__egl_close(&self->egl);
    if (fx__android.input) AInputQueue_detachLooper(fx__android.input);
    ALooper_removeFd(self->looper, fx__android.cmd[0]);
    ALooper_release(self->looper);
    free(self);
}

#define ANDROID_ENTRY(ret, name, ...) .name = fx__android_##name,
const fx__backend fx__android_backend = {
    .backend = FX_PLATFORM_BACKEND_ANDROID,
    .open = android_open,
    .close = android_close,
    .pump = android_pump,
    .wait = android_wait,
    .post = android_post,
    ANDROID_CALLS(ANDROID_ENTRY)
    .framebuffer_size = fx__android_size,
};
