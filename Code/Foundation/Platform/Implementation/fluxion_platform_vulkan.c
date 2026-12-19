/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* What Vulkan needs from the platform: the instance extensions, and a surface. */
#include "fluxion_platform_internal.h"

const char *const *fx_platform_vulkan_extensions(const fx_platform_context *ctx, size_t *count) {
    static const char *const win32[] = {"VK_KHR_surface", "VK_KHR_win32_surface"};
    static const char *const xlib[] = {"VK_KHR_surface", "VK_KHR_xlib_surface"};
    static const char *const wayland[] = {"VK_KHR_surface", "VK_KHR_wayland_surface"};
    static const char *const android[] = {"VK_KHR_surface", "VK_KHR_android_surface"};
    *count = 2;
    switch (ctx->vt->backend) {
    case FX_PLATFORM_BACKEND_WIN32: return win32;
    case FX_PLATFORM_BACKEND_X11: return xlib;
    case FX_PLATFORM_BACKEND_WAYLAND: return wayland;
    case FX_PLATFORM_BACKEND_ANDROID: return android;
    default: *count = 0; return NULL;
    }
}

fx_platform_error fx_platform_window_create_vulkan_surface(fx_platform_context *ctx, fx_platform_window w, uintptr_t instance,
                                                           fx_platform_vk_get_instance_proc_addr get_proc, const void *allocator, uint64_t *surface) {
    if (!get_proc) return FX_PLATFORM_UNAVAILABLE;
    WINDOW_CALL(create_vulkan_surface, instance, get_proc, allocator, surface);
}
