/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The pump: the end of a frame (web.js's sync, which in a program whose main
 * is a loop hands the browser control until the next animation frame), then
 * what the page heard, drained as records and turned into events. A drop's
 * files and a dialog's answer come a record a name, after one that says how
 * many; their contents are read on asking. */
#include "fluxion_platform_web_internal.h"

web_window *web_find(web_impl *self, fx_platform_window id) {
    for (size_t i = 0; i < self->window_len; i++)
        if (self->windows[i]->id == id) return self->windows[i];
    return NULL;
}

static void push(web_impl *self, fx_platform_event e) {
    fx__push(self->ctx, &e);
}

static fx_platform_event of(fx_platform_event_kind kind, fx_platform_window id) {
    return (fx_platform_event){.kind = kind, .window = id};
}

static void push_state(web_impl *self, fx_platform_event_kind kind, fx_platform_window id, bool value) {
    fx_platform_event e = of(kind, id);
    e.state.value = value;
    push(self, e);
}

static void push_size(web_impl *self, fx_platform_event_kind kind, fx_platform_window id, uint32_t width, uint32_t height) {
    fx_platform_event e = of(kind, id);
    e.size.width = width, e.size.height = height;
    push(self, e);
}

static uint32_t mods_of(int32_t bits) {
    return (uint32_t)bits & 0x7F;
}

static uint32_t at_least_0(int32_t v) {
    return v > 0 ? (uint32_t)v : 0;
}

/* A double click by the system's rule, a double tap by a phone's: farther and sooner. */
static bool double_click(web_impl *self, fx_platform_window id, int button, const web_record *r) {
    web_window *win = web_find(self, id);
    bool finger = r->dx != 0;
    return fx__clicks_press(&self->clicks, id, button, r->x, r->y, (uint32_t)r->d, finger ? 300 : fx__web_double_click_time(self),
                            (finger ? 100.0 : 5.0) * (win ? win->scale : 1));
}

static void resized(web_impl *self, fx_platform_window id, const web_record *r) {
    web_window *win = web_find(self, id);
    if (!win) return;
    uint32_t width = at_least_0(r->a), height = at_least_0(r->b), fb_width = at_least_0(r->c), fb_height = at_least_0(r->d);
    float scale = r->x > 0 ? (float)r->x : win->scale;
    bool changed = false;
    if (scale != win->scale) {
        fx_platform_event e = of(FX_PLATFORM_EVENT_SCALE, id);
        e.scale.x = e.scale.y = win->scale = scale;
        push(self, e);
        changed = true;
    }
    if (width && height && fb_width && fb_height) {
        if (width != win->width || height != win->height)
            win->width = width, win->height = height, push_size(self, FX_PLATFORM_EVENT_RESIZE, id, width, height), changed = true;
        if (fb_width != win->fb_width || fb_height != win->fb_height)
            win->fb_width = fb_width, win->fb_height = fb_height, push_size(self, FX_PLATFORM_EVENT_FRAMEBUFFER_RESIZE, id, fb_width, fb_height),
            changed = true;
    }
    if (changed) push(self, of(FX_PLATFORM_EVENT_REFRESH, id));
}

static void files_begin(web_impl *self, web_files *files, fx_platform_window id, fx_platform_dialog dialog, int32_t count) {
    *files = (web_files){.window = id, .dialog = dialog, .expected = at_least_0(count)};
    files->names = files->expected ? fx__arena_alloc(self->ctx, files->expected * sizeof *files->names) : NULL;
    if (!files->names) files->expected = 0;
}

/* The next name: whether it was the last. */
static bool files_add(web_impl *self, web_files *files, const char *text, size_t len) {
    if (files->len >= files->expected) return false;
    const char *name = fx__arena_strdup(self->ctx, text, len);
    if (name) files->names[files->len++] = name;
    else files->expected--;
    return files->len == files->expected;
}

static void push_files(web_impl *self, fx_platform_event_kind kind, const web_files *files) {
    fx_platform_event e = of(kind, files->window);
    e.paths.paths = files->names, e.paths.count = files->len, e.paths.x = files->x, e.paths.y = files->y, e.paths.dialog = files->dialog;
    push(self, e);
}

