/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The system's places on a phone: the app's private storage for all but
 * documents, which go where a file manager sees them; the fonts in
 * /system/fonts; a link handed to whatever views it, through an
 * ACTION_VIEW intent; and the package's assets, read in place. */
#include "fluxion_platform_android_internal.h"

#include <android/asset_manager.h>
#include <libgen.h>
#include <stdio.h>
#include <strings.h>

fx_platform_error fx_platform_folder_path(fx_platform_folder which, char *out, size_t cap, size_t *len) {
    ANativeActivity *activity = android_activity();
    const char *internal = activity ? activity->internalDataPath : NULL;
    if (!internal) return FX_PLATFORM_NOT_FOUND;
    switch (which) {
    case FX_PLATFORM_FOLDER_HOME:
    case FX_PLATFORM_FOLDER_CONFIG:
    case FX_PLATFORM_FOLDER_DATA: return fx__put_text(out, cap, len, internal, strlen(internal));
    case FX_PLATFORM_FOLDER_DOCUMENTS:
        return activity->externalDataPath ? fx__put_text(out, cap, len, activity->externalDataPath, strlen(activity->externalDataPath))
                                          : FX_PLATFORM_NOT_FOUND;
    case FX_PLATFORM_FOLDER_CACHE: {
        char parent[4096], whole[4096];
        size_t n = strlen(internal);
        if (n >= sizeof parent) return FX_PLATFORM_NOT_FOUND;
        memcpy(parent, internal, n + 1);
        int written = snprintf(whole, sizeof whole, "%s/cache", dirname(parent));
        return written > 0 && (size_t)written < sizeof whole ? fx__put_text(out, cap, len, whole, (size_t)written) : FX_PLATFORM_NOT_FOUND;
    }
    }
    return FX_PLATFORM_NOT_FOUND;
}

fx_platform_error fx_platform_font_path(fx_platform_font which, char *out, size_t cap, size_t *len, uint32_t *index) {
    static const fx__known_file ui[] = {{"/system/fonts/Roboto-Regular.ttf", 0}, {"/system/fonts/RobotoStatic-Regular.ttf", 0}, {"/system/fonts/DroidSans.ttf", 0}};
    /* What fonts.xml names monospace, and the serif one beside it. */
    static const fx__known_file mono[] = {{"/system/fonts/DroidSansMono.ttf", 0}, {"/system/fonts/NotoSansMono-Regular.ttf", 0}, {"/system/fonts/CutiveMono.ttf", 0}};
    static const fx__known_file emoji[] = {{"/system/fonts/NotoColorEmoji.ttf", 0}};
    /* Android 12 on keeps the flags apart from the rest. */
    static const fx__known_file flags[] = {{"/system/fonts/NotoColorEmojiFlags.ttf", 0}};
    static const fx__known_file *const lists[] = {ui, mono, emoji, flags};
    static const size_t counts[] = {FX_COUNT(ui), FX_COUNT(mono), FX_COUNT(emoji), FX_COUNT(flags)};
    if (index) *index = 0;
    return (size_t)which < FX_COUNT(lists) ? fx__first_file(lists[which], counts[which], out, cap, len, index) : FX_PLATFORM_NOT_FOUND;
}

/* new Intent(ACTION_VIEW, Uri.parse(url)), allowed to read a content: URI, started from the activity. */
fx_platform_error fx_platform_open_url(const char *url) {
    bool attached;
    JNIEnv *env = android_env_enter(&attached);
    const android_java *j = android_java_of(env);
    fx_platform_error err = FX_PLATFORM_REFUSED;
    if (j && j->parse && j->intent_new && j->add_flags && j->start_activity && android_frame(env)) {
        jstring text = android_string(env, url, strlen(url)), action = (*env)->NewStringUTF(env, "android.intent.action.VIEW");
        jobject uri = text && action ? (*env)->CallStaticObjectMethod(env, j->uri, j->parse, text) : NULL;
        jobject intent = !android_threw(env) && uri ? (*env)->NewObject(env, j->intent, j->intent_new, action, uri) : NULL;
        if (!android_threw(env) && intent && !strncasecmp(url, "content:", 8)) (*env)->CallObjectMethod(env, intent, j->add_flags, (jint)1);
        if (!android_threw(env) && intent) {
            (*env)->CallVoidMethod(env, android_activity()->clazz, j->start_activity, intent);
            err = android_threw(env) ? FX_PLATFORM_NO_HANDLER : FX_PLATFORM_OK;
        }
        android_frame_end(env);
    }
    android_env_leave(attached);
    return err;
}

fx_platform_error fx_platform_bundle_open(const char *name, fx_platform_bundled *out) {
    ANativeActivity *activity = android_activity();
    AAsset *asset = activity && activity->assetManager ? AAssetManager_open(activity->assetManager, name, AASSET_MODE_RANDOM) : NULL;
    if (!asset) return FX_PLATFORM_NOT_FOUND;
    off64_t start = 0, len = 0;
    int fd = AAsset_openFileDescriptor64(asset, &start, &len);
    AAsset_close(asset);
    if (fd < 0) return FX_PLATFORM_UNAVAILABLE; /* stored compressed */
    *out = (fx_platform_bundled){fd, (uint64_t)start, (uint64_t)len};
    return FX_PLATFORM_OK;
}
