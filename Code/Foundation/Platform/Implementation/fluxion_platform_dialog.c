/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The system's file dialog: filters checked here, the answer an event, the
 * chosen files read on asking. */
#include "fluxion_platform_internal.h"

void fx__forget_chosen(fx_platform_context *ctx) {
    for (size_t i = 0; i < ctx->chosen_len; i++) free(ctx->chosen[i]);
    free(ctx->chosen);
    ctx->chosen = NULL, ctx->chosen_len = 0;
}

fx_platform_error fx__keep_chosen(fx_platform_context *ctx, const fx_platform_event *e) {
    fx__forget_chosen(ctx);
    if (!e->paths.count) return FX_PLATFORM_OK;
    ctx->chosen = calloc(e->paths.count, sizeof *ctx->chosen);
    if (!ctx->chosen) return FX_PLATFORM_OUT_OF_MEMORY;
    for (size_t i = 0; i < e->paths.count; i++) {
        size_t len = strlen(e->paths.paths[i]);
        if (!(ctx->chosen[i] = malloc(len + 1))) return FX_PLATFORM_OUT_OF_MEMORY;
        memcpy(ctx->chosen[i], e->paths.paths[i], len + 1);
        ctx->chosen_len++;
    }
    return FX_PLATFORM_OK;
}

const char *fx__bare_extension(const char *extension) {
    return extension[0] == '.' ? extension + 1 : extension;
}

static bool valid_extension(const char *e) {
    if (!strcmp(e, "*")) return true;
    size_t len = strlen(e);
    if (!len || !fx__utf8_valid(e, len) || e[0] == '.' || e[len - 1] == '.') return false;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)e[i];
        if (c <= ' ' || c == 0x7F || strchr("*?;,/\\\"<>|:[]()", c)) return false;
    }
    return true;
}

static bool valid_filter(const fx_platform_file_filter *f) {
    if (!f->name || !fx__utf8_valid(f->name, strlen(f->name)) || !f->count) return false;
    for (size_t i = 0; i < f->count; i++)
        if (!f->extensions[i] || !valid_extension(fx__bare_extension(f->extensions[i]))) return false;
    return true;
}

size_t fx__filter_pattern(const fx_platform_file_filter *filter, char *out, size_t cap) {
    size_t at = 0;
    for (size_t i = 0; i < filter->count; i++) {
        const char *name = fx__bare_extension(filter->extensions[i]);
        size_t len = strlen(name);
        if (at + len + 4 > cap) break;
        if (i) out[at++] = ';';
        out[at++] = '*', out[at++] = '.';
        memcpy(out + at, name, len);
        at += len;
    }
    if (cap) out[FX_MIN(at, cap - 1)] = 0;
    return at;
}

fx_platform_error fx_platform_open_dialog(fx_platform_context *ctx, const fx_platform_dialog_options *options, fx_platform_dialog *out) {
    fx__dialog_request r = {.folder = options->folder, .multiple = options->multiple && !options->folder, .title = options->title,
                            .initial_folder = options->initial_folder};
    if (!options->folder) {
        for (size_t i = 0; i < options->filter_count; i++)
            if (!valid_filter(&options->filters[i])) return FX_PLATFORM_UNAVAILABLE;
        r.filters = options->filters, r.filter_count = options->filter_count;
    }
    if (r.title && !fx__utf8_valid(r.title, strlen(r.title))) return FX_PLATFORM_UNAVAILABLE;
    if (options->window) {
        fx__entry *e = fx__entry_of(ctx, options->window);
        if (!e) return FX_PLATFORM_UNAVAILABLE;
        r.owner = e->native, r.window = options->window;
    }
    if (!ctx->vt->show_dialog) return FX_PLATFORM_UNAVAILABLE;
    r.id = ctx->next_dialog;
    fx_platform_error err = ctx->vt->show_dialog(ctx->impl, &r);
    if (err) return err;
    ctx->next_dialog = ctx->next_dialog + 1 ? ctx->next_dialog + 1 : 1;
    if (out) *out = r.id;
    return FX_PLATFORM_OK;
}

/* A whole file in memory the caller frees, an empty one still allocated. */
static fx_platform_error handed(fx_platform_error err, fx__bytes out, uint8_t **data, size_t *len) {
    if (err) return free(out.items), err;
    if (!out.items && !(out.items = malloc(1))) return FX_PLATFORM_OUT_OF_MEMORY;
    *data = (uint8_t *)out.items, *len = out.len;
    return FX_PLATFORM_OK;
}

fx_platform_error fx_platform_chosen_file(fx_platform_context *ctx, size_t index, uint8_t **data, size_t *len) {
    *data = NULL, *len = 0;
    if (index >= ctx->chosen_len || !ctx->vt->chosen_file) return FX_PLATFORM_UNAVAILABLE;
    fx__bytes out = {0};
    return handed(ctx->vt->chosen_file(ctx->impl, index, ctx->chosen[index], &out), out, data, len);
}

fx_platform_error fx_platform_dropped_file(fx_platform_context *ctx, size_t index, uint8_t **data, size_t *len) {
    *data = NULL, *len = 0;
    if (!ctx->vt->dropped_file) return FX_PLATFORM_UNAVAILABLE;
    fx__bytes out = {0};
    return handed(ctx->vt->dropped_file(ctx->impl, index, &out), out, data, len);
}
