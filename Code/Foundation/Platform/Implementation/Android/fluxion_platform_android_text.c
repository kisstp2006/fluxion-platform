/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Text. What a key types is what KeyEvent's character map says. A soft
 * keyboard types into FluxionActivity's text bar, a field over the keyboard:
 * while the program edits a field of its own the bar shows that field, and
 * each change comes back as the field's new text; otherwise what the bar
 * gains and loses is pushed as keys and characters. Without the bar the
 * activity's own soft input shows, and types keys. */
#include "fluxion_platform_android_internal.h"

#include <stdio.h>

/* KeyEvent(0, 0, action, code, 0, meta).getUnicodeChar(meta); 0 for none. */
uint32_t android_unicode_char(int32_t action, int32_t code, int32_t meta) {
    JNIEnv *env = android_env();
    const android_java *j = android_java_of(env);
    if (!j || !j->key_event_new || !j->get_unicode_char) return 0;
    jobject event = (*env)->NewObject(env, j->key_event, j->key_event_new, (jlong)0, (jlong)0, (jint)action, (jint)code, (jint)0, (jint)meta);
    if (android_threw(env) || !event) return 0;
    jint c = (*env)->CallIntMethod(env, event, j->get_unicode_char, (jint)meta);
    (*env)->DeleteLocalRef(env, event);
    return android_threw(env) || c <= 0 || c > 0x10FFFF ? 0 : (uint32_t)c;
}

/* The bar, where FluxionActivity has one. */
static const android_java *bar(JNIEnv *env) {
    const android_java *j = android_java_of(env);
    return j && j->show_text_bar && j->hide_text_bar && j->set_text_bar_look ? j : NULL;
}

/* UTF-16 units before a byte offset, taken back to the start of its character. */
static jint units_before(const char *text, size_t len, size_t at) {
    at = FX_MIN(at, len);
    while (at > 0 && at < len && (text[at] & 0xC0) == 0x80) at--;
    ptrdiff_t n = fx__utf8_to_utf16(text, at, NULL, 0, false, false);
    return (jint)FX_MIN(FX_MAX(n, 0), INT32_MAX);
}

static uint64_t look_key(const fx_platform_text_look *look) {
    if (!look) return 1;
    uint64_t h = 0xcbf29ce484222325u;
    const uint8_t *bytes = (const uint8_t *)look;
    for (size_t i = 0; i < offsetof(fx_platform_text_look, font_size) + sizeof look->font_size; i++) h = (h ^ bytes[i]) * 0x100000001b3u;
    for (const char *p = look->font ? look->font : ""; *p; p++) h = (h ^ (uint8_t)*p) * 0x100000001b3u;
    return h | 2; /* never the none-given key */
}

/* A font file's bytes as a byte[], or NULL. */
static jbyteArray font_bytes(JNIEnv *env, const char *path) {
    FILE *f = path ? fopen(path, "rb") : NULL;
    fx__bytes bytes = {0};
    char chunk[16384];
    for (size_t n; f && (n = fread(chunk, 1, sizeof chunk, f)) > 0;)
        if (!fx__bytes_append(&bytes, chunk, n)) break;
    if (f) fclose(f);
    jbyteArray array = bytes.len && bytes.len <= INT32_MAX ? (*env)->NewByteArray(env, (jsize)bytes.len) : NULL;
    if (array) (*env)->SetByteArrayRegion(env, array, 0, (jsize)bytes.len, (const jbyte *)bytes.items);
    free(bytes.items);
    return android_threw(env) ? NULL : array;
}

