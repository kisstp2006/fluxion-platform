/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The one window: the activity's, sized by the system, whose surface comes
 * and goes as the program is sent away and brought back; its density, read
 * once and again when the configuration changes; the screen as a monitor; and
 * the edges the system draws over, as FluxionActivity reports them. */
#include "fluxion_platform_android_internal.h"

#include <android/configuration.h>

/* A double tap: the second within this long, this near. */
#define DOUBLE_TAP_MS 300
#define CARET_BLINK_MS 500

float android_read_density(void) {
    ANativeActivity *activity = android_activity();
    AConfiguration *config = activity && activity->assetManager ? AConfiguration_new() : NULL;
    if (!config) return 1;
    AConfiguration_fromAssetManager(config, activity->assetManager);
    int32_t density = AConfiguration_getDensity(config);
    AConfiguration_delete(config);
    return density == ACONFIGURATION_DENSITY_ANY || density == ACONFIGURATION_DENSITY_NONE ? 1 : (float)density / ACONFIGURATION_DENSITY_MEDIUM;
}

static void window_size(uint32_t *width, uint32_t *height) {
    *width = (uint32_t)FX_MAX(ANativeWindow_getWidth(fx__android.window), 0);
    *height = (uint32_t)FX_MAX(ANativeWindow_getHeight(fx__android.window), 0);
}

static void push_size(android_impl *self, fx_platform_event_kind kind) {
    fx_platform_event e = {.kind = kind, .window = self->win.id};
    e.size.width = self->win.width, e.size.height = self->win.height;
    fx__push(self->ctx, &e);
}

/* The surface given back: the window takes its size, and its context draws into it again. */
void android_surface_created(android_impl *self) {
    uint32_t width, height;
    window_size(&width, &height);
    if (!self->has_window) return;
    self->win.width = width, self->win.height = height;
    if (self->win.wants_gl) android_gl_attach(self);
    push_size(self, FX_PLATFORM_EVENT_SURFACE_CREATED);
}

void android_surface_resized(android_impl *self, bool redraw) {
    uint32_t width, height;
    if (!fx__android.window || !self->has_window) return;
    window_size(&width, &height);
    if (width && height && (width != self->win.width || height != self->win.height)) {
        self->win.width = width, self->win.height = height;
        push_size(self, FX_PLATFORM_EVENT_FRAMEBUFFER_RESIZE);
        push_size(self, FX_PLATFORM_EVENT_RESIZE);
    }
    if (redraw) android_push_window(self, FX_PLATFORM_EVENT_REFRESH);
}

/* The context outlives its surface, and what was made in it with it. */
void android_surface_lost(android_impl *self) {
    android_push_window(self, FX_PLATFORM_EVENT_SURFACE_LOST);
    android_gl_lose_surface(self);
}

void android_config_changed(android_impl *self) {
    float density = android_read_density();
    if (density == self->density) return;
    self->density = density;
    if (!self->has_window) return;
    fx_platform_event e = {.kind = FX_PLATFORM_EVENT_SCALE, .window = self->win.id};
    e.scale.x = e.scale.y = density;
    fx__push(self->ctx, &e);
}

fx_platform_error fx__android_create_window(void *impl, fx_platform_window id, const fx__window_desc *desc, void **out) {
    android_impl *self = impl;
    if (self->has_window || desc->gl_share) return FX_PLATFORM_UNAVAILABLE;
    self->win = (android_window){.id = id, .width = desc->width, .height = desc->height, .wants_gl = desc->gl != NULL};
    if (desc->gl) self->win.gl = *desc->gl;
    if (fx__android.window) window_size(&self->win.width, &self->win.height);
    self->has_window = true;
    if (self->win.wants_gl && fx__android.window) android_gl_attach(self);
    *out = &self->win;
    return FX_PLATFORM_OK;
}

void fx__android_destroy_window(void *impl, void *native) {
    (void)native;
    android_impl *self = impl;
    android_gl_destroy(self);
    self->has_window = false;
}

void fx__android_size(void *impl, void *native, uint32_t out[2]) {
    (void)impl;
    const android_window *win = native;
    out[0] = win->width, out[1] = win->height;
}

void fx__android_content_scale(void *impl, void *native, float out[2]) {
    (void)native;
    out[0] = out[1] = ((android_impl *)impl)->density;
}

bool fx__android_get_state(void *impl, void *native, fx__window_state which) {
    (void)native;
    return which == FX__MAXIMIZED || (which == FX__FOCUSED && ((android_impl *)impl)->focused);
}

fx_platform_insets fx__android_safe_area(void *impl, void *native) {
    (void)impl, (void)native;
    uint64_t packed = atomic_load(&fx__android.insets);
    return (fx_platform_insets){(uint32_t)(packed & 0xFFFF), (uint32_t)(packed >> 16 & 0xFFFF), (uint32_t)(packed >> 32 & 0xFFFF),
                                (uint32_t)(packed >> 48)};
}

uint32_t fx__android_double_click_time(void *impl) {
    (void)impl;
    return DOUBLE_TAP_MS;
}

uint32_t fx__android_caret_blink_time(void *impl) {
    (void)impl;
    return CARET_BLINK_MS;
}

/* The screen, as large as the window: the activity's is all the program sees of it. */
fx_platform_error fx__android_monitors(void *impl, fx__monitor_list *list) {
    android_impl *self = impl;
    uint32_t width, height;
    if (!fx__android.window) return FX_PLATFORM_OK;
    window_size(&width, &height);
    if (!width || !height) return FX_PLATFORM_OK;
    fx_platform_rect bounds = {0, 0, width, height};
    fx_platform_monitor m = {.name = "screen", .bounds = bounds, .work_area = bounds, .scale_x = self->density, .scale_y = self->density,
                             .current = {width, height, 0, 0}, .primary = true};
    return fx__monitor_push(list, &m) ? FX_PLATFORM_OK : FX_PLATFORM_OUT_OF_MEMORY;
}

ptrdiff_t fx__android_window_monitor(void *impl, void *native, const fx_platform_monitor *list, size_t count) {
    (void)impl, (void)native, (void)list;
    return count ? 0 : -1;
}

/* The window always fills the screen: there is nothing to change but a mode, which a phone keeps. */
fx_platform_error fx__android_set_fullscreen(void *impl, void *native, const fx_platform_fullscreen *wanted, const fx_platform_monitor *target) {
    (void)impl, (void)native, (void)target;
    return wanted->kind == FX_PLATFORM_EXCLUSIVE ? FX_PLATFORM_UNAVAILABLE : FX_PLATFORM_OK;
}

uintptr_t fx__android_native_handle(void *impl, void *native) {
    (void)impl, (void)native;
    return (uintptr_t)fx__android.window;
}
