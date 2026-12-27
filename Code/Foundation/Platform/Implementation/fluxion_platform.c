/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The context: making and ending one, its backends, the queue the pump fills
 * and poll reads, and the lists and arena the backends fill. The rest of the
 * API is in the fluxion_platform_*.c beside this, the backends in Win/,
 * Linux/, Android/, Web/ and NoImpl/. */
#include "fluxion_platform_internal.h"

uint32_t fx_platform_abi_version(void) {
    return FX_PLATFORM_ABI_VERSION;
}

const char *fx_platform_error_name(fx_platform_error error) {
    static const char *const names[] = {"ok",          "unsupported", "no display",  "connection failed", "window creation failed", "unavailable",
                                        "out of memory", "not found", "no handler", "refused",           "cancelled",              "other drive"};
    return (unsigned)error < FX_COUNT(names) ? names[error] : "unknown";
}

const char *fx_platform_backend_name(fx_platform_backend backend) {
    static const char *const names[] = {"win32", "x11", "wayland", "android", "web", "none"};
    return (unsigned)backend < FX_COUNT(names) ? names[backend] : "auto";
}

static const fx__backend *const supported_backends[] = {
#if FX_PLATFORM_WINDOWS
    &fx__win32_backend,
#elif FX_PLATFORM_ANDROID
    &fx__android_backend,
#elif FX_PLATFORM_LINUX
    &fx__wayland_backend, &fx__x11_backend,
#elif FX_PLATFORM_WEB
    &fx__web_backend,
#endif
    NULL,
};

#if !FX_PLATFORM_ANDROID
fx_platform_error fx_platform_bundle_open(const char *name, fx_platform_bundled *out) {
    (void)name, (void)out;
    return FX_PLATFORM_UNSUPPORTED;
}
#endif

size_t fx_platform_supported(fx_platform_backend out[4]) {
    size_t n = 0;
    for (; supported_backends[n]; n++) out[n] = supported_backends[n]->backend;
    return n;
}

fx_dyn_handle fx__bind(const char *const *names, size_t count, const fx_dyn_field *fields, size_t n, fx_dyn_proc *procs) {
    fx_dyn_resolver resolver = {0};
    if (fx_dyn_open_any(names, count, FX_DYN_SEARCH_DEFAULT, &resolver.library, NULL) != FX_DYN_OK) return NULL;
    if (fx_dyn_load_fields(&resolver, fields, n, NULL, procs, NULL) == FX_DYN_OK) return resolver.library;
    fx_dyn_close(resolver.library);
    return NULL;
}

bool fx__grow(void **items, size_t *cap, size_t need, size_t size) {
    if (need <= *cap) return true;
    size_t n = *cap ? *cap * 2 : 8;
    while (n < need) n *= 2;
    void *p = realloc(*items, n * size);
    if (!p) return false;
    *items = p, *cap = n;
    return true;
}

bool fx__monitor_push(fx__monitor_list *list, const fx_platform_monitor *m) {
    if (!GROW(list->items, list->cap, list->len + 1)) return false;
    list->items[list->len++] = *m;
    return true;
}

bool fx__mode_push(fx__mode_list *list, fx_platform_video_mode m) {
    for (size_t i = 0; i < list->len; i++)
        if (!memcmp(&list->items[i], &m, sizeof m)) return true;
    if (!GROW(list->items, list->cap, list->len + 1)) return false;
    list->items[list->len++] = m;
    return true;
}

bool fx__bytes_reserve(fx__bytes *b, size_t more) {
    return GROW(b->items, b->cap, b->len + more + 1);
}

bool fx__bytes_append(fx__bytes *b, const void *data, size_t len) {
    if (!fx__bytes_reserve(b, len)) return false;
    memcpy(b->items + b->len, data, len);
    b->len += len;
    b->items[b->len] = 0;
    return true;
}

void fx__set_name(char *out, size_t cap, const char *text, size_t len) {
    len = fx__utf8_truncate(text, len, cap - 1);
    memcpy(out, text, len);
    out[len] = 0;
}

fx_platform_error fx__put_text(char *out, size_t cap, size_t *len, const char *text, size_t n) {
    if (len) *len = n;
    if (!out || n >= cap) return FX_PLATFORM_OUT_OF_MEMORY;
    memcpy(out, text, n);
    out[n] = 0;
    return FX_PLATFORM_OK;
}

/* --- The context -------------------------------------------------------------- */

fx_platform_context *fx_platform_create(fx_platform_backend which, fx_platform_error *error) {
    fx_platform_error last = FX_PLATFORM_NO_DISPLAY, ignored;
    if (!error) error = &ignored;
    const fx__backend *tried[4];
    size_t n = 0;
    if (which == FX_PLATFORM_BACKEND_NONE) tried[n++] = &fx__none_backend;
    else
        for (size_t i = 0; supported_backends[i]; i++)
            if (which == FX_PLATFORM_BACKEND_AUTO || supported_backends[i]->backend == which) tried[n++] = supported_backends[i];
    if (!n) last = FX_PLATFORM_UNSUPPORTED;
    for (size_t i = 0; i < n; i++) {
        fx_platform_context *ctx = calloc(1, sizeof *ctx);
        if (!ctx) return *error = FX_PLATFORM_OUT_OF_MEMORY, NULL;
        ctx->vt = tried[i], ctx->next_id = 1, ctx->next_dialog = 1;
        ctx->preedit.cursor_begin = ctx->preedit.cursor_end = -1;
        for (size_t p = 0; p < FX_PLATFORM_MAX_GAMEPADS; p++) fx__gamepad_clear(&ctx->pads[p]);
        last = tried[i]->open(ctx, &ctx->impl);
        if (last == FX_PLATFORM_OK) return *error = FX_PLATFORM_OK, ctx;
        free(ctx);
    }
    *error = last;
    return NULL;
}

