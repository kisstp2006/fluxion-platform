/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* OpenGL through EGL on a wl_egl_window (libwayland-egl, opened with the
 * first context), sized to the window as each frame is swapped. And a
 * Vulkan surface, VK_KHR_wayland_surface. */
#include "fluxion_platform_wayland_internal.h"

static const fx_dyn_field egl_window_fields[] = FX_CALL_FIELDS(WL_EGL);

fx_platform_error wl_attach_context(wl_impl *self, wl_window *win, const fx_platform_gl_config *gl, wl_window *share) {
    static const char *const names[] = {"libwayland-egl.so.1", "libwayland-egl.so"};
    if (share && !share->context) return FX_PLATFORM_UNAVAILABLE;
    if (!self->egl_window_tried)
        self->egl_window_tried = true, self->egl_window_lib = fx__bind(names, FX_COUNT(names), egl_window_fields, FX_COUNT(egl_window_fields), self->we.procs);
    void *config = NULL;
    fx_platform_error err = !self->egl_window_lib ? FX_PLATFORM_UNAVAILABLE : fx__egl_connect(&self->egl, self->display);
    if (!err) err = fx__egl_choose(&self->egl, gl, &config, NULL);
    if (err) return err;
    if (!(win->egl_window = self->we.wl_egl_window_create(win->surface, (int)FX_MAX(win->width, 1u), (int)FX_MAX(win->height, 1u))))
        return FX_PLATFORM_UNAVAILABLE;
    return fx__egl_create(&self->egl, config, win->egl_window, gl, share ? share->context : NULL, &win->context);
}

void wl_detach_context(wl_impl *self, wl_window *win) {
    fx__egl_destroy(&self->egl, win->context);
    if (win->egl_window) self->we.wl_egl_window_destroy(win->egl_window);
    win->context = NULL, win->egl_window = NULL;
}

void wl_egl_close(wl_impl *self) {
    fx__egl_close(&self->egl);
    fx_dyn_close(self->egl_window_lib);
}

fx_platform_error fx__wl_make_current(void *impl, void *native) {
    return fx__egl_make_current(&((wl_impl *)impl)->egl, ((wl_window *)native)->context);
}

void fx__wl_clear_current(void *impl) {
    fx__egl_clear_current(&((wl_impl *)impl)->egl);
}

/* Nothing is shown before the first configure is acknowledged: a frame before it is dropped. */
fx_platform_error fx__wl_swap_buffers(void *impl, void *native) {
    wl_impl *self = impl;
    wl_window *win = native;
    if (!win->context) return FX_PLATFORM_UNAVAILABLE;
    if (!win->configured && (self->w.wl_display_roundtrip(self->display), !win->configured)) return FX_PLATFORM_OK;
    self->we.wl_egl_window_resize(win->egl_window, (int)FX_MAX(win->width, 1u), (int)FX_MAX(win->height, 1u), 0, 0);
    return fx__egl_swap(&self->egl, win->context);
}

fx_platform_error fx__wl_set_swap_interval(void *impl, void *native, int32_t interval) {
    return fx__egl_swap_interval(&((wl_impl *)impl)->egl, ((wl_window *)native)->context, interval);
}

fx_platform_gl_proc fx__wl_get_proc_address(void *impl, void *native, const char *name) {
    (void)native;
    return fx__egl_proc(&((wl_impl *)impl)->egl, name);
}

bool fx__wl_gl_config(void *impl, void *native, fx_platform_gl_config *out) {
    (void)impl;
    return fx__egl_config(((wl_window *)native)->context, out);
}

typedef struct vk_wayland_surface_info {
    uint32_t type;
    const void *next;
    uint32_t flags;
    wl_display *display;
    wl_proxy *surface;
} vk_wayland_surface_info;

fx_platform_error fx__wl_create_vulkan_surface(void *impl, void *native, uintptr_t instance, fx_platform_vk_get_instance_proc_addr get_proc,
                                               const void *allocator, uint64_t *surface) {
    typedef int32_t (*create_fn)(uintptr_t, const vk_wayland_surface_info *, const void *, uint64_t *);
    create_fn create = (create_fn)get_proc(instance, "vkCreateWaylandSurfaceKHR");
    if (!create) return FX_PLATFORM_UNAVAILABLE;
    vk_wayland_surface_info info = {1000006000, NULL, 0, ((wl_impl *)impl)->display, ((wl_window *)native)->surface};
    return create(instance, &info, allocator, surface) == 0 ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}
