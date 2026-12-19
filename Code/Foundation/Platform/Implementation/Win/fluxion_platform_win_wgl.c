/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* OpenGL through WGL. opengl32.dll is opened for the first window that wants a
 * context, not by every program. A modern context needs
 * wglCreateContextAttribsARB, an extension found only through a context made
 * the old way: so the first time, a throwaway window gets a 1.1 context that
 * is asked where the real calls are and then thrown away. A window's pixel
 * format is set once, while it is made. */
#include "fluxion_platform_win_internal.h"

enum {
    DRAW_TO_WINDOW = 0x2001, SUPPORT_OPENGL = 0x2010, DOUBLE_BUFFER = 0x2011, PIXEL_TYPE = 0x2013, RED_BITS = 0x2015, GREEN_BITS = 0x2017,
    BLUE_BITS = 0x2019, ALPHA_BITS = 0x201B, DEPTH_BITS = 0x2022, STENCIL_BITS = 0x2023, TYPE_RGBA = 0x202B, SAMPLE_BUFFERS = 0x2041,
    SAMPLES = 0x2042, FRAMEBUFFER_SRGB = 0x20A9,
    MAJOR_VERSION = 0x2091, MINOR_VERSION = 0x2092, CONTEXT_FLAGS = 0x2094, PROFILE_MASK = 0x9126,
    DEBUG_BIT = 1, FORWARD_COMPATIBLE_BIT = 2, CORE_PROFILE = 1, COMPATIBILITY_PROFILE = 2, ES2_PROFILE = 4,
};

#define LOAD(field, name) (*(FARPROC *)&gl->field = GetProcAddress(gl->lib, name))

