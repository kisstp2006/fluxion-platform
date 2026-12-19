/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The open dialog: the system's document picker, which FluxionActivity
 * starts and hears back from. What it chose has names to show and content
 * URIs, not paths: the names are the answer's paths, and a chosen file is
 * read through a descriptor the activity opens for its URI. */
#include "fluxion_platform_android_internal.h"

#include <errno.h>
#include <unistd.h>

fx_platform_error fx__android_show_dialog(void *impl, const fx__dialog_request *request) {
    android_impl *self = impl;
    JNIEnv *env = android_env();
    const android_java *j = android_java_of(env);
    if (self->dialog || !j || !j->open_documents || !j->string || !android_frame(env)) return FX_PLATFORM_UNAVAILABLE;
    size_t count = 0;
    for (size_t f = 0; f < request->filter_count; f++) count += request->filters[f].count;
    jobjectArray extensions = (*env)->NewObjectArray(env, (jsize)count, j->string, NULL);
    for (size_t f = 0, at = 0; extensions && f < request->filter_count; f++) {
        for (size_t e = 0; e < request->filters[f].count; e++, at++) {
            jstring s = (*env)->NewStringUTF(env, fx__bare_extension(request->filters[f].extensions[e]));
            if (s) (*env)->SetObjectArrayElement(env, extensions, (jsize)at, s), (*env)->DeleteLocalRef(env, s);
        }
    }
    if (extensions && !android_threw(env))
        (*env)->CallVoidMethod(env, android_activity()->clazz, j->open_documents, (jint)request->id, (jboolean)request->folder,
                               (jboolean)request->multiple, extensions);
    bool asked = extensions && !android_threw(env);
    android_frame_end(env);
    if (!asked) return FX_PLATFORM_UNAVAILABLE;
    self->dialog = request->id, self->dialog_window = request->window;
    return FX_PLATFORM_OK;
}

static void answer_free(android_answer *a) {
    if (!a) return;
    android_strings_free(a->names, a->count);
    android_strings_free(a->uris, a->count);
    free(a);
}

/* On Java's thread: an answer that cannot be read is no answer, which is cancelled. */
void android_answered(JNIEnv *env, jclass cls, jint id, jobjectArray names, jobjectArray uris) {
    (void)cls;
    android_answer *a = calloc(1, sizeof *a);
    if (!a) return;
    size_t uri_count = 0;
    a->id = id;
    a->names = android_strings(env, names, &a->count);
    a->uris = android_strings(env, uris, &uri_count);
    if (!a->names || !a->uris || uri_count != a->count) {
        android_strings_free(a->names, a->count), android_strings_free(a->uris, uri_count);
        a->names = a->uris = NULL, a->count = 0;
    }
    answer_free(atomic_exchange(&fx__android.answer, a));
    android_write_cmd(CMD_DIALOG_ANSWERED);
}

void android_take_answer(android_impl *self) {
    android_answer *a = atomic_exchange(&fx__android.answer, NULL);
    if (!a || !self->dialog || (fx_platform_dialog)a->id != self->dialog) {
        answer_free(a);
        return;
    }
    fx_platform_event e = {.kind = FX_PLATFORM_EVENT_FILE_DIALOG, .window = self->dialog_window};
    const char **paths = a->count ? fx__arena_alloc(self->ctx, a->count * sizeof *paths) : NULL;
    for (size_t i = 0; paths && i < a->count; i++) paths[i] = fx__arena_strdup(self->ctx, a->names[i], strlen(a->names[i]));
    e.paths.paths = paths, e.paths.count = paths ? a->count : 0, e.paths.dialog = self->dialog;
    android_strings_free(self->chosen, self->chosen_len);
    self->chosen = a->uris, self->chosen_len = a->count, a->uris = NULL;
    self->dialog = 0;
    fx__push(self->ctx, &e);
    answer_free(a);
}

void android_dialog_close(android_impl *self) {
    answer_free(atomic_exchange(&fx__android.answer, NULL));
    android_strings_free(self->chosen, self->chosen_len);
}

fx_platform_error fx__android_chosen_file(void *impl, size_t index, const char *path, fx__bytes *out) {
    (void)path;
    android_impl *self = impl;
    JNIEnv *env = android_env();
    const android_java *j = android_java_of(env);
    if (index >= self->chosen_len || !j || !j->open_chosen || !android_frame(env)) return FX_PLATFORM_UNAVAILABLE;
    jstring uri = android_string(env, self->chosen[index], strlen(self->chosen[index]));
    jint fd = uri ? (*env)->CallIntMethod(env, android_activity()->clazz, j->open_chosen, uri) : -1;
    if (android_threw(env)) fd = -1;
    android_frame_end(env);
    if (fd < 0) return FX_PLATFORM_UNAVAILABLE;
    fx_platform_error err = FX_PLATFORM_OK;
    for (ssize_t n;;) {
        if (!fx__bytes_reserve(out, 65536)) {
            err = FX_PLATFORM_OUT_OF_MEMORY;
            break;
        }
        if ((n = read(fd, out->items + out->len, out->cap - out->len)) > 0) out->len += (size_t)n;
        else if (n == 0) break;
        else if (errno != EINTR) {
            err = FX_PLATFORM_UNAVAILABLE;
            break;
        }
    }
    close(fd);
    return err;
}
