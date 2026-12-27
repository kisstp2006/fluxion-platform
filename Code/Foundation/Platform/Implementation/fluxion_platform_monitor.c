/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Monitors, their video modes (asked per monitor when first wanted) and
 * fullscreen. */
#include "fluxion_platform_internal.h"

void fx__forget_modes(fx_platform_context *ctx) {
    for (size_t i = 0; i < ctx->monitors.len; i++) free(ctx->modes[i].items);
    free(ctx->modes), free(ctx->modes_known);
    ctx->modes = NULL, ctx->modes_known = NULL;
}

fx_platform_error fx_platform_refresh_monitors(fx_platform_context *ctx) {
    fx__forget_modes(ctx);
    ctx->monitors.len = 0;
    ctx->monitors_known = true;
    fx_platform_error err = ctx->vt->monitors ? ctx->vt->monitors(ctx->impl, &ctx->monitors) : FX_PLATFORM_OK;
    if (ctx->monitors.len) {
        ctx->modes = calloc(ctx->monitors.len, sizeof *ctx->modes);
        ctx->modes_known = calloc(ctx->monitors.len, sizeof *ctx->modes_known);
        if (!ctx->modes || !ctx->modes_known) {
            fx__forget_modes(ctx);
            ctx->monitors.len = 0;
            return FX_PLATFORM_OUT_OF_MEMORY;
        }
    }
    return err;
}

const fx_platform_monitor *fx_platform_monitors(fx_platform_context *ctx, size_t *count) {
    if (!ctx->monitors_known) fx_platform_refresh_monitors(ctx);
    *count = ctx->monitors.len;
    return ctx->monitors.items;
}

const fx_platform_video_mode *fx_platform_monitor_modes(fx_platform_context *ctx, size_t monitor, size_t *count) {
    size_t n;
    const fx_platform_monitor *list = fx_platform_monitors(ctx, &n);
    *count = 0;
    if (monitor >= n) return NULL;
    if (!ctx->modes_known[monitor]) {
        ctx->modes_known[monitor] = true;
        if (ctx->vt->monitor_modes) ctx->vt->monitor_modes(ctx->impl, &list[monitor], &ctx->modes[monitor]);
        if (!ctx->modes[monitor].len) fx__mode_push(&ctx->modes[monitor], list[monitor].current);
    }
    *count = ctx->modes[monitor].len;
    return ctx->modes[monitor].items;
}

ptrdiff_t fx_platform_primary_monitor(fx_platform_context *ctx) {
    size_t n;
    const fx_platform_monitor *list = fx_platform_monitors(ctx, &n);
    for (size_t i = 0; i < n; i++)
        if (list[i].primary) return (ptrdiff_t)i;
    return n ? 0 : -1;
}

static bool rect_contains(fx_platform_rect r, int32_t x, int32_t y) {
    return x >= r.x && y >= r.y && (int64_t)x < (int64_t)r.x + r.width && (int64_t)y < (int64_t)r.y + r.height;
}

ptrdiff_t fx_platform_monitor_at(fx_platform_context *ctx, int32_t x, int32_t y) {
    size_t n;
    const fx_platform_monitor *list = fx_platform_monitors(ctx, &n);
    for (size_t i = 0; i < n; i++)
        if (rect_contains(list[i].bounds, x, y)) return (ptrdiff_t)i;
    return -1;
}

fx_platform_error fx_platform_window_set_fullscreen(fx_platform_context *ctx, fx_platform_window w, const fx_platform_fullscreen *wanted) {
    fx__entry *e = fx__entry_of(ctx, w);
    if (!e || !ctx->vt->set_fullscreen) return FX_PLATFORM_UNAVAILABLE;
    const fx_platform_monitor *target = NULL;
    if (wanted->kind != FX_PLATFORM_WINDOWED) {
        size_t n;
        const fx_platform_monitor *list = fx_platform_monitors(ctx, &n);
        if (wanted->monitor >= n) return FX_PLATFORM_UNAVAILABLE;
        target = &list[wanted->monitor];
    }
    fx_platform_error err = e->is_elsewhere ? FX_PLATFORM_OK : ctx->vt->set_fullscreen(ctx->impl, e->native, wanted, target);
    if (!err) fx__entry_of(ctx, w)->fullscreen = *wanted;
    return err;
}

fx_platform_fullscreen fx_platform_window_fullscreen(const fx_platform_context *ctx, fx_platform_window w) {
    fx__entry *e = fx__entry_of(ctx, w);
    return e ? e->fullscreen : (fx_platform_fullscreen){0};
}

ptrdiff_t fx_platform_window_monitor(fx_platform_context *ctx, fx_platform_window w) {
    fx__entry *e = fx__entry_of(ctx, w);
    if (!e) return -1;
    size_t n;
    const fx_platform_monitor *list = fx_platform_monitors(ctx, &n);
    if (!n) return -1;
    ptrdiff_t at = ctx->vt->window_monitor ? ctx->vt->window_monitor(ctx->impl, e->native, list, n) : -1;
    return at >= 0 ? at : fx_platform_primary_monitor(ctx);
}
