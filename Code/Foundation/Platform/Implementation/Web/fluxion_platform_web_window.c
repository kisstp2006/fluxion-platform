/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* A window is a canvas, found in the page or made in it, sized in CSS
 * pixels with a drawing buffer of its own; its title is the page's. Its
 * context is WebGL - OpenGL ES 2.0 as WebGL 1, 3.0 as WebGL 2 - drawn with
 * through the program's own WebGL glue, presented by the browser at the end
 * of each frame and lost and given back as the browser decides. */
#include "fluxion_platform_web_internal.h"

#include <math.h>

enum { WINDOW_RESIZABLE = 1, WINDOW_DECORATED = 2, WINDOW_VISIBLE = 4, WINDOW_MAXIMIZED = 8 };
enum { CONTEXT_DEPTH = 1, CONTEXT_STENCIL = 2, CONTEXT_ANTIALIAS = 4 };

uint32_t web_css_pixels(double value) {
    return value > 0 ? (uint32_t)lround(FX_MIN(value, (double)UINT32_MAX)) : 0;
}

static int32_t css_offset(double value) {
    return isnan(value) ? 0 : (int32_t)lround(FX_MIN(FX_MAX(value, (double)INT32_MIN), (double)INT32_MAX));
}

static uint8_t bits(uint32_t v) {
    return (uint8_t)FX_MIN(v, 255u);
}

fx_platform_error fx__web_create_window(void *impl, fx_platform_window id, const fx__window_desc *desc, void **out) {
    web_impl *self = impl;
    const fx_platform_gl_config *gl = desc->gl;
    uint32_t version = 0, gl_flags = 0;
    if (desc->gl_share) return FX_PLATFORM_UNAVAILABLE;
    if (gl) {
        if (gl->api != FX_PLATFORM_OPENGL_ES || !((gl->major == 2) || (gl->major == 3 && gl->minor == 0))) return FX_PLATFORM_UNAVAILABLE;
        version = gl->major == 2 ? 1 : 2;
        gl_flags = (gl->depth_bits ? CONTEXT_DEPTH : 0) | (gl->stencil_bits ? CONTEXT_STENCIL : 0) | (gl->samples ? CONTEXT_ANTIALIAS : 0);
    }
    web_window *win = malloc(sizeof *win);
    if (!win || !GROW(self->windows, self->window_cap, self->window_len + 1)) return free(win), FX_PLATFORM_OUT_OF_MEMORY;
    uint32_t flags = (desc->resizable ? WINDOW_RESIZABLE : 0) | (desc->decorated ? WINDOW_DECORATED : 0) | (desc->visible ? WINDOW_VISIBLE : 0) |
                     (desc->maximized ? WINDOW_MAXIMIZED : 0);
    web_window_info info = {.scale = 1};
    const char *title = desc->title ? desc->title : "";
    uint32_t handle = web_create_window(id, title, (uint32_t)strlen(title), desc->width, desc->height, flags, version, gl_flags, &info);
    if (!handle || (version && !info.gl_version)) {
        if (handle) web_destroy_window(handle);
        free(win);
        return handle ? FX_PLATFORM_UNAVAILABLE : FX_PLATFORM_WINDOW_CREATION_FAILED;
    }
    *win = (web_window){id, handle, web_css_pixels(info.width), web_css_pixels(info.height), info.fb_width, info.fb_height,
                        info.scale > 0 ? (float)info.scale : 1, version != 0, false, {0}};
    if (version)
        win->gl = (fx_platform_gl_config){FX_PLATFORM_OPENGL_ES, info.gl_version >= 2 ? 3 : 2, 0, FX_PLATFORM_GL_ANY, bits(info.red_bits),
                                          bits(info.green_bits), bits(info.blue_bits), bits(info.alpha_bits), bits(info.depth_bits),
                                          bits(info.stencil_bits), bits(info.samples), false, true, false, false};
    self->windows[self->window_len++] = win;
    *out = win;
    return FX_PLATFORM_OK;
}

void fx__web_destroy_window(void *impl, void *native) {
    web_impl *self = impl;
    web_window *win = native;
    web_destroy_window(win->handle);
    for (size_t i = 0; i < self->window_len; i++)
        if (self->windows[i] == win) self->windows[i] = self->windows[--self->window_len];
    free(win);
}

fx_platform_error fx__web_set_title(void *impl, void *native, const char *title) {
    (void)impl;
    web_set_title(((web_window *)native)->handle, title, (uint32_t)strlen(title));
    return FX_PLATFORM_OK;
}

void fx__web_set_visible(void *impl, void *native, bool visible) {
    (void)impl;
    web_set_visible(((web_window *)native)->handle, visible);
}

void fx__web_size(void *impl, void *native, uint32_t out[2]) {
    (void)impl;
    out[0] = ((web_window *)native)->width, out[1] = ((web_window *)native)->height;
}

void fx__web_framebuffer_size(void *impl, void *native, uint32_t out[2]) {
    (void)impl;
    out[0] = ((web_window *)native)->fb_width, out[1] = ((web_window *)native)->fb_height;
}

void fx__web_content_scale(void *impl, void *native, float out[2]) {
    (void)impl;
    out[0] = out[1] = ((web_window *)native)->scale;
}

fx_platform_error fx__web_set_size(void *impl, void *native, uint32_t width, uint32_t height) {
    (void)impl;
    web_set_size(((web_window *)native)->handle, width, height);
    return FX_PLATFORM_OK;
}

fx_platform_error fx__web_set_state(void *impl, void *native, fx__window_state wanted) {
    (void)impl;
    return web_set_state(((web_window *)native)->handle, (uint32_t)wanted) ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}

bool fx__web_get_state(void *impl, void *native, fx__window_state which) {
    (void)impl;
    return web_get_state(((web_window *)native)->handle, (uint32_t)which) != 0;
}