static void give_look(JNIEnv *env, const android_java *j, const fx_platform_text_look *given) {
    fx_platform_text_look look = given ? *given : (fx_platform_text_look){0};
    const fx_platform_text_box *f = &look.field, *b = &look.button;
    (*env)->CallVoidMethod(env, android_activity()->clazz, j->set_text_bar_look, (jboolean)(given != NULL), (jint)look.bar, (jint)f->background,
                           (jint)f->border, f->border_width, f->corner_radius, f->padding_x, f->padding_y, (jint)f->text, (jint)look.hint_color,
                           look.font_size, (jint)b->background, (jint)b->border, b->border_width, b->corner_radius, b->padding_x, b->padding_y,
                           (jint)b->text, given ? font_bytes(env, look.font) : NULL);
    android_threw(env);
}

/* The bar shown with field's text, its look given unless keep_look or given already. */
static fx_platform_error show(android_impl *self, JNIEnv *env, const android_java *j, const fx_platform_text_field *field, bool keep_look) {
    if (!android_frame(env)) return FX_PLATFORM_UNAVAILABLE;
    uint64_t key = look_key(field->look);
    if (!keep_look && key != self->look_given) give_look(env, j, field->look), self->look_given = key;
    const char *text = field->text ? field->text : "", *hint = field->hint ? field->hint : "";
    size_t len = strlen(text);
    jstring jtext = android_string(env, text, len), jhint = android_string(env, hint, strlen(hint));
    if (jtext && jhint)
        (*env)->CallVoidMethod(env, android_activity()->clazz, j->show_text_bar, jtext, units_before(text, len, field->selection_start),
                               units_before(text, len, field->selection_end), (jboolean)field->password, (jboolean)field->multiline,
                               (jint)FX_MIN(field->max_length, (size_t)INT32_MAX), jhint);
    bool failed = !jtext || !jhint || android_threw(env);
    android_frame_end(env);
    return failed ? FX_PLATFORM_UNAVAILABLE : FX_PLATFORM_OK;
}

fx_platform_error fx__android_set_text_input(void *impl, void *native, bool on) {
    android_impl *self = impl;
    ANativeActivity *activity = android_activity();
    JNIEnv *env = android_env();
    const android_java *j = bar(env);
    if (!activity) return FX_PLATFORM_UNAVAILABLE;
    fx_platform_error err = FX_PLATFORM_OK;
    if (j && on) {
        self->bar_field = false, self->bar_text.len = 0;
        err = show(self, env, j, &(fx_platform_text_field){0}, true);
    } else if (j) {
        (*env)->CallVoidMethod(env, activity->clazz, j->hide_text_bar);
        android_threw(env);
    } else if (on) ANativeActivity_showSoftInput(activity, ANATIVEACTIVITY_SHOW_SOFT_INPUT_FORCED);
    else ANativeActivity_hideSoftInput(activity, ANATIVEACTIVITY_HIDE_SOFT_INPUT_NOT_ALWAYS);
    if (!err) ((android_window *)native)->text_input = on;
    return err;
}

fx_platform_error fx__android_set_text_input_field(void *impl, void *native, const fx_platform_text_field *field) {
    android_impl *self = impl;
    if (!((android_window *)native)->text_input) return FX_PLATFORM_OK;
    JNIEnv *env = android_env();
    const android_java *j = bar(env);
    if (!j || !android_activity()) return FX_PLATFORM_UNAVAILABLE;
    self->bar_field = true, self->bar_text.len = 0;
    if (field->text && !fx__bytes_append(&self->bar_text, field->text, strlen(field->text))) return FX_PLATFORM_OUT_OF_MEMORY;
    return show(self, env, j, field, false);
}

/* The bar sits over the keyboard whatever the caret's place: there is nothing to move. */
fx_platform_error fx__android_set_text_input_area(void *impl, void *native, int32_t x, int32_t y, uint32_t width, uint32_t height) {
    (void)impl, (void)native, (void)x, (void)y, (void)width, (void)height;
    return bar(android_env()) ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}

/* --- What the bar says, on Java's thread ------------------------------------------------- */

/* UTF-8 bytes before a UTF-16 index; a half of a pair counts as the U+FFFD it becomes. */
static size_t bytes_before(const jchar *units, size_t count, jint index) {
    return fx__utf16_to_utf8_len(units, (size_t)FX_MIN(FX_MAX(index, 0), (jint)FX_MIN(count, (size_t)INT32_MAX)), false);
}

