/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The clipboard: the system's ClipboardManager, asked for once. Text set is
 * a plain-text clip; text read is the first item of whatever clip holds
 * text, as the item would paste. */
#include "fluxion_platform_android_internal.h"

/* The manager and the classes it needs, or NULL. */
static jobject manager(android_impl *self, JNIEnv *env, const android_java **out) {
    const android_java *j = android_java_of(env);
    if (!j || !j->get_system_service || !j->set_primary_clip || !j->get_primary_clip || !j->has_primary_clip || !j->get_description ||
        !j->new_plain_text || !j->item_count || !j->item_at || !j->coerce_to_text || !j->has_mime_type || !j->to_string)
        return NULL;
    *out = j;
    if (self->clipboard) return self->clipboard;
    jstring name = (*env)->NewStringUTF(env, "clipboard");
    jobject local = name ? (*env)->CallObjectMethod(env, android_activity()->clazz, j->get_system_service, name) : NULL;
    if (!android_threw(env) && local) self->clipboard = (*env)->NewGlobalRef(env, local);
    if (local) (*env)->DeleteLocalRef(env, local);
    if (name) (*env)->DeleteLocalRef(env, name);
    return self->clipboard;
}

void android_clipboard_close(android_impl *self, JNIEnv *env) {
    if (self->clipboard && env) (*env)->DeleteGlobalRef(env, self->clipboard);
    self->clipboard = NULL;
}

fx_platform_error fx__android_set_clipboard_text(void *impl, const char *text, size_t len) {
    JNIEnv *env = android_env();
    const android_java *j;
    jobject m = env ? manager(impl, env, &j) : NULL;
    if (!m || !android_frame(env)) return FX_PLATFORM_UNAVAILABLE;
    jstring s = android_string(env, text, len);
    jobject clip = s ? (*env)->CallStaticObjectMethod(env, j->clip_data, j->new_plain_text, NULL, s) : NULL;
    if (!android_threw(env) && clip) (*env)->CallVoidMethod(env, m, j->set_primary_clip, clip);
    bool done = clip && !android_threw(env);
    android_frame_end(env);
    return done ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}

/* In a frame already: whether the clip there is text. */
static bool holds_text(JNIEnv *env, const android_java *j, jobject m) {
    if (!(*env)->CallBooleanMethod(env, m, j->has_primary_clip) || android_threw(env)) return false;
    jobject description = (*env)->CallObjectMethod(env, m, j->get_description);
    jstring pattern = !android_threw(env) && description ? (*env)->NewStringUTF(env, "text/*") : NULL;
    return pattern && (*env)->CallBooleanMethod(env, description, j->has_mime_type, pattern) && !android_threw(env);
}

bool fx__android_has_clipboard_text(void *impl) {
    JNIEnv *env = android_env();
    const android_java *j;
    jobject m = env ? manager(impl, env, &j) : NULL;
    if (!m || !android_frame(env)) return false;
    bool has = holds_text(env, j, m);
    android_frame_end(env);
    return has;
}

fx_platform_error fx__android_clipboard_text(void *impl, fx__bytes *out) {
    JNIEnv *env = android_env();
    const android_java *j;
    jobject m = env ? manager(impl, env, &j) : NULL;
    if (!m || !android_frame(env)) return FX_PLATFORM_UNAVAILABLE;
    fx_platform_error err = FX_PLATFORM_OK;
    jobject clip = holds_text(env, j, m) ? (*env)->CallObjectMethod(env, m, j->get_primary_clip) : NULL;
    jobject item = !android_threw(env) && clip && (*env)->CallIntMethod(env, clip, j->item_count) > 0 && !android_threw(env)
                       ? (*env)->CallObjectMethod(env, clip, j->item_at, (jint)0) : NULL;
    jobject sequence = !android_threw(env) && item ? (*env)->CallObjectMethod(env, item, j->coerce_to_text, android_activity()->clazz) : NULL;
    jstring string = !android_threw(env) && sequence ? (*env)->CallObjectMethod(env, sequence, j->to_string) : NULL;
    if (!android_threw(env) && string && !android_utf8(env, string, out)) err = FX_PLATFORM_OUT_OF_MEMORY;
    android_frame_end(env);
    return err;
}
