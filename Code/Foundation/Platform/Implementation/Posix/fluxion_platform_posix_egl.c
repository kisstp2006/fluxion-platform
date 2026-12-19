/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* OpenGL and OpenGL ES through EGL, as Wayland and Android both reach them:
 * libEGL opened for the first window that asks, one display for the backend,
 * a config chosen for what the window asks, and a context and a surface
 * drawing into the window the backend hands over. */
#include "fluxion_platform_posix_internal.h"

enum {
    EGL_ALPHA_SIZE = 0x3021, EGL_BLUE_SIZE, EGL_GREEN_SIZE, EGL_RED_SIZE, EGL_DEPTH_SIZE, EGL_STENCIL_SIZE,
    EGL_NATIVE_VISUAL_ID = 0x302E, EGL_SAMPLES = 0x3031, EGL_SAMPLE_BUFFERS, EGL_SURFACE_TYPE, EGL_NONE = 0x3038, EGL_RENDERABLE_TYPE = 0x3040,
    EGL_EXTENSIONS = 0x3055, EGL_WINDOW_BIT = 4, EGL_OPENGL_ES2_BIT = 4, EGL_OPENGL_BIT = 8, EGL_OPENGL_ES3_BIT = 0x40,
    EGL_OPENGL_ES_API = 0x30A0, EGL_OPENGL_API = 0x30A2, EGL_CONTEXT_MAJOR_VERSION = 0x3098, EGL_CONTEXT_MINOR_VERSION = 0x30FB,
    EGL_CONTEXT_OPENGL_PROFILE_MASK = 0x30FD, EGL_CONTEXT_OPENGL_DEBUG = 0x31B0, EGL_CONTEXT_OPENGL_FORWARD_COMPATIBLE,
    EGL_GL_COLORSPACE = 0x309D, EGL_GL_COLORSPACE_SRGB = 0x3089, EGL_CORE_PROFILE_BIT = 1, EGL_COMPATIBILITY_PROFILE_BIT = 2,
};

static const fx_dyn_field egl_fields[] = FX_CALL_FIELDS(FX_EGL_CALLS);

fx_platform_error fx__egl_connect(fx__egl *egl, void *native) {
    static const char *const names[] = {"libEGL.so.1", "libEGL.so"};
    if (egl->display) return FX_PLATFORM_OK;
    if (!egl->tried) egl->tried = true, egl->lib = fx__bind(names, FX_COUNT(names), egl_fields, FX_COUNT(egl_fields), egl->e.procs);
    void *display = egl->lib ? egl->e.eglGetDisplay(native) : NULL;
    int32_t major = 0, minor = 0;
    if (!display || !egl->e.eglInitialize(display, &major, &minor)) return FX_PLATFORM_UNAVAILABLE;
    egl->has_srgb = major > 1 || minor >= 5 || fx__has_word(egl->e.eglQueryString(display, EGL_EXTENSIONS), "EGL_KHR_gl_colorspace");
    egl->display = display;
    return FX_PLATFORM_OK;
}

fx_platform_error fx__egl_choose(fx__egl *egl, const fx_platform_gl_config *gl, void **config, int32_t *visual) {
    int32_t renderable = gl->api == FX_PLATFORM_OPENGL ? EGL_OPENGL_BIT : gl->major >= 3 ? EGL_OPENGL_ES3_BIT : EGL_OPENGL_ES2_BIT;
    int32_t a[24] = {EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, renderable, EGL_RED_SIZE, gl->red_bits, EGL_GREEN_SIZE, gl->green_bits,
                     EGL_BLUE_SIZE, gl->blue_bits, EGL_ALPHA_SIZE, gl->alpha_bits, EGL_DEPTH_SIZE, gl->depth_bits, EGL_STENCIL_SIZE, gl->stencil_bits};
    int n = 16;
    if (gl->samples) a[n++] = EGL_SAMPLE_BUFFERS, a[n++] = 1, a[n++] = EGL_SAMPLES, a[n++] = gl->samples;
    a[n] = EGL_NONE;
    int32_t count = 0;
    if (!egl->e.eglChooseConfig(egl->display, a, config, 1, &count) || count <= 0) return FX_PLATFORM_UNAVAILABLE;
    if (visual && !egl->e.eglGetConfigAttrib(egl->display, *config, EGL_NATIVE_VISUAL_ID, visual)) *visual = 0;
    return FX_PLATFORM_OK;
}