static void arena_reset(fx__arena *a) {
    for (size_t i = 0; i < a->old_len; i++) free(a->old[i]);
    a->old_len = 0, a->used = 0;
}

void fx_platform_destroy(fx_platform_context *ctx) {
    if (!ctx) return;
    for (size_t i = ctx->window_len; i-- > 0;) ctx->vt->destroy_window(ctx->impl, ctx->windows[i].native);
    ctx->vt->close(ctx->impl);
    fx__forget_modes(ctx);
    fx__forget_chosen(ctx);
    arena_reset(&ctx->arena);
    free(ctx->arena.block), free(ctx->arena.old);
    free(ctx->windows), free(ctx->events), free(ctx->monitors.items), free(ctx->mappings), free(ctx->clipboard.items);
    free(ctx);
}

fx_platform_backend fx_platform_backend_of(const fx_platform_context *ctx) {
    return ctx->vt->backend;
}

void fx_platform_free(void *memory) {
    free(memory);
}

/* --- Events ------------------------------------------------------------------- */

void fx__queue(fx_platform_context *ctx, const fx_platform_event *e) {
    if (!GROW(ctx->events, ctx->cap, ctx->len + 1)) {
        ctx->push_failed = true;
        return;
    }
    ctx->events[ctx->len++] = *e;
}

void fx__push(fx_platform_context *ctx, const fx_platform_event *e) {
    /* Of a window that another program shows, the system knows only that it is hidden. */
    fx__entry *w = e->window ? fx__entry_of(ctx, e->window) : NULL;
    if (w && w->is_elsewhere && e->kind != FX_PLATFORM_EVENT_CLOSE && e->kind != FX_PLATFORM_EVENT_FILE_DIALOG) return;
    fx__queue(ctx, e);
}

void *fx__arena_alloc(fx_platform_context *ctx, size_t size) {
    fx__arena *a = &ctx->arena;
    size = (size + 15) & ~(size_t)15;
    if (a->used + size > a->cap) {
        size_t cap = FX_MAX(a->cap * 2, FX_MAX(size, (size_t)4096));
        char *block = malloc(cap);
        if (!block || (a->block && !GROW(a->old, a->old_cap, a->old_len + 1))) {
            free(block);
            ctx->push_failed = true;
            return NULL;
        }
        if (a->block) a->old[a->old_len++] = a->block;
        a->block = block, a->cap = cap, a->used = 0;
    }
    void *p = a->block + a->used;
    a->used += size;
    return p;
}

char *fx__arena_strdup(fx_platform_context *ctx, const char *text, size_t len) {
    char *p = fx__arena_alloc(ctx, len + 1);
    if (!p) return NULL;
    memcpy(p, text, len);
    p[len] = 0;
    return p;
}

static fx_platform_error pump(fx_platform_context *ctx, int32_t timeout_ms, bool waiting) {
    /* What was heard since the last pump stays, but not what pointed into the arena. */
    size_t kept = 0;
    for (size_t i = ctx->pumped; i < ctx->len; i++) {
        fx_platform_event_kind k = ctx->events[i].kind;
        if (k == FX_PLATFORM_EVENT_DROP || k == FX_PLATFORM_EVENT_FILE_DIALOG || kept >= FX_LATER_MAX) continue;
        ctx->events[kept++] = ctx->events[i];
    }
    ctx->len = kept, ctx->read = 0, ctx->pumped = 0, ctx->push_failed = false;
    arena_reset(&ctx->arena);
    /* Something that is there already is not waited for. */
    if (waiting && !kept && ctx->vt->wait) ctx->vt->wait(ctx->impl, timeout_ms);
    fx_platform_error err = ctx->vt->pump(ctx->impl);
    fx__refresh_gamepads(ctx);
    ctx->pumped = ctx->len;
    for (size_t i = 0; i < ctx->pumped; i++) {
        fx__apply_input(ctx, &ctx->events[i]);
        if (ctx->events[i].kind == FX_PLATFORM_EVENT_FILE_DIALOG && fx__keep_chosen(ctx, &ctx->events[i])) ctx->push_failed = true;
    }
    if (err) return err;
    return ctx->push_failed ? FX_PLATFORM_OUT_OF_MEMORY : FX_PLATFORM_OK;
}

fx_platform_error fx_platform_pump(fx_platform_context *ctx) {
    return pump(ctx, 0, false);
}

fx_platform_error fx_platform_pump_wait(fx_platform_context *ctx, int32_t timeout_ms) {
    return pump(ctx, timeout_ms, true);
}

void fx_platform_post(fx_platform_context *ctx) {
    if (ctx->vt->post) ctx->vt->post(ctx->impl);
}

bool fx_platform_poll(fx_platform_context *ctx, fx_platform_event *out) {
    if (ctx->read >= ctx->pumped) return false;
    *out = ctx->events[ctx->read++];
    return true;
}
