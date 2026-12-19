/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* OpenGL through GLX: libGL opened for the first window that asks, a
 * framebuffer config chosen for what it asks, and a context made with
 * glXCreateContextAttribsARB - or the old way, for OpenGL 1 only. And a
 * Vulkan surface, VK_KHR_xlib_surface. */
#include "fluxion_platform_x11_internal.h"

enum {
    GLX_DOUBLEBUFFER = 5, GLX_RED_SIZE = 8, GLX_GREEN_SIZE, GLX_BLUE_SIZE, GLX_ALPHA_SIZE, GLX_DEPTH_SIZE, GLX_STENCIL_SIZE,
    GLX_DRAWABLE_TYPE = 0x8010, GLX_RENDER_TYPE, GLX_X_RENDERABLE, GLX_RGBA_TYPE = 0x8014, GLX_WINDOW_BIT = 1, GLX_RGBA_BIT = 1,
    GLX_SAMPLE_BUFFERS = 100000, GLX_SAMPLES, GLX_FRAMEBUFFER_SRGB_CAPABLE = 0x20B2,
    GLX_CONTEXT_MAJOR_VERSION = 0x2091, GLX_CONTEXT_MINOR_VERSION, GLX_CONTEXT_FLAGS = 0x2094, GLX_CONTEXT_PROFILE_MASK = 0x9126,
    GLX_CONTEXT_DEBUG_BIT = 1, GLX_CONTEXT_FORWARD_COMPATIBLE_BIT = 2,
    GLX_CONTEXT_CORE_PROFILE_BIT = 1, GLX_CONTEXT_COMPATIBILITY_PROFILE_BIT = 2, GLX_CONTEXT_ES_PROFILE_BIT = 4,
};

static const fx_dyn_field glx_fields[] = FX_CALL_FIELDS(X11_GLX);

/* libGL and its extensions, the first time a window wants them. */
static bool gl_ready(x11_impl *self) {
    static const char *const names[] = {"libGL.so.1", "libGL.so"};
    x11_gl *gl = &self->gl;
    if (!gl->tried) gl->tried = true, gl->lib = fx__bind(names, FX_COUNT(names), glx_fields, FX_COUNT(glx_fields), gl->glx.procs);
    int errors, events;
    if (!gl->lib || !gl->glx.glXQueryExtension(self->display, &errors, &events)) return false;
    if (!gl->probed) {
        gl->probed = true;
        x11_glx *g = &gl->glx;
        gl->create_attribs = (GLXContext(*)(Display *, GLXFBConfig, GLXContext, Bool, const int *))g->glXGetProcAddressARB("glXCreateContextAttribsARB");
        gl->swap_ext = (void (*)(Display *, XID, int))g->glXGetProcAddressARB("glXSwapIntervalEXT");
        gl->swap_mesa = (int (*)(unsigned))g->glXGetProcAddressARB("glXSwapIntervalMESA");
        gl->swap_sgi = (int (*)(int))g->glXGetProcAddressARB("glXSwapIntervalSGI");
        const char *list = g->glXQueryExtensionsString(self->display, self->screen);
        gl->has_adaptive = fx__has_word(list, "GLX_EXT_swap_control_tear");
        gl->has_srgb = fx__has_word(list, "GLX_ARB_framebuffer_sRGB") || fx__has_word(list, "GLX_EXT_framebuffer_sRGB");
        gl->has_es = fx__has_word(list, "GLX_EXT_create_context_es2_profile") || fx__has_word(list, "GLX_EXT_create_context_es_profile");
    }
    return true;
}

fx_platform_error x11_choose_visual(x11_impl *self, const fx_platform_gl_config *c, GLXFBConfig *fb, XVisualInfo **visual) {
    if (!gl_ready(self)) return FX_PLATFORM_UNAVAILABLE;
    int a[32] = {GLX_X_RENDERABLE, 1, GLX_DRAWABLE_TYPE, GLX_WINDOW_BIT, GLX_RENDER_TYPE, GLX_RGBA_BIT, GLX_RED_SIZE, c->red_bits,
                 GLX_GREEN_SIZE, c->green_bits, GLX_BLUE_SIZE, c->blue_bits, GLX_ALPHA_SIZE, c->alpha_bits, GLX_DEPTH_SIZE, c->depth_bits,
                 GLX_STENCIL_SIZE, c->stencil_bits, GLX_DOUBLEBUFFER, c->double_buffer};
    int n = 20;
    if (c->samples) a[n++] = GLX_SAMPLE_BUFFERS, a[n++] = 1, a[n++] = GLX_SAMPLES, a[n++] = c->samples;
    if (c->srgb && self->gl.has_srgb) a[n++] = GLX_FRAMEBUFFER_SRGB_CAPABLE, a[n++] = 1;
    a[n] = 0;
    int count = 0;
    GLXFBConfig *found = self->gl.glx.glXChooseFBConfig(self->display, self->screen, a, &count);
    if (!found) return FX_PLATFORM_UNAVAILABLE;
    *fb = count > 0 ? found[0] : NULL;
    self->x.XFree(found);
    *visual = *fb ? self->gl.glx.glXGetVisualFromFBConfig(self->display, *fb) : NULL;
    return *visual ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}