static void *make_surface(fx__egl *egl, void *config, void *window, const fx_platform_gl_config *gl) {
    int32_t a[3] = {EGL_NONE};
    if (gl->srgb && egl->has_srgb) a[0] = EGL_GL_COLORSPACE, a[1] = EGL_GL_COLORSPACE_SRGB, a[2] = EGL_NONE;
    return egl->e.eglCreateWindowSurface(egl->display, config, window, a);
}

fx_platform_error fx__egl_create(fx__egl *egl, void *config, void *window, const fx_platform_gl_config *gl, const fx__egl_context *share,
                                 fx__egl_context **out) {
    if (!egl->e.eglBindAPI(gl->api == FX_PLATFORM_OPENGL ? EGL_OPENGL_API : EGL_OPENGL_ES_API)) return FX_PLATFORM_UNAVAILABLE;
    int32_t a[12] = {EGL_CONTEXT_MAJOR_VERSION, gl->major};
    int n = 2;
    if (gl->minor) a[n++] = EGL_CONTEXT_MINOR_VERSION, a[n++] = gl->minor;
    if (fx__gl_wants_profile(gl))
        a[n++] = EGL_CONTEXT_OPENGL_PROFILE_MASK, a[n++] = gl->profile == FX_PLATFORM_GL_CORE ? EGL_CORE_PROFILE_BIT : EGL_COMPATIBILITY_PROFILE_BIT;
    if (gl->debug) a[n++] = EGL_CONTEXT_OPENGL_DEBUG, a[n++] = 1;
    if (fx__gl_wants_forward_compatible(gl)) a[n++] = EGL_CONTEXT_OPENGL_FORWARD_COMPATIBLE, a[n++] = 1;
    a[n] = EGL_NONE;
    fx__egl_context *made = malloc(sizeof *made);
    void *surface = made ? make_surface(egl, config, window, gl) : NULL;
    void *handle = surface ? egl->e.eglCreateContext(egl->display, config, share ? share->handle : NULL, a) : NULL;
    if (!handle) {
        if (surface) egl->e.eglDestroySurface(egl->display, surface);
        free(made);
        return made ? FX_PLATFORM_UNAVAILABLE : FX_PLATFORM_OUT_OF_MEMORY;
    }
    *made = (fx__egl_context){surface, handle, config, *gl};
    *out = made;
    return FX_PLATFORM_OK;
}

void fx__egl_destroy(fx__egl *egl, fx__egl_context *context) {
    if (!context) return;
    egl->e.eglMakeCurrent(egl->display, NULL, NULL, NULL);
    egl->e.eglDestroyContext(egl->display, context->handle);
    fx__egl_drop_surface(egl, context);
    free(context);
}

fx_platform_error fx__egl_replace_surface(fx__egl *egl, fx__egl_context *context, void *window) {
    fx__egl_drop_surface(egl, context);
    context->surface = make_surface(egl, context->config, window, &context->gl);
    return context->surface ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}

void fx__egl_drop_surface(fx__egl *egl, fx__egl_context *context) {
    if (!context->surface) return;
    egl->e.eglMakeCurrent(egl->display, NULL, NULL, NULL);
    egl->e.eglDestroySurface(egl->display, context->surface);
    context->surface = NULL;
}

fx_platform_error fx__egl_make_current(fx__egl *egl, const fx__egl_context *c) {
    return c && c->surface && egl->e.eglMakeCurrent(egl->display, c->surface, c->surface, c->handle) ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}

void fx__egl_clear_current(fx__egl *egl) {
    if (egl->display) egl->e.eglMakeCurrent(egl->display, NULL, NULL, NULL);
}

fx_platform_error fx__egl_swap(fx__egl *egl, const fx__egl_context *c) {
    return c && c->surface && egl->e.eglSwapBuffers(egl->display, c->surface) ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}

fx_platform_error fx__egl_swap_interval(fx__egl *egl, const fx__egl_context *c, int32_t interval) {
    return c && interval >= 0 && egl->e.eglSwapInterval(egl->display, interval) ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}

fx_platform_gl_proc fx__egl_proc(fx__egl *egl, const char *name) {
    if (!egl->lib) return NULL;
    fx_platform_gl_proc proc = egl->e.eglGetProcAddress(name);
    return proc ? proc : (fx_platform_gl_proc)fx_dyn_symbol(egl->lib, name);
}

bool fx__egl_config(const fx__egl_context *context, fx_platform_gl_config *out) {
    if (context) *out = context->gl;
    return context != NULL;
}

void fx__egl_close(fx__egl *egl) {
    if (egl->display) egl->e.eglMakeCurrent(egl->display, NULL, NULL, NULL), egl->e.eglTerminate(egl->display);
    fx_dyn_close(egl->lib);
    *egl = (fx__egl){0};
}