static void translate(web_impl *self, const web_record *r) {
    fx_platform_window id = r->window;
    const char *text = r->text_offset <= sizeof self->heap && r->text_len <= sizeof self->heap - r->text_offset ? self->heap + r->text_offset : "";
    size_t len = *text ? r->text_len : 0;
    fx_platform_event e = of(FX_PLATFORM_EVENT_NONE, id);
    uint32_t c;
    switch (r->kind) {
    case REC_KEY:
        if ((uint32_t)r->a > FX_PLATFORM_REPEAT) return;
        e.kind = FX_PLATFORM_EVENT_KEY;
        e.key.key = web_key(text, len, &e.key.scancode);
        e.key.virtual_key = fx__virtual_from_typed(e.key.key, web_char(r->c, &c) ? c : 0);
        e.key.action = (fx_platform_action)r->a, e.key.mods = mods_of(r->b);
        break;
    case REC_CHAR:
        if (!web_char(r->a, &c)) return;
        e.kind = FX_PLATFORM_EVENT_CHAR, e.character.codepoint = c, e.character.mods = mods_of(r->b);
        break;
    case REC_BUTTON: {
        if ((uint32_t)r->b > FX_PLATFORM_REPEAT) return;
        fx_platform_mouse_button button = web_button(r->a);
        bool pressed = r->b != FX_PLATFORM_RELEASE;
        if (!pressed && r->dx != 0) fx__clicks_release(&self->clicks, (int)button, (uint32_t)r->d);
        e.kind = FX_PLATFORM_EVENT_MOUSE_BUTTON;
        e.button.button = button, e.button.action = pressed ? FX_PLATFORM_PRESS : FX_PLATFORM_RELEASE, e.button.mods = mods_of(r->c);
        e.button.x = r->x, e.button.y = r->y, e.button.from_touch = r->dx != 0;
        e.button.double_click = pressed && double_click(self, id, (int)button, r);
        break;
    }
    case REC_TOUCH:
        e.kind = FX_PLATFORM_EVENT_TOUCH;
        e.touch.finger = (uint32_t)r->b, e.touch.phase = r->a >= 0 && r->a <= 2 ? (fx_platform_touch_phase)r->a : FX_PLATFORM_TOUCH_CANCEL;
        e.touch.x = r->x, e.touch.y = r->y, e.touch.pressure = (float)FX_MIN(FX_MAX(r->dx, 0.0), 1.0);
        break;
    case REC_SAFE_AREA:
        e.kind = FX_PLATFORM_EVENT_SAFE_AREA, e.insets = (fx_platform_insets){at_least_0(r->a), at_least_0(r->b), at_least_0(r->c), at_least_0(r->d)};
        break;
    case REC_CURSOR:
        e.kind = FX_PLATFORM_EVENT_CURSOR;
        e.cursor.x = r->x, e.cursor.y = r->y, e.cursor.dx = r->dx, e.cursor.dy = r->dy, e.cursor.from_touch = r->a != 0;
        break;
    case REC_SCROLL: {
        double notches[2];
        web_wheel(r->a, r->x, r->y, notches);
        if (!notches[0] && !notches[1]) return;
        e.kind = FX_PLATFORM_EVENT_SCROLL, e.scroll.x = notches[0], e.scroll.y = notches[1], e.scroll.mods = mods_of(r->b);
        break;
    }
    case REC_ENTER: push_state(self, FX_PLATFORM_EVENT_CURSOR_ENTER, id, r->a != 0);
        return;
    case REC_FOCUS: push_state(self, FX_PLATFORM_EVENT_FOCUS, id, r->a != 0);
        return;
    case REC_MAXIMIZE: push_state(self, FX_PLATFORM_EVENT_MAXIMIZE, id, r->a != 0);
        return;
    case REC_RESIZE: resized(self, id, r);
        return;
    case REC_VISIBILITY: push(self, of(r->a ? FX_PLATFORM_EVENT_SUSPENDED : FX_PLATFORM_EVENT_RESUMED, 0));
        return;
    case REC_PREEDIT: {
        fx_platform_preedit *p = &self->ctx->preedit;
        p->len = fx__utf8_truncate(text, len, sizeof p->text - 1);
        memcpy(p->text, text, p->len), p->text[p->len] = 0;
        p->cursor_begin = len ? FX_MIN(r->a, (int32_t)p->len) : -1, p->cursor_end = len ? FX_MIN(r->b, (int32_t)p->len) : -1;
        push(self, of(FX_PLATFORM_EVENT_PREEDIT, id));
        return;
    }
    case REC_TEXT_EDITED:
        /* In pieces as long as the heap is: c says more follow. */
        if (!fx__bytes_append(&self->edited_pieces, text, len)) {
            self->ctx->push_failed = true;
            return;
        }
        if (r->c) return;
        fx__bytes swap = self->edited;
        self->edited = self->edited_pieces, self->edited_pieces = swap, self->edited_pieces.len = 0;
        if (!fx__bytes_append(&self->edited, "", 1)) {
            self->ctx->push_failed = true;
            return;
        }
        self->edited.len--;
        self->ctx->edited = (fx_platform_edited_text){self->edited.items, self->edited.len, at_least_0(r->a), at_least_0(r->b)};
        push(self, of(FX_PLATFORM_EVENT_TEXT_EDITED, id));
        return;
    case REC_TEXT_DONE:
        e.kind = FX_PLATFORM_EVENT_TEXT_DONE, e.text_done.submitted = r->a != 0;
        break;
    case REC_DROP_BEGIN:
        files_begin(self, &self->drop, id, 0, r->a);
        self->drop.x = r->x, self->drop.y = r->y;
        return;
    case REC_DROP_FILE:
        if (files_add(self, &self->drop, text, len)) push_files(self, FX_PLATFORM_EVENT_DROP, &self->drop);
        return;
    case REC_DIALOG_BEGIN:
        files_begin(self, &self->chosen, id, (fx_platform_dialog)r->b, r->a);
        if (!self->chosen.expected) push_files(self, FX_PLATFORM_EVENT_FILE_DIALOG, &self->chosen);
        return;
    case REC_DIALOG_FILE:
        if (files_add(self, &self->chosen, text, len)) push_files(self, FX_PLATFORM_EVENT_FILE_DIALOG, &self->chosen);
        return;
    case REC_SURFACE_LOST: {
        web_window *win = web_find(self, id);
        if (win) win->context_lost = true;
        push(self, of(FX_PLATFORM_EVENT_SURFACE_LOST, id));
        return;
    }
    case REC_SURFACE_CREATED: {
        web_window *win = web_find(self, id);
        if (win) win->context_lost = false, win->fb_width = at_least_0(r->a), win->fb_height = at_least_0(r->b);
        push_size(self, FX_PLATFORM_EVENT_SURFACE_CREATED, id, at_least_0(r->a), at_least_0(r->b));
        return;
    }
    }
    if (e.kind) push(self, e);
}