static bool gl_open(win_gl *gl) {
    if (gl->tried) return gl->lib != NULL;
    gl->tried = true;
    if (!(gl->lib = LoadLibraryExW(L"opengl32.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32))) return false;
    if (LOAD(create, "wglCreateContext") && LOAD(destroy, "wglDeleteContext") && LOAD(share, "wglShareLists") && LOAD(make_current, "wglMakeCurrent") &&
        LOAD(get_proc, "wglGetProcAddress") && LOAD(current_context, "wglGetCurrentContext") && LOAD(current_dc, "wglGetCurrentDC"))
        return true;
    FreeLibrary(gl->lib);
    gl->lib = NULL;
    return false;
}

void fx__win_gl_close(win_gl *gl) {
    if (gl->lib) FreeLibrary(gl->lib);
    *gl = (win_gl){0};
}

static PIXELFORMATDESCRIPTOR descriptor(const fx_platform_gl_config *c) {
    PIXELFORMATDESCRIPTOR pfd = {sizeof pfd, 1};
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | (c->double_buffer ? PFD_DOUBLEBUFFER : 0);
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = (BYTE)(c->red_bits + c->green_bits + c->blue_bits);
    pfd.cRedBits = c->red_bits, pfd.cGreenBits = c->green_bits, pfd.cBlueBits = c->blue_bits, pfd.cAlphaBits = c->alpha_bits;
    pfd.cDepthBits = c->depth_bits, pfd.cStencilBits = c->stencil_bits, pfd.iLayerType = PFD_MAIN_PLANE;
    return pfd;
}

/* The calls past 1.1, asked of a context made the old way on a window of its own. */
static void probe(win_impl *self) {
    win_gl *gl = &self->gl;
    gl->probed = true;
    HWND helper = CreateWindowExW(0, FX_WIN_CLASS, L"fluxion.gl.probe", WS_OVERLAPPED, CW_USEDEFAULT, CW_USEDEFAULT, 1, 1, NULL, NULL, self->instance, NULL);
    if (!helper) return;
    HDC dc = GetDC(helper);
    fx_platform_gl_config any = fx_platform_gl_config_default();
    PIXELFORMATDESCRIPTOR pfd = descriptor(&any);
    int format = dc ? ChoosePixelFormat(dc, &pfd) : 0;
    HGLRC temp = format && SetPixelFormat(dc, format, &pfd) ? gl->create(dc) : NULL;
    if (temp) {
        HGLRC had_context = gl->current_context();
        HDC had_dc = gl->current_dc();
        if (gl->make_current(dc, temp)) {
            *(PROC *)&gl->create_attribs = gl->get_proc("wglCreateContextAttribsARB");
            *(PROC *)&gl->choose_format = gl->get_proc("wglChoosePixelFormatARB");
            *(PROC *)&gl->swap_interval = gl->get_proc("wglSwapIntervalEXT");
            const char *(WINAPI *arb)(HDC) = (const char *(WINAPI *)(HDC))gl->get_proc("wglGetExtensionsStringARB");
            const char *(WINAPI *ext)(void) = (const char *(WINAPI *)(void))gl->get_proc("wglGetExtensionsStringEXT");
            const char *list = arb ? arb(dc) : ext ? ext() : NULL;
            gl->has_adaptive = fx__has_word(list, "WGL_EXT_swap_control_tear");
            gl->has_srgb = fx__has_word(list, "WGL_ARB_framebuffer_sRGB") || fx__has_word(list, "WGL_EXT_framebuffer_sRGB");
            gl->has_es2 = fx__has_word(list, "WGL_EXT_create_context_es2_profile");
        }
        gl->make_current(had_dc, had_context);
        gl->destroy(temp);
    }
    if (dc) ReleaseDC(helper, dc);
    DestroyWindow(helper);
}

static bool choose_format(win_gl *gl, HDC hdc, const fx_platform_gl_config *c) {
    if (gl->choose_format) {
        int a[32] = {DRAW_TO_WINDOW, 1, SUPPORT_OPENGL, 1, DOUBLE_BUFFER, c->double_buffer, PIXEL_TYPE, TYPE_RGBA, RED_BITS, c->red_bits,
                     GREEN_BITS, c->green_bits, BLUE_BITS, c->blue_bits, ALPHA_BITS, c->alpha_bits, DEPTH_BITS, c->depth_bits, STENCIL_BITS,
                     c->stencil_bits};
        int n = 20;
        if (c->samples) a[n++] = SAMPLE_BUFFERS, a[n++] = 1, a[n++] = SAMPLES, a[n++] = c->samples;
        if (c->srgb && gl->has_srgb) a[n++] = FRAMEBUFFER_SRGB, a[n++] = 1;
        int format = 0;
        UINT count = 0;
        if (gl->choose_format(hdc, a, NULL, 1, &format, &count) && count) {
            PIXELFORMATDESCRIPTOR described = {sizeof described};
            DescribePixelFormat(hdc, format, sizeof described, &described);
            return SetPixelFormat(hdc, format, &described);
        }
    }
    PIXELFORMATDESCRIPTOR pfd = descriptor(c);
    int format = ChoosePixelFormat(hdc, &pfd);
    return format && SetPixelFormat(hdc, format, &pfd);
}

static HGLRC make_context(win_gl *gl, HDC hdc, const fx_platform_gl_config *c, HGLRC share) {
    if (gl->create_attribs) {
        int a[16] = {MAJOR_VERSION, c->major, MINOR_VERSION, c->minor}, n = 4;
        int flags = (c->debug ? DEBUG_BIT : 0) | (fx__gl_wants_forward_compatible(c) ? FORWARD_COMPATIBLE_BIT : 0);
        if (flags) a[n++] = CONTEXT_FLAGS, a[n++] = flags;
        if (c->api == FX_PLATFORM_OPENGL_ES) {
            if (!gl->has_es2) return NULL;
            a[n++] = PROFILE_MASK, a[n++] = ES2_PROFILE;
        } else if (fx__gl_wants_profile(c)) a[n++] = PROFILE_MASK, a[n++] = c->profile == FX_PLATFORM_GL_CORE ? CORE_PROFILE : COMPATIBILITY_PROFILE;
        return gl->create_attribs(hdc, share, a);
    }
    /* A driver with no extensions makes only the original context. */
    if (c->major > 1 || c->api != FX_PLATFORM_OPENGL) return NULL;
    HGLRC made = gl->create(hdc);
    if (made && share && !gl->share(share, made)) gl->destroy(made), made = NULL;
    return made;
}

fx_platform_error fx__win_attach_context(win_impl *self, win_window *win, const fx_platform_gl_config *config, win_window *share) {
    win_gl *gl = &self->gl;
    if (share && !share->context) return FX_PLATFORM_UNAVAILABLE;
    if (!gl_open(gl)) return FX_PLATFORM_UNAVAILABLE;
    if (!gl->probed) probe(self);
    HDC hdc = GetDC(win->hwnd);
    if (!hdc || !choose_format(gl, hdc, config)) return FX_PLATFORM_UNAVAILABLE;
    HGLRC hglrc = make_context(gl, hdc, config, share ? share->context->hglrc : NULL);
    if (!hglrc) return FX_PLATFORM_UNAVAILABLE;
    if (!(win->context = malloc(sizeof *win->context))) return gl->destroy(hglrc), FX_PLATFORM_OUT_OF_MEMORY;
    *win->context = (win_context){hdc, hglrc, *config};
    return FX_PLATFORM_OK;
}

void fx__win_destroy_context(win_impl *self, win_window *win) {
    if (!win->context) return;
    win_gl *gl = &self->gl;
    /* Deleting a current context is undefined; on some drivers it takes the next wglMakeCurrent with it. */
    if (gl->current_context() == win->context->hglrc) gl->make_current(NULL, NULL);
    gl->destroy(win->context->hglrc);
    free(win->context);
    win->context = NULL;
}

fx_platform_error fx__win_make_current(void *impl, void *native) {
    win_context *c = ((win_window *)native)->context;
    return c && ((win_impl *)impl)->gl.make_current(c->hdc, c->hglrc) ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}

void fx__win_clear_current(void *impl) {
    win_gl *gl = &((win_impl *)impl)->gl;
    if (gl->lib) gl->make_current(NULL, NULL);
}

fx_platform_error fx__win_swap_buffers(void *impl, void *native) {
    (void)impl;
    win_context *c = ((win_window *)native)->context;
    return c && SwapBuffers(c->hdc) ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}

/* A negative interval (tear rather than wait) only with WGL_EXT_swap_control_tear. */
fx_platform_error fx__win_set_swap_interval(void *impl, void *native, int32_t interval) {
    win_gl *gl = &((win_impl *)impl)->gl;
    if (!((win_window *)native)->context || !gl->swap_interval || (interval < 0 && !gl->has_adaptive)) return FX_PLATFORM_UNAVAILABLE;
    return gl->swap_interval(interval) ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}

/* wglGetProcAddress knows what is past 1.1; 1.1 itself is opengl32's own exports. Some drivers say no with 1, 2, 3 or -1. */
fx_platform_gl_proc fx__win_get_proc_address(void *impl, void *native, const char *name) {
    (void)native;
    win_gl *gl = &((win_impl *)impl)->gl;
    if (!gl->lib) return NULL;
    uintptr_t found = (uintptr_t)gl->get_proc(name);
    if (found > 3 && found != UINTPTR_MAX) return (fx_platform_gl_proc)found;
    return (fx_platform_gl_proc)(void (*)(void))GetProcAddress(gl->lib, name);
}

bool fx__win_gl_config(void *impl, void *native, fx_platform_gl_config *out) {
    (void)impl;
    win_context *c = ((win_window *)native)->context;
    if (c) *out = c->config;
    return c != NULL;
}
