/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Java: the classes and methods the backend calls, found once and kept as
 * global references - a missing one left NULL, and what needs it cannot be
 * done - and strings both ways, UTF-8 here and UTF-16 there. */
#include "fluxion_platform_android_internal.h"

#include <pthread.h>

JNIEnv *android_env_enter(bool *attached) {
    *attached = false;
    ANativeActivity *activity = android_activity();
    if (!activity) return NULL;
    JavaVM *vm = activity->vm;
    JNIEnv *env = NULL;
    if ((*vm)->GetEnv(vm, (void **)&env, JNI_VERSION_1_6) == JNI_OK) return env;
    *attached = (*vm)->AttachCurrentThread(vm, &env, NULL) == JNI_OK;
    return *attached ? env : NULL;
}

void android_env_leave(bool attached) {
    if (attached) (*fx__android.activity->vm)->DetachCurrentThread(fx__android.activity->vm);
}

JNIEnv *android_env(void) {
    ANativeActivity *activity = android_activity();
    JNIEnv *env = NULL;
    return activity && (*activity->vm)->GetEnv(activity->vm, (void **)&env, JNI_VERSION_1_6) == JNI_OK ? env : NULL;
}

bool android_threw(JNIEnv *env) {
    if (!(*env)->ExceptionCheck(env)) return false;
    (*env)->ExceptionClear(env);
    return true;
}

static jclass global_class(JNIEnv *env, jclass local) {
    jclass global = local && !android_threw(env) ? (*env)->NewGlobalRef(env, local) : NULL;
    if (local) (*env)->DeleteLocalRef(env, local);
    return global;
}

static jmethodID method(JNIEnv *env, jclass cls, const char *name, const char *signature, bool is_static) {
    if (!cls) return NULL;
    jmethodID id = is_static ? (*env)->GetStaticMethodID(env, cls, name, signature) : (*env)->GetMethodID(env, cls, name, signature);
    return android_threw(env) ? NULL : id;
}

static android_java java;
static bool looked;
static pthread_mutex_t looking = PTHREAD_MUTEX_INITIALIZER;

const android_java *android_java_of(JNIEnv *env) {
    ANativeActivity *activity = android_activity();
    if (!env || !activity) return NULL;
    pthread_mutex_lock(&looking);
    if (!looked) {
        looked = true;
        java.activity = global_class(env, (*env)->GetObjectClass(env, activity->clazz));
#define FIND_CLASS(field, name) java.field = global_class(env, (*env)->FindClass(env, name));
        ANDROID_CLASSES(FIND_CLASS)
#define FIND_METHOD(cls, field, name, signature) java.field = method(env, java.cls, name, signature, false);
#define FIND_STATIC(cls, field, name, signature) java.field = method(env, java.cls, name, signature, true);
        ANDROID_METHODS(FIND_METHOD, FIND_STATIC)
    }
    pthread_mutex_unlock(&looking);
    return &java;
}

bool android_frame(JNIEnv *env) {
    if ((*env)->PushLocalFrame(env, 16) == JNI_OK) return true;
    android_threw(env);
    return false;
}

void android_frame_end(JNIEnv *env) {
    (*env)->PopLocalFrame(env, NULL);
}

jstring android_string(JNIEnv *env, const char *text, size_t len) {
    ptrdiff_t n = fx__utf8_to_utf16(text, len, NULL, 0, false, false);
    jchar small[256], *units = n >= 0 && (size_t)n > FX_COUNT(small) ? malloc((size_t)n * sizeof *units) : small;
    if (n < 0 || !units) return NULL;
    fx__utf8_to_utf16(text, len, units, (size_t)n, false, false);
    jstring s = (*env)->NewString(env, units, (jsize)n);
    if (units != small) free(units);
    return android_threw(env) ? NULL : s;
}

bool android_utf8(JNIEnv *env, jstring string, fx__bytes *out) {
    jsize n = (*env)->GetStringLength(env, string);
    const jchar *units = (*env)->GetStringChars(env, string, NULL);
    if (!units) return android_threw(env), false;
    size_t need = fx__utf16_to_utf8_len(units, (size_t)n, false);
    bool ok = fx__bytes_reserve(out, need + 1);
    if (ok) out->len += fx__utf16_to_utf8(units, (size_t)n, out->items + out->len, need, false), out->items[out->len] = 0;
    (*env)->ReleaseStringChars(env, string, units);
    return ok;
}

void android_strings_free(char **strings, size_t count) {
    for (size_t i = 0; strings && i < count; i++) free(strings[i]);
    free(strings);
}

char **android_strings(JNIEnv *env, jobjectArray array, size_t *count) {
    size_t n = array ? (size_t)FX_MAX((*env)->GetArrayLength(env, array), 0) : 0;
    char **out = calloc(n ? n : 1, sizeof *out);
    *count = 0;
    for (size_t i = 0; out && i < n; i++) {
        jstring s = (*env)->GetObjectArrayElement(env, array, (jsize)i);
        fx__bytes b = {0};
        bool ok = s && android_utf8(env, s, &b) && b.items;
        if (s) (*env)->DeleteLocalRef(env, s);
        if (!ok) {
            free(b.items);
            android_strings_free(out, i);
            return NULL;
        }
        out[i] = b.items;
    }
    if (out) *count = n;
    return out;
}