static fx_platform_error web_pump(void *impl) {
    web_impl *self = impl;
    web_sync();
    self->drop = self->chosen = (web_files){0};
    for (uint32_t n; (n = FX_MIN(web_drain(self->records, FX_COUNT(self->records), self->heap, sizeof self->heap), FX_COUNT(self->records)));)
        for (uint32_t i = 0; i < n; i++) translate(self, &self->records[i]);
    return FX_PLATFORM_OK;
}

static void web_wait_for(void *impl, int32_t timeout_ms) {
    (void)impl;
    web_wait(timeout_ms < 0 ? -1.0 : (double)timeout_ms);
}

static void web_post_wake(void *impl) {
    (void)impl;
    web_post();
}

static fx_platform_error web_open_backend(fx_platform_context *ctx, void **out) {
    if (!web_open()) return FX_PLATFORM_NO_DISPLAY;
    web_impl *self = calloc(1, sizeof *self);
    if (!self) return web_close(), FX_PLATFORM_OUT_OF_MEMORY;
    self->ctx = ctx, self->clicks.button = -1;
    *out = self;
    return FX_PLATFORM_OK;
}

static void web_close_backend(void *impl) {
    web_impl *self = impl;
    web_close();
    for (size_t i = 0; i < self->window_len; i++) free(self->windows[i]);
    free(self->windows);
    free(self->edited.items), free(self->edited_pieces.items);
    free(self);
}

/* A file's bytes, size first: UNAVAILABLE when the page could not read it. */
static fx_platform_error read_whole(int32_t size, uint32_t (*read)(uint32_t, char *, uint32_t), uint32_t index, fx__bytes *out) {
    if (size < 0) return FX_PLATFORM_UNAVAILABLE;
    if (!fx__bytes_reserve(out, (size_t)size)) return FX_PLATFORM_OUT_OF_MEMORY;
    if (read(index, out->items + out->len, (uint32_t)size) != (uint32_t)size) return FX_PLATFORM_UNAVAILABLE;
    out->len += (size_t)size;
    return FX_PLATFORM_OK;
}

fx_platform_error fx__web_chosen_file(void *impl, size_t index, const char *path, fx__bytes *out) {
    (void)impl, (void)path;
    return index > UINT32_MAX ? FX_PLATFORM_UNAVAILABLE : read_whole(web_chosen_size((uint32_t)index), web_chosen_read, (uint32_t)index, out);
}

fx_platform_error fx__web_dropped_file(void *impl, size_t index, fx__bytes *out) {
    (void)impl;
    return index > UINT32_MAX ? FX_PLATFORM_UNAVAILABLE : read_whole(web_dropped_size((uint32_t)index), web_dropped_read, (uint32_t)index, out);
}

#define WEB_ENTRY(ret, name, ...) .name = fx__web_##name,
const fx__backend fx__web_backend = {
    .backend = FX_PLATFORM_BACKEND_WEB,
    .open = web_open_backend,
    .close = web_close_backend,
    .pump = web_pump,
    .wait = web_wait_for,
    .post = web_post_wake,
    WEB_CALLS(WEB_ENTRY)
};
