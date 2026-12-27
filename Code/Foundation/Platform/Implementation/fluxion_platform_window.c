/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Windows: making them, their size, place, state and frame. */
#include "fluxion_platform_internal.h"

fx__entry *fx__entry_of(const fx_platform_context *ctx, fx_platform_window w) {
    for (size_t i = 0; i < ctx->window_len; i++)
        if (ctx->windows[i].id == w) return &ctx->windows[i];
    return NULL;
}

fx_platform_gl_config fx_platform_gl_config_default(void) {
    return (fx_platform_gl_config){
        .api = FX_PLATFORM_OPENGL, .major = 3, .minor = 3, .profile = FX_PLATFORM_GL_CORE,
        .red_bits = 8, .green_bits = 8, .blue_bits = 8, .alpha_bits = 8, .depth_bits = 24, .stencil_bits = 8,
        .double_buffer = true,
    };
}

fx_platform_window_desc fx_platform_window_desc_default(void) {
    return (fx_platform_window_desc){.title = "fluxion", .width = 1280, .height = 720, .resizable = true, .decorated = true, .visible = true};
}

fx_platform_error fx_platform_window_create(fx_platform_context *ctx, const fx_platform_window_desc *desc, fx_platform_window *out) {
    fx_platform_window_desc d = desc ? *desc : fx_platform_window_desc_default();
    if (!d.title) d.title = "";
    if (!fx__utf8_valid(d.title, strlen(d.title))) return FX_PLATFORM_UNAVAILABLE;
    void *share = NULL;
    if (d.share_gl_with) {
        fx__entry *other = fx__entry_of(ctx, d.share_gl_with);
        if (!other) return FX_PLATFORM_UNAVAILABLE;
        share = other->native;
    }
    if (!GROW(ctx->windows, ctx->window_cap, ctx->window_len + 1)) return FX_PLATFORM_OUT_OF_MEMORY;
    fx_platform_window id = ctx->next_id;
    fx__window_desc wd = {d.title, d.width, d.height, d.resizable, d.decorated, d.visible, d.maximized, d.gl, share};
    void *native;
    fx_platform_error err = ctx->vt->create_window(ctx->impl, id, &wd, &native);
    if (err) return err;
    ctx->windows[ctx->window_len++] = (fx__entry){.id = id, .native = native, .decorated = d.decorated, .resizable = d.resizable, .shown = d.visible};
    ctx->next_id++;
    if (out) *out = id;
    return FX_PLATFORM_OK;
}

void fx_platform_window_destroy(fx_platform_context *ctx, fx_platform_window w) {
    fx__entry *e = fx__entry_of(ctx, w);
    if (!e) return;
    void *native = e->native;
    *e = ctx->windows[--ctx->window_len];
    ctx->vt->destroy_window(ctx->impl, native);
}

bool fx_platform_window_alive(const fx_platform_context *ctx, fx_platform_window w) {
    return fx__entry_of(ctx, w) != NULL;
}

size_t fx_platform_window_count(const fx_platform_context *ctx) {
    return ctx->window_len;
}

bool fx_platform_window_should_close(const fx_platform_context *ctx, fx_platform_window w) {
    fx__entry *e = fx__entry_of(ctx, w);
    return !e || e->should_close;
}

void fx_platform_window_set_should_close(fx_platform_context *ctx, fx_platform_window w, bool value) {
    fx__entry *e = fx__entry_of(ctx, w);
    if (e) e->should_close = value;
}

fx_platform_error fx_platform_window_set_title(fx_platform_context *ctx, fx_platform_window w, const char *title) {
    if (!title || !fx__utf8_valid(title, strlen(title))) return FX_PLATFORM_UNAVAILABLE;
    WINDOW_CALL(set_title, title);
}

static void set_shown(fx_platform_context *ctx, fx_platform_window w, bool shown) {
    fx__entry *e = fx__entry_of(ctx, w);
    if (!e) return;
    e->shown = shown;
    if (!e->is_elsewhere && ctx->vt->set_visible) ctx->vt->set_visible(ctx->impl, e->native, shown);
}

void fx_platform_window_show(fx_platform_context *ctx, fx_platform_window w) { set_shown(ctx, w, true); }
void fx_platform_window_hide(fx_platform_context *ctx, fx_platform_window w) { set_shown(ctx, w, false); }

void fx_platform_window_size(fx_platform_context *ctx, fx_platform_window w, uint32_t *width, uint32_t *height) {
    uint32_t s[2] = {0, 0};
    fx__entry *e = fx__entry_of(ctx, w);
    if (e && e->is_elsewhere) fx__elsewhere_size(e, s);
    else if (e) ctx->vt->size(ctx->impl, e->native, s);
    if (width) *width = s[0];
    if (height) *height = s[1];
}

void fx_platform_window_framebuffer_size(fx_platform_context *ctx, fx_platform_window w, uint32_t *width, uint32_t *height) {
    uint32_t s[2] = {0, 0};
    fx__entry *e = fx__entry_of(ctx, w);
    if (e && e->is_elsewhere) s[0] = e->where.width, s[1] = e->where.height;
    else if (e) ctx->vt->framebuffer_size(ctx->impl, e->native, s);
    if (width) *width = s[0];
    if (height) *height = s[1];
}

