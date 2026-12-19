/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The backend with no windowing system: it opens everywhere and makes no
 * windows. What it cannot do it does not name, and the context answers
 * UNAVAILABLE, or the usual value for a setting. */
#include "../fluxion_platform_internal.h"

static fx_platform_error none_open(fx_platform_context *ctx, void **impl) {
    *impl = ctx;
    return FX_PLATFORM_OK;
}

static void none_close(void *impl) {
    (void)impl;
}

static fx_platform_error none_create_window(void *impl, fx_platform_window id, const fx__window_desc *desc, void **native) {
    (void)impl, (void)id, (void)desc, (void)native;
    return FX_PLATFORM_UNAVAILABLE;
}

static void none_destroy_window(void *impl, void *native) {
    (void)impl, (void)native;
}

static fx_platform_error none_pump(void *impl) {
    (void)impl;
    return FX_PLATFORM_OK;
}

static void none_size(void *impl, void *native, uint32_t out[2]) {
    (void)impl, (void)native, (void)out;
}

static void none_scale(void *impl, void *native, float out[2]) {
    (void)impl, (void)native, (void)out;
}

static uintptr_t none_native(void *impl, void *native) {
    (void)impl, (void)native;
    return 0;
}

const fx__backend fx__none_backend = {
    .backend = FX_PLATFORM_BACKEND_NONE,
    .open = none_open,
    .close = none_close,
    .create_window = none_create_window,
    .destroy_window = none_destroy_window,
    .pump = none_pump,
    .size = none_size,
    .framebuffer_size = none_size,
    .content_scale = none_scale,
    .native_handle = none_native,
};
