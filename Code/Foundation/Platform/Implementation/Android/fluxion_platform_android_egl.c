/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* OpenGL ES or OpenGL through EGL on the activity's window. A lost surface
 * takes only the surface with it: the context, and the textures and buffers
 * made in it, wait for the next. And a Vulkan surface, VK_KHR_android_surface. */
#include "fluxion_platform_android_internal.h"

/* The window's context, made the first time and given the new surface after. */
fx_platform_error android_gl_attach(android_impl *self) {
    android_window *win = &self->win;
    if (!win->wants_gl || !fx__android.window) return FX_PLATFORM_UNAVAILABLE;
    if (!win->context) {
        fx_platform_error err = fx__egl_connect(&self->egl, NULL);
        if (!err) err = fx__egl_choose(&self->egl, &win->gl, &self->egl_config, &self->visual);
        if (err) return err;
    }
    ANativeWindow_setBuffersGeometry(fx__android.window, 0, 0, self->visual);
    return win->context ? fx__egl_replace_surface(&self->egl, win->context, fx__android.window)
                        : fx__egl_create(&self->egl, self->egl_config, fx__android.window, &win->gl, NULL, &win->context);
}

void android_gl_lose_surface(android_impl *self) {
    if (self->win.context) fx__egl_drop_surface(&self->egl, self->win.context);
}

void android_gl_destroy(android_impl *self) {
    fx__egl_destroy(&self->egl, self->win.context);
    self->win.context = NULL;
}

fx_platform_error fx__android_make_current(void *impl, void *native) {
    return fx__egl_make_current(&((android_impl *)impl)->egl, ((android_window *)native)->context);
}

void fx__android_clear_current(void *impl) {
    fx__egl_clear_current(&((android_impl *)impl)->egl);
}

fx_platform_error fx__android_swap_buffers(void *impl, void *native) {
    return fx__egl_swap(&((android_impl *)impl)->egl, ((android_window *)native)->context);
}

fx_platform_error fx__android_set_swap_interval(void *impl, void *native, int32_t interval) {
    return fx__egl_swap_interval(&((android_impl *)impl)->egl, ((android_window *)native)->context, interval);
}

fx_platform_gl_proc fx__android_get_proc_address(void *impl, void *native, const char *name) {
    (void)native;
    return fx__egl_proc(&((android_impl *)impl)->egl, name);
}

bool fx__android_gl_config(void *impl, void *native, fx_platform_gl_config *out) {
    (void)impl;
    return fx__egl_config(((android_window *)native)->context, out);
}

typedef struct vk_android_surface_info {
    uint32_t type;
    const void *next;
    uint32_t flags;
    ANativeWindow *window;
} vk_android_surface_info;

fx_platform_error fx__android_create_vulkan_surface(void *impl, void *native, uintptr_t instance, fx_platform_vk_get_instance_proc_addr get_proc,
                                                    const void *allocator, uint64_t *surface) {
    (void)impl, (void)native;
    typedef int32_t (*create_fn)(uintptr_t, const vk_android_surface_info *, const void *, uint64_t *);
    create_fn create = (create_fn)get_proc(instance, "vkCreateAndroidSurfaceKHR");
    if (!create || !fx__android.window) return FX_PLATFORM_UNAVAILABLE;
    vk_android_surface_info info = {1000008000, NULL, 0, fx__android.window};
    return create(instance, &info, allocator, surface) == 0 ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}