void android_text_edited(JNIEnv *env, jclass cls, jstring text, jint start, jint end) {
    (void)cls;
    android_change *change = text ? calloc(1, sizeof *change) : NULL;
    const jchar *units = change ? (*env)->GetStringChars(env, text, NULL) : NULL;
    if (!units || !android_utf8(env, text, &change->text) || !change->text.items) {
        if (units) (*env)->ReleaseStringChars(env, text, units);
        if (change) free(change->text.items);
        free(change);
        return;
    }
    size_t count = (size_t)(*env)->GetStringLength(env, text);
    change->start = bytes_before(units, count, start), change->end = bytes_before(units, count, end);
    (*env)->ReleaseStringChars(env, text, units);
    android_change *earlier = atomic_exchange(&fx__android.change, change);
    if (earlier) free(earlier->text.items), free(earlier);
    android_write_cmd(CMD_TEXT_EDITED);
}

void android_text_finished(JNIEnv *env, jclass cls, jboolean submitted) {
    (void)env, (void)cls;
    atomic_store(&fx__android.text_done, submitted ? 2 : 1);
    android_write_cmd(CMD_TEXT_DONE);
}

/* --- And on the program's ---------------------------------------------------------------- */

static size_t code_points(const char *text, size_t len) {
    size_t n = 0;
    for (size_t i = 0; i < len; i++) n += (text[i] & 0xC0) != 0x80;
    return n;
}

static void press(android_impl *self, fx_platform_key key) {
    fx_platform_event e = {.kind = FX_PLATFORM_EVENT_KEY, .window = self->win.id};
    e.key.key = e.key.virtual_key = key, e.key.action = FX_PLATFORM_PRESS;
    fx__push(self->ctx, &e);
    e.key.action = FX_PLATFORM_RELEASE;
    fx__push(self->ctx, &e);
}

void android_take_change(android_impl *self) {
    android_change *change = atomic_exchange(&fx__android.change, NULL);
    if (!change) return;
    const char *now = change->text.items;
    size_t len = change->text.len;
    if (self->bar_field) {
        self->edited.len = 0;
        if (fx__bytes_append(&self->edited, now, len) && fx__bytes_append(&self->edited, "", 1)) {
            self->ctx->edited = (fx_platform_edited_text){self->edited.items, len, FX_MIN(change->start, len), FX_MIN(change->end, len)};
            android_push_window(self, FX_PLATFORM_EVENT_TEXT_EDITED);
        } else self->ctx->push_failed = true;
    } else {
        /* What was typed as keys: back over what no longer matches, then the rest typed. */
        const char *was = self->bar_text.items ? self->bar_text.items : "";
        size_t shared = 0;
        while (shared < self->bar_text.len && shared < len && was[shared] == now[shared]) shared++;
        while (shared > 0 && (now[shared] & 0xC0) == 0x80) shared--;
        for (size_t n = code_points(was + shared, self->bar_text.len - shared); n--;) press(self, FX_PLATFORM_KEY_BACKSPACE);
        for (const char *p = now + shared, *line; p < now + len; p = line + 1) {
            line = memchr(p, '\n', (size_t)(now + len - p));
            if (!line) line = now + len;
            fx__push_text(self->ctx, self->win.id, p, (size_t)(line - p), 0);
            if (line < now + len) press(self, FX_PLATFORM_KEY_ENTER);
        }
    }
    self->bar_text.len = 0;
    if (!fx__bytes_append(&self->bar_text, now, len)) self->ctx->push_failed = true;
    free(change->text.items);
    free(change);
}

void android_text_close(android_impl *self) {
    android_change *change = atomic_exchange(&fx__android.change, NULL);
    if (change) free(change->text.items), free(change);
    free(self->bar_text.items);
    free(self->edited.items);
}
