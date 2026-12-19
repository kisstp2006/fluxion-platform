/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* OpenGL contexts of windows. */
#include "fluxion_platform_internal.h"

/* A profile means something from OpenGL 3.2 on, and only when one is asked for. */
bool fx__gl_wants_profile(const fx_platform_gl_config *config) {
    return config->api == FX_PLATFORM_OPENGL && config->profile != FX_PLATFORM_GL_ANY && (config->major > 3 || (config->major == 3 && config->minor >= 2));
}

/* Forward compatible means something from OpenGL 3.0 on. */
bool fx__gl_wants_forward_compatible(const fx_platform_gl_config *config) {
    return config->forward_compatible && config->api == FX_PLATFORM_OPENGL && config->major >= 3;
}

/* Whole words: WGL_EXT_swap_control is not in "WGL_EXT_swap_control_tear". */
bool fx__has_word(const char *list, const char *word) {
    size_t len = strlen(word);
    if (!len || !list) return false;
    for (const char *p = list; (p = strstr(p, word)); p += len)
        if ((p == list || p[-1] == ' ') && (p[len] == ' ' || !p[len])) return true;
    return false;
}

fx_platform_error fx_platform_window_make_current(fx_platform_context *ctx, fx_platform_window w) {
    fx__entry *e = fx__entry_of(ctx, w);
    if (!e || !ctx->vt->make_current) return FX_PLATFORM_UNAVAILABLE;
    return ctx->vt->make_current(ctx->impl, e->native);
}

void fx_platform_clear_current(fx_platform_context *ctx) {
    if (ctx->vt->clear_current) ctx->vt->clear_current(ctx->impl);
}

fx_platform_error fx_platform_window_swap_buffers(fx_platform_context *ctx, fx_platform_window w) {
    fx__entry *e = fx__entry_of(ctx, w);
    if (!e || !ctx->vt->swap_buffers) return FX_PLATFORM_UNAVAILABLE;
    return ctx->vt->swap_buffers(ctx->impl, e->native);
}

fx_platform_error fx_platform_window_set_swap_interval(fx_platform_context *ctx, fx_platform_window w, int32_t interval) {
    WINDOW_CALL(set_swap_interval, interval);
}

fx_platform_gl_proc fx_platform_window_get_proc_address(fx_platform_context *ctx, fx_platform_window w, const char *name) {
    fx__entry *e = fx__entry_of(ctx, w);
    return e && ctx->vt->get_proc_address ? ctx->vt->get_proc_address(ctx->impl, e->native, name) : NULL;
}

bool fx_platform_window_gl_config(fx_platform_context *ctx, fx_platform_window w, fx_platform_gl_config *out) {
    fx__entry *e = fx__entry_of(ctx, w);
    return e && ctx->vt->gl_config && ctx->vt->gl_config(ctx->impl, e->native, out);
}
