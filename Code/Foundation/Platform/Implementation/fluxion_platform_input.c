/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Polled input, kept from the events of each pump, and the user's settings
 * for it. */
#include "fluxion_platform_internal.h"

void fx__clear_input(fx_platform_context *ctx) {
    memset(ctx->down, 0, sizeof ctx->down), memset(ctx->latched, 0, sizeof ctx->latched);
    memset(ctx->buttons_down, 0, sizeof ctx->buttons_down), memset(ctx->buttons_latched, 0, sizeof ctx->buttons_latched);
    ctx->mods = 0;
}

void fx__apply_input(fx_platform_context *ctx, const fx_platform_event *e) {
    switch (e->kind) {
    case FX_PLATFORM_EVENT_KEY: {
        ctx->mods = e->key.mods;
        int k = e->key.key;
        if (k < 0 || k > FX_PLATFORM_KEY_LAST) return;
        if (e->key.action == FX_PLATFORM_PRESS) ctx->down[k] = ctx->latched[k] = true;
        else ctx->down[k] = e->key.action == FX_PLATFORM_REPEAT;
        break;
    }
    case FX_PLATFORM_EVENT_MOUSE_BUTTON: {
        ctx->mods = e->button.mods, ctx->cursor_x = e->button.x, ctx->cursor_y = e->button.y;
        unsigned b = e->button.button;
        if (b > FX_PLATFORM_MOUSE_LAST) return;
        if (e->button.action != FX_PLATFORM_RELEASE) ctx->buttons_down[b] = ctx->buttons_latched[b] = true;
        else ctx->buttons_down[b] = false;
        break;
    }
    case FX_PLATFORM_EVENT_CURSOR: ctx->cursor_x = e->cursor.x, ctx->cursor_y = e->cursor.y; break;
    case FX_PLATFORM_EVENT_SCROLL: ctx->mods = e->scroll.mods; break;
    case FX_PLATFORM_EVENT_FOCUS: if (!e->state.value) fx__clear_input(ctx); break;
    default: break;
    }
}

bool fx_platform_key_down(fx_platform_context *ctx, fx_platform_key key) {
    if ((int)key < 0 || key > FX_PLATFORM_KEY_LAST) return false;
    if (ctx->down[key]) return true;
    if (ctx->sticky && ctx->latched[key]) return ctx->latched[key] = false, true;
    return false;
}

bool fx_platform_mouse_down(fx_platform_context *ctx, fx_platform_mouse_button button) {
    if ((unsigned)button > FX_PLATFORM_MOUSE_LAST) return false;
    if (ctx->buttons_down[button]) return true;
    if (ctx->sticky && ctx->buttons_latched[button]) return ctx->buttons_latched[button] = false, true;
    return false;
}

void fx_platform_cursor_pos(const fx_platform_context *ctx, double *x, double *y) {
    if (x) *x = ctx->cursor_x;
    if (y) *y = ctx->cursor_y;
}

uint32_t fx_platform_mods(const fx_platform_context *ctx) {
    return ctx->mods;
}

void fx_platform_set_sticky_keys(fx_platform_context *ctx, bool on) {
    ctx->sticky = on;
}

fx_platform_scroll_lines fx_platform_scroll_lines_get(fx_platform_context *ctx) {
    return ctx->vt->scroll_lines ? ctx->vt->scroll_lines(ctx->impl) : (fx_platform_scroll_lines){3, 3, false};
}

uint32_t fx_platform_double_click_time(fx_platform_context *ctx) {
    return ctx->vt->double_click_time ? ctx->vt->double_click_time(ctx->impl) : 400;
}

uint32_t fx_platform_caret_blink_time(fx_platform_context *ctx) {
    return ctx->vt->caret_blink_time ? ctx->vt->caret_blink_time(ctx->impl) : 530;
}

fx_platform_error fx_platform_set_keep_awake(fx_platform_context *ctx, bool on) {
    if (!ctx->vt->set_keep_awake) return FX_PLATFORM_UNAVAILABLE;
    fx_platform_error err = ctx->vt->set_keep_awake(ctx->impl, on);
    if (!err) ctx->keep_awake = on;
    return err;
}

bool fx_platform_keep_awake(const fx_platform_context *ctx) {
    return ctx->keep_awake;
}

bool fx__clicks_press(fx__clicks *c, fx_platform_window window, int button, double x, double y, uint32_t time_ms, uint32_t limit_ms, double distance) {
    bool twice = c->button == button && c->window == window && time_ms - c->time_ms <= limit_ms && x - c->x <= distance && c->x - x <= distance &&
                 y - c->y <= distance && c->y - y <= distance;
    *c = twice ? (fx__clicks){.button = -1} : (fx__clicks){window, button, time_ms, x, y};
    return twice;
}

void fx__clicks_release(fx__clicks *c, int button, uint32_t time_ms) {
    if (c->button == button) c->time_ms = time_ms;
}
