/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* A window whose picture another program shows: its own is off the screen, and
 * the calls of the other files ask here, or keep what was asked, for as long. */
#include "fluxion_platform_internal.h"

#include <math.h>

void fx__elsewhere_size(const fx__entry *e, uint32_t out[2]) {
    out[0] = (uint32_t)lroundf((float)e->where.width / e->where.scale), out[1] = (uint32_t)lroundf((float)e->where.height / e->where.scale);
}

/* What a program knows of where its window stands. */
typedef struct standing {
    uint32_t size[2], pixels[2];
    float scale[2];
    bool focused;
} standing;

static standing standing_of(fx_platform_context *ctx, fx_platform_window w) {
    standing s;
    fx_platform_window_size(ctx, w, &s.size[0], &s.size[1]);
    fx_platform_window_framebuffer_size(ctx, w, &s.pixels[0], &s.pixels[1]);
    fx_platform_window_content_scale(ctx, w, &s.scale[0], &s.scale[1]);
    s.focused = fx_platform_window_is_focused(ctx, w);
    return s;
}

/* Says by events what is otherwise than it was. */
static void tell(fx_platform_context *ctx, fx_platform_window w, const standing *was) {
    standing now = standing_of(ctx, w);
    if (now.scale[0] != was->scale[0] || now.scale[1] != was->scale[1])
        fx__queue(ctx, &(fx_platform_event){.kind = FX_PLATFORM_EVENT_SCALE, .window = w, .scale = {now.scale[0], now.scale[1]}});
    if (now.size[0] != was->size[0] || now.size[1] != was->size[1])
        fx__queue(ctx, &(fx_platform_event){.kind = FX_PLATFORM_EVENT_RESIZE, .window = w, .size = {now.size[0], now.size[1]}});
    if (now.pixels[0] != was->pixels[0] || now.pixels[1] != was->pixels[1])
        fx__queue(ctx, &(fx_platform_event){.kind = FX_PLATFORM_EVENT_FRAMEBUFFER_RESIZE, .window = w, .size = {now.pixels[0], now.pixels[1]}});
    if (now.focused != was->focused) fx__queue(ctx, &(fx_platform_event){.kind = FX_PLATFORM_EVENT_FOCUS, .window = w, .state = {now.focused}});
}

/* The pointer is let go, and the monitor's mode is its own again. */
static void leave_the_screen(fx_platform_context *ctx, fx__entry *e) {
    const fx__backend *vt = ctx->vt;
    if (e->cursor_mode != FX_PLATFORM_CURSOR_NORMAL && vt->set_cursor_mode) vt->set_cursor_mode(ctx->impl, e->native, FX_PLATFORM_CURSOR_NORMAL);
    if (e->fullscreen.kind != FX_PLATFORM_WINDOWED && vt->set_fullscreen) vt->set_fullscreen(ctx->impl, e->native, &(fx_platform_fullscreen){0}, NULL);
    e->maximized = vt->get_state && vt->get_state(ctx->impl, e->native, FX__MAXIMIZED);
    vt->set_visible(ctx->impl, e->native, false);
}

static void come_back(fx_platform_context *ctx, fx__entry *e) {
    const fx__backend *vt = ctx->vt;
    if (e->shown) {
        vt->set_visible(ctx->impl, e->native, true);
        if (vt->get_state && vt->set_state && vt->get_state(ctx->impl, e->native, FX__MAXIMIZED) != e->maximized)
            vt->set_state(ctx->impl, e->native, e->maximized ? FX__MAXIMIZED : FX__RESTORED);
        fx_platform_fullscreen wanted = e->fullscreen;
        if (wanted.kind != FX_PLATFORM_WINDOWED && fx_platform_window_set_fullscreen(ctx, e->id, &wanted)) e->fullscreen = (fx_platform_fullscreen){0};
    }
    if (vt->set_raw_mouse_motion) e->raw_motion = vt->set_raw_mouse_motion(ctx->impl, e->native, e->raw_motion) && e->raw_motion;
    if (e->cursor_mode != FX_PLATFORM_CURSOR_NORMAL && vt->set_cursor_mode) vt->set_cursor_mode(ctx->impl, e->native, e->cursor_mode);
}

fx_platform_error fx_platform_window_show_elsewhere(fx_platform_context *ctx, fx_platform_window w, const fx_platform_elsewhere *where) {
    fx__entry *e = fx__entry_of(ctx, w);
    if (!e || !ctx->vt->set_visible || (where && (!where->width || !where->height || where->scale < 0))) return FX_PLATFORM_UNAVAILABLE;
    if (!where && !e->is_elsewhere) return FX_PLATFORM_OK;
    standing was = standing_of(ctx, w);
    if (!where) {
        e->is_elsewhere = false;
        come_back(ctx, e);
    } else {
        bool leaves = !e->is_elsewhere;
        /* From here on nothing the system says of it is heard. */
        e->is_elsewhere = true;
        if (leaves) leave_the_screen(ctx, e);
        e->where = *where;
        if (!e->where.scale) e->where.scale = 1;
    }
    tell(ctx, w, &was);
    return FX_PLATFORM_OK;
}

bool fx_platform_window_is_elsewhere(const fx_platform_context *ctx, fx_platform_window w, fx_platform_elsewhere *where) {
    fx__entry *e = fx__entry_of(ctx, w);
    bool is = e && e->is_elsewhere;
    if (where) *where = is ? e->where : (fx_platform_elsewhere){0};
    return is;
}

fx_platform_error fx_platform_window_send(fx_platform_context *ctx, fx_platform_window w, const fx_platform_event *e) {
    if (!fx_platform_window_is_elsewhere(ctx, w, NULL)) return FX_PLATFORM_UNAVAILABLE;
    switch (e->kind) {
    case FX_PLATFORM_EVENT_CLOSE: case FX_PLATFORM_EVENT_CURSOR_ENTER: case FX_PLATFORM_EVENT_KEY: case FX_PLATFORM_EVENT_CHAR:
    case FX_PLATFORM_EVENT_MOUSE_BUTTON: case FX_PLATFORM_EVENT_CURSOR: case FX_PLATFORM_EVENT_SCROLL: case FX_PLATFORM_EVENT_TOUCH: break;
    default: return FX_PLATFORM_UNAVAILABLE;
    }
    fx_platform_event heard = *e;
    heard.window = w;
    fx__queue(ctx, &heard);
    return FX_PLATFORM_OK;
}
