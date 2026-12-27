/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The pointer over a window, and the images of cursors and icons. */
#include "fluxion_platform_internal.h"

fx_platform_error fx_platform_window_set_cursor_mode(fx_platform_context *ctx, fx_platform_window w, fx_platform_cursor_mode mode) {
    fx__entry *there = fx__entry_of(ctx, w);
    if (there && there->is_elsewhere) return there->cursor_mode = mode, FX_PLATFORM_OK;
    REMEMBERED(set_cursor_mode, cursor_mode, mode);
}
bool fx_platform_window_raw_mouse_motion(const fx_platform_context *ctx, fx_platform_window w) { fx__entry *e = fx__entry_of(ctx, w); return e && e->raw_motion; }

fx_platform_cursor_mode fx_platform_window_cursor_mode(const fx_platform_context *ctx, fx_platform_window w) {
    fx__entry *e = fx__entry_of(ctx, w);
    return e ? e->cursor_mode : FX_PLATFORM_CURSOR_NORMAL;
}

bool fx_platform_window_set_raw_mouse_motion(fx_platform_context *ctx, fx_platform_window w, bool on) {
    fx__entry *e = fx__entry_of(ctx, w);
    if (!e || !ctx->vt->set_raw_mouse_motion) return false;
    if (e->is_elsewhere) return e->raw_motion = on;
    bool granted = ctx->vt->set_raw_mouse_motion(ctx->impl, e->native, on);
    return e->raw_motion = granted && on;
}

fx_platform_error fx_platform_window_set_cursor_pos(fx_platform_context *ctx, fx_platform_window w, double x, double y) {
    fx__entry *there = fx__entry_of(ctx, w);
    if (there && there->is_elsewhere) return FX_PLATFORM_OK;
    WINDOW_CALL(set_cursor_pos, x, y);
}

fx_platform_error fx_platform_window_set_cursor_shape(fx_platform_context *ctx, fx_platform_window w, fx_platform_cursor_shape shape) {
    REMEMBERED(set_cursor_shape, cursor_shape, shape);
}

fx_platform_cursor_shape fx_platform_window_cursor_shape(const fx_platform_context *ctx, fx_platform_window w) {
    fx__entry *e = fx__entry_of(ctx, w);
    return e ? e->cursor_shape : FX_PLATFORM_CURSOR_ARROW;
}

static bool image_valid(const fx_platform_image *image, bool cursor) {
    return image->pixels && image->width && image->height && image->width <= 256 && image->height <= 256 &&
           (!cursor || (image->hot_x < image->width && image->hot_y < image->height));
}

fx_platform_error fx_platform_window_set_cursor_image(fx_platform_context *ctx, fx_platform_window w, const fx_platform_image *image) {
    if (image && !image_valid(image, true)) return FX_PLATFORM_UNAVAILABLE;
    WINDOW_CALL(set_cursor_image, image);
}

fx_platform_error fx_platform_window_set_icon(fx_platform_context *ctx, fx_platform_window w, const fx_platform_image *images, size_t count) {
    for (size_t i = 0; i < count; i++)
        if (!image_valid(&images[i], false)) return FX_PLATFORM_UNAVAILABLE;
    WINDOW_CALL(set_icon, images, count);
}

bool fx_platform_program_icon(const fx_platform_context *ctx) {
    return ctx->vt->program_icon && ctx->vt->program_icon(ctx->impl);
}
