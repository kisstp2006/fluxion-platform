/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* A Vulkan surface for a window: VK_KHR_win32_surface. */
#include "fluxion_platform_win_internal.h"

typedef struct vk_win32_surface_info {
    uint32_t type;
    const void *next;
    uint32_t flags;
    HINSTANCE hinstance;
    HWND hwnd;
} vk_win32_surface_info;

fx_platform_error fx__win_create_vulkan_surface(void *impl, void *native, uintptr_t instance, fx_platform_vk_get_instance_proc_addr get_proc,
                                                   const void *allocator, uint64_t *surface) {
    typedef int32_t (*create_fn)(uintptr_t, const vk_win32_surface_info *, const void *, uint64_t *);
    create_fn create = (create_fn)get_proc(instance, "vkCreateWin32SurfaceKHR");
    if (!create) return FX_PLATFORM_UNAVAILABLE;
    vk_win32_surface_info info = {1000009000, NULL, 0, ((win_impl *)impl)->instance, ((win_window *)native)->hwnd};
    return create(instance, &info, allocator, surface) == 0 ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}