void fx_platform_window_content_scale(fx_platform_context *ctx, fx_platform_window w, float *x, float *y) {
    float s[2] = {1, 1};
    fx__entry *e = fx__entry_of(ctx, w);
    if (e && e->is_elsewhere) s[0] = s[1] = e->where.scale;
    else if (e) ctx->vt->content_scale(ctx->impl, e->native, s);
    if (x) *x = s[0];
    if (y) *y = s[1];
}

void fx_platform_window_position(fx_platform_context *ctx, fx_platform_window w, int32_t *x, int32_t *y) {
    int32_t s[2] = {0, 0};
    fx__entry *e = fx__entry_of(ctx, w);
    if (e && ctx->vt->position) ctx->vt->position(ctx->impl, e->native, s);
    if (x) *x = s[0];
    if (y) *y = s[1];
}

fx_platform_error fx_platform_window_set_position(fx_platform_context *ctx, fx_platform_window w, int32_t x, int32_t y) {
    WINDOW_CALL(set_position, x, y);
}

fx_platform_error fx_platform_window_set_size(fx_platform_context *ctx, fx_platform_window w, uint32_t width, uint32_t height) {
    WINDOW_CALL(set_size, width, height);
}

static fx_platform_error set_state(fx_platform_context *ctx, fx_platform_window w, fx__window_state wanted) {
    fx__entry *e = fx__entry_of(ctx, w);
    if (!e || !ctx->vt->set_state) return FX_PLATFORM_UNAVAILABLE;
    if (e->is_elsewhere) {
        if (wanted == FX__MAXIMIZED || wanted == FX__RESTORED) e->maximized = wanted == FX__MAXIMIZED;
        return FX_PLATFORM_OK;
    }
    return ctx->vt->set_state(ctx->impl, e->native, wanted);
}

fx_platform_error fx_platform_window_iconify(fx_platform_context *ctx, fx_platform_window w) { return set_state(ctx, w, FX__ICONIFIED); }
fx_platform_error fx_platform_window_maximize(fx_platform_context *ctx, fx_platform_window w) { return set_state(ctx, w, FX__MAXIMIZED); }
fx_platform_error fx_platform_window_restore(fx_platform_context *ctx, fx_platform_window w) { return set_state(ctx, w, FX__RESTORED); }
fx_platform_error fx_platform_window_focus(fx_platform_context *ctx, fx_platform_window w) { return set_state(ctx, w, FX__FOCUSED); }
fx_platform_error fx_platform_window_request_attention(fx_platform_context *ctx, fx_platform_window w) { return set_state(ctx, w, FX__ATTENTION); }

static bool get_state(fx_platform_context *ctx, fx_platform_window w, fx__window_state which) {
    fx__entry *e = fx__entry_of(ctx, w);
    if (e && e->is_elsewhere) return which == FX__MAXIMIZED ? e->maximized : which == FX__FOCUSED && e->where.focused;
    return e && ctx->vt->get_state && ctx->vt->get_state(ctx->impl, e->native, which);
}

bool fx_platform_window_is_iconified(fx_platform_context *ctx, fx_platform_window w) { return get_state(ctx, w, FX__ICONIFIED); }
bool fx_platform_window_is_maximized(fx_platform_context *ctx, fx_platform_window w) { return get_state(ctx, w, FX__MAXIMIZED); }
bool fx_platform_window_is_focused(fx_platform_context *ctx, fx_platform_window w) { return get_state(ctx, w, FX__FOCUSED); }

fx_platform_error fx_platform_window_set_size_limits(fx_platform_context *ctx, fx_platform_window w, uint32_t min_width, uint32_t min_height,
                                                     uint32_t max_width, uint32_t max_height) {
    WINDOW_CALL(set_size_limits, (fx__size_limits){min_width, min_height, max_width, max_height});
}

fx_platform_error fx_platform_window_set_opacity(fx_platform_context *ctx, fx_platform_window w, float opacity) {
    WINDOW_CALL(set_opacity, opacity);
}

fx_platform_error fx_platform_window_set_decorated(fx_platform_context *ctx, fx_platform_window w, bool on) { REMEMBERED(set_decorated, decorated, on); }
fx_platform_error fx_platform_window_set_resizable(fx_platform_context *ctx, fx_platform_window w, bool on) { REMEMBERED(set_resizable, resizable, on); }
fx_platform_error fx_platform_window_set_topmost(fx_platform_context *ctx, fx_platform_window w, bool on) { REMEMBERED(set_topmost, topmost, on); }
bool fx_platform_window_decorated(const fx_platform_context *ctx, fx_platform_window w) { fx__entry *e = fx__entry_of(ctx, w); return e && e->decorated; }
bool fx_platform_window_resizable(const fx_platform_context *ctx, fx_platform_window w) { fx__entry *e = fx__entry_of(ctx, w); return e && e->resizable; }
bool fx_platform_window_topmost(const fx_platform_context *ctx, fx_platform_window w) { fx__entry *e = fx__entry_of(ctx, w); return e && e->topmost; }

fx_platform_insets fx_platform_window_safe_area(fx_platform_context *ctx, fx_platform_window w) {
    fx__entry *e = fx__entry_of(ctx, w);
    return e && ctx->vt->safe_area ? ctx->vt->safe_area(ctx->impl, e->native) : (fx_platform_insets){0};
}

uintptr_t fx_platform_window_native(fx_platform_context *ctx, fx_platform_window w) {
    fx__entry *e = fx__entry_of(ctx, w);
    return e ? ctx->vt->native_handle(ctx->impl, e->native) : 0;
}