fx_platform_error fx__web_set_size_limits(void *impl, void *native, fx__size_limits l) {
    (void)impl;
    web_set_size_limits(((web_window *)native)->handle, l.min_width, l.min_height, l.max_width, l.max_height);
    return FX_PLATFORM_OK;
}

fx_platform_error fx__web_set_opacity(void *impl, void *native, float opacity) {
    (void)impl;
    web_set_opacity(((web_window *)native)->handle, FX_MIN(FX_MAX(opacity, 0.0f), 1.0f));
    return FX_PLATFORM_OK;
}

fx_platform_error fx__web_set_cursor_mode(void *impl, void *native, fx_platform_cursor_mode mode) {
    (void)impl;
    return web_set_cursor_mode(((web_window *)native)->handle, (uint32_t)mode) ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}

bool fx__web_set_raw_mouse_motion(void *impl, void *native, bool on) {
    (void)impl;
    return web_set_raw_mouse_motion(((web_window *)native)->handle, on) != 0;
}

fx_platform_error fx__web_set_cursor_shape(void *impl, void *native, fx_platform_cursor_shape shape) {
    (void)impl;
    return web_set_cursor_shape(((web_window *)native)->handle, (uint32_t)shape) ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}

fx_platform_error fx__web_set_cursor_image(void *impl, void *native, const fx_platform_image *i) {
    (void)impl;
    uint32_t handle = ((web_window *)native)->handle;
    if (!i) return web_set_cursor_image(handle, NULL, 0, 0, 0, 0, 0), FX_PLATFORM_OK;
    return web_set_cursor_image(handle, i->pixels, i->width * i->height * 4, i->width, i->height, i->hot_x, i->hot_y) ? FX_PLATFORM_OK
                                                                                                                     : FX_PLATFORM_UNAVAILABLE;
}

/* The tab's icon: the largest given, which the browser scales. */
fx_platform_error fx__web_set_icon(void *impl, void *native, const fx_platform_image *images, size_t count) {
    (void)impl;
    const fx_platform_image *best = NULL;
    for (size_t i = 0; i < count; i++)
        if (!best || images[i].width * images[i].height > best->width * best->height) best = &images[i];
    uint32_t handle = ((web_window *)native)->handle;
    if (!best) return web_set_icon(handle, NULL, 0, 0, 0), FX_PLATFORM_OK;
    return web_set_icon(handle, best->pixels, best->width * best->height * 4, best->width, best->height) ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}

fx_platform_insets fx__web_safe_area(void *impl, void *native) {
    (void)impl;
    uint32_t edges[4] = {0};
    web_safe_area(((web_window *)native)->handle, edges);
    return (fx_platform_insets){edges[0], edges[1], edges[2], edges[3]};
}

uint32_t fx__web_double_click_time(void *impl) {
    (void)impl;
    return 400;
}

uint32_t fx__web_caret_blink_time(void *impl) {
    (void)impl;
    return 530;
}

fx_platform_error fx__web_monitors(void *impl, fx__monitor_list *list) {
    (void)impl;
    web_monitor_info info = {.scale = 1};
    if (!web_monitor(&info)) return FX_PLATFORM_OK;
    float scale = info.scale > 0 ? (float)info.scale : 1;
    fx_platform_monitor m = {
        .name = "screen",
        .bounds = {css_offset(info.left), css_offset(info.top), web_css_pixels(info.width), web_css_pixels(info.height)},
        .work_area = {css_offset(info.avail_left), css_offset(info.avail_top), web_css_pixels(info.avail_width), web_css_pixels(info.avail_height)},
        .scale_x = scale,
        .scale_y = scale,
        .current = {web_css_pixels(info.width * info.scale), web_css_pixels(info.height * info.scale), info.color_depth, info.refresh_hz},
        .primary = true,
    };
    return fx__monitor_push(list, &m) ? FX_PLATFORM_OK : FX_PLATFORM_OUT_OF_MEMORY;
}

ptrdiff_t fx__web_window_monitor(void *impl, void *native, const fx_platform_monitor *list, size_t count) {
    (void)impl, (void)native, (void)list;
    return count ? 0 : -1;
}

fx_platform_error fx__web_set_fullscreen(void *impl, void *native, const fx_platform_fullscreen *wanted, const fx_platform_monitor *target) {
    (void)impl, (void)target;
    uint32_t handle = ((web_window *)native)->handle;
    if (wanted->kind == FX_PLATFORM_EXCLUSIVE) return FX_PLATFORM_UNAVAILABLE;
    uint32_t done = web_set_fullscreen(handle, wanted->kind == FX_PLATFORM_BORDERLESS);
    return done || wanted->kind == FX_PLATFORM_WINDOWED ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}

uintptr_t fx__web_native_handle(void *impl, void *native) {
    (void)impl;
    return ((web_window *)native)->handle;
}

/* The program's WebGL glue draws: here a context is only there or lost. */
static fx_platform_error usable(const web_window *win) {
    return win->has_gl && !win->context_lost ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}

fx_platform_error fx__web_make_current(void *impl, void *native) {
    (void)impl;
    return usable(native);
}

/* The browser presents at the end of the frame. */
fx_platform_error fx__web_swap_buffers(void *impl, void *native) {
    (void)impl;
    return usable(native);
}

/* Every animation frame, which is all a page has. */
fx_platform_error fx__web_set_swap_interval(void *impl, void *native, int32_t interval) {
    (void)impl;
    return !usable(native) && interval == 1 ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}

bool fx__web_gl_config(void *impl, void *native, fx_platform_gl_config *out) {
    (void)impl;
    const web_window *win = native;
    if (usable(win)) return false;
    *out = win->gl;
    return true;
}
