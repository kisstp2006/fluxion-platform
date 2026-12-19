/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* What Linux, Android and the web share as POSIX systems. The files:
 *   fluxion_platform_posix_culture.c   where ICU is, the locale and the offset without it
 *   fluxion_platform_posix_files.c     paths made whole, and the first of a list that is there
 *   fluxion_platform_posix_egl.c       OpenGL through EGL: Wayland's and Android's
 *   fluxion_platform_posix_sandbox.c   no trash and no handing files over: Android's and the web's */
#ifndef FLUXION_PLATFORM_POSIX_INTERNAL_H
#define FLUXION_PLATFORM_POSIX_INTERNAL_H

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "../fluxion_platform_internal.h"

#include <time.h>

/* path, absolute or from the working directory, made absolute with . and ..
 * taken out but links left as they are; NULL when out of memory. */
char *fx__absolute_path(const char *path);
/* NOT_FOUND when nothing is there, REFUSED when it cannot be looked at. */
fx_platform_error fx__path_exists(const char *path);

typedef struct fx__known_file {
    const char *path;
    uint32_t index;
} fx__known_file;

/* The first of files that is there, into out as fx_platform_font_path says. */
fx_platform_error fx__first_file(const fx__known_file *files, size_t count, char *out, size_t cap, size_t *len, uint32_t *index);

/* A clock that only goes forward, in ms: for deadlines. */
static inline uint64_t fx__now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}

/* --- EGL ------------------------------------------------------------------------ */

/* libEGL, opened when the first window asks for OpenGL, and the one display
 * every context of the backend is made on. */
#define FX_EGL_CALLS(X, O)                                                                                                                     X(void *, eglGetDisplay, (void *))                                                                                                         X(unsigned, eglInitialize, (void *, int32_t *, int32_t *))                                                                                 X(unsigned, eglTerminate, (void *))                                                                                                        X(unsigned, eglBindAPI, (unsigned))                                                                                                        X(unsigned, eglChooseConfig, (void *, const int32_t *, void **, int32_t, int32_t *))                                                       X(unsigned, eglGetConfigAttrib, (void *, void *, int32_t, int32_t *))                                                                      X(void *, eglCreateContext, (void *, void *, void *, const int32_t *))                                                                     X(unsigned, eglDestroyContext, (void *, void *))                                                                                           X(void *, eglCreateWindowSurface, (void *, void *, void *, const int32_t *))                                                               X(unsigned, eglDestroySurface, (void *, void *))                                                                                           X(unsigned, eglMakeCurrent, (void *, void *, void *, void *))                                                                              X(unsigned, eglSwapBuffers, (void *, void *))                                                                                              X(unsigned, eglSwapInterval, (void *, int32_t))                                                                                            X(fx_platform_gl_proc, eglGetProcAddress, (const char *))                                                                                  X(const char *, eglQueryString, (void *, int32_t))
FX_CALLS(fx__egl_calls, FX_EGL_CALLS);

typedef struct fx__egl {
    fx_dyn_handle lib;
    fx__egl_calls e;
    void *display;
    bool tried, has_srgb;
} fx__egl;

/* A window's context: its surface, and what it was asked for. */
typedef struct fx__egl_context {
    void *surface, *handle, *config;
    fx_platform_gl_config gl;
} fx__egl_context;

/* The library and the display of native (a wl_display, or NULL for Android's own). */
fx_platform_error fx__egl_connect(fx__egl *egl, void *native);
/* A config for what gl asks, and its native visual: Android's buffer format. */
fx_platform_error fx__egl_choose(fx__egl *egl, const fx_platform_gl_config *gl, void **config, int32_t *visual);
/* A context drawing into window (a wl_egl_window or an ANativeWindow), sharing share's objects. */
fx_platform_error fx__egl_create(fx__egl *egl, void *config, void *window, const fx_platform_gl_config *gl, const fx__egl_context *share,
                                 fx__egl_context **out);
void fx__egl_destroy(fx__egl *egl, fx__egl_context *context);
/* A new surface for the context, on another native window: Android's, given back. */
fx_platform_error fx__egl_replace_surface(fx__egl *egl, fx__egl_context *context, void *window);
void fx__egl_drop_surface(fx__egl *egl, fx__egl_context *context);
fx_platform_error fx__egl_make_current(fx__egl *egl, const fx__egl_context *context);
void fx__egl_clear_current(fx__egl *egl);
fx_platform_error fx__egl_swap(fx__egl *egl, const fx__egl_context *context);
fx_platform_error fx__egl_swap_interval(fx__egl *egl, const fx__egl_context *context, int32_t interval);
fx_platform_gl_proc fx__egl_proc(fx__egl *egl, const char *name);
bool fx__egl_config(const fx__egl_context *context, fx_platform_gl_config *out);
void fx__egl_close(fx__egl *egl);

#endif