fx_platform_error x11_create_context(x11_impl *self, x11_window *win, GLXFBConfig fb, const fx_platform_gl_config *c, x11_window *share) {
    x11_gl *gl = &self->gl;
    if (share && !share->context) return FX_PLATFORM_UNAVAILABLE;
    GLXContext with = share ? share->context->handle : NULL, made = NULL;
    if (gl->create_attribs) {
        int a[16] = {GLX_CONTEXT_MAJOR_VERSION, c->major, GLX_CONTEXT_MINOR_VERSION, c->minor}, n = 4;
        int flags = (c->debug ? GLX_CONTEXT_DEBUG_BIT : 0) | (fx__gl_wants_forward_compatible(c) ? GLX_CONTEXT_FORWARD_COMPATIBLE_BIT : 0);
        if (flags) a[n++] = GLX_CONTEXT_FLAGS, a[n++] = flags;
        if (c->api == FX_PLATFORM_OPENGL_ES) {
            if (!gl->has_es) return FX_PLATFORM_UNAVAILABLE;
            a[n++] = GLX_CONTEXT_PROFILE_MASK, a[n++] = GLX_CONTEXT_ES_PROFILE_BIT;
        } else if (fx__gl_wants_profile(c))
            a[n++] = GLX_CONTEXT_PROFILE_MASK, a[n++] = c->profile == FX_PLATFORM_GL_CORE ? GLX_CONTEXT_CORE_PROFILE_BIT : GLX_CONTEXT_COMPATIBILITY_PROFILE_BIT;
        a[n] = 0;
        made = gl->create_attribs(self->display, fb, with, 1, a);
    } else if (c->major <= 1 && c->api == FX_PLATFORM_OPENGL)
        made = gl->glx.glXCreateNewContext(self->display, fb, GLX_RGBA_TYPE, with, 1);
    if (!made || !(win->context = malloc(sizeof *win->context))) {
        if (made) gl->glx.glXDestroyContext(self->display, made);
        return made ? FX_PLATFORM_OUT_OF_MEMORY : FX_PLATFORM_UNAVAILABLE;
    }
    *win->context = (x11_context){made, *c};
    return FX_PLATFORM_OK;
}

void x11_destroy_context(x11_impl *self, x11_window *win) {
    if (!win->context) return;
    self->gl.glx.glXMakeCurrent(self->display, 0, NULL);
    self->gl.glx.glXDestroyContext(self->display, win->context->handle);
    free(win->context);
    win->context = NULL;
}

void x11_gl_close(x11_gl *gl) {
    fx_dyn_close(gl->lib);
}

fx_platform_error fx__x11_make_current(void *impl, void *native) {
    x11_impl *self = impl;
    x11_window *win = native;
    return win->context && self->gl.glx.glXMakeCurrent(self->display, win->window, win->context->handle) ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}

void fx__x11_clear_current(void *impl) {
    x11_impl *self = impl;
    if (self->gl.lib) self->gl.glx.glXMakeCurrent(self->display, 0, NULL);
}

fx_platform_error fx__x11_swap_buffers(void *impl, void *native) {
    x11_impl *self = impl;
    x11_window *win = native;
    if (!win->context) return FX_PLATFORM_UNAVAILABLE;
    self->gl.glx.glXSwapBuffers(self->display, win->window);
    return FX_PLATFORM_OK;
}

fx_platform_error fx__x11_set_swap_interval(void *impl, void *native, int32_t interval) {
    x11_impl *self = impl;
    x11_window *win = native;
    x11_gl *gl = &self->gl;
    if (!win->context || (interval < 0 && !gl->has_adaptive)) return FX_PLATFORM_UNAVAILABLE;
    if (gl->swap_ext) return gl->swap_ext(self->display, win->window, interval), FX_PLATFORM_OK;
    if (gl->swap_mesa) return interval >= 0 && !gl->swap_mesa((unsigned)interval) ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
    if (gl->swap_sgi) return interval > 0 && !gl->swap_sgi(interval) ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
    return FX_PLATFORM_UNAVAILABLE;
}

fx_platform_gl_proc fx__x11_get_proc_address(void *impl, void *native, const char *name) {
    (void)native;
    x11_gl *gl = &((x11_impl *)impl)->gl;
    if (!gl->lib) return NULL;
    fx_platform_gl_proc proc = gl->glx.glXGetProcAddressARB(name);
    return proc ? proc : (fx_platform_gl_proc)fx_dyn_symbol(gl->lib, name);
}

bool fx__x11_gl_config(void *impl, void *native, fx_platform_gl_config *out) {
    (void)impl;
    x11_window *win = native;
    if (win->context) *out = win->context->config;
    return win->context != NULL;
}

typedef struct vk_xlib_surface_info {
    uint32_t type;
    const void *next;
    uint32_t flags;
    Display *display;
    Window window;
} vk_xlib_surface_info;

fx_platform_error fx__x11_create_vulkan_surface(void *impl, void *native, uintptr_t instance, fx_platform_vk_get_instance_proc_addr get_proc,
                                                const void *allocator, uint64_t *surface) {
    typedef int32_t (*create_fn)(uintptr_t, const vk_xlib_surface_info *, const void *, uint64_t *);
    create_fn create = (create_fn)get_proc(instance, "vkCreateXlibSurfaceKHR");
    if (!create) return FX_PLATFORM_UNAVAILABLE;
    vk_xlib_surface_info info = {1000004000, NULL, 0, ((x11_impl *)impl)->display, ((x11_window *)native)->window};
    return create(instance, &info, allocator, surface) == 0 ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}
