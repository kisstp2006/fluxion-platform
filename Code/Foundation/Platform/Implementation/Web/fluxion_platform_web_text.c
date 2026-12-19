/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Text: a hidden text field stands between the keyboard and the canvas, so
 * an input method has somewhere to compose and a phone a keyboard to show;
 * the text bar web.js shows over a phone's keyboard edits the program's
 * field. The clipboard is what the page may know of it. A file dialog is an
 * <input type="file">, its files read on asking. */
#include "fluxion_platform_web_internal.h"

#include <stdio.h>

fx_platform_error fx__web_set_text_input(void *impl, void *native, bool on) {
    web_impl *self = impl;
    if (!web_set_text_input(((web_window *)native)->handle, on)) return FX_PLATFORM_UNAVAILABLE;
    if (!on) self->ctx->preedit = (fx_platform_preedit){.cursor_begin = -1, .cursor_end = -1};
    return FX_PLATFORM_OK;
}

fx_platform_error fx__web_set_text_input_area(void *impl, void *native, int32_t x, int32_t y, uint32_t width, uint32_t height) {
    (void)impl;
    web_set_text_input_area(((web_window *)native)->handle, x, y, width, height);
    return FX_PLATFORM_OK;
}

static uint32_t u32_of(size_t v) {
    return v > UINT32_MAX ? UINT32_MAX : (uint32_t)v;
}

fx_platform_error fx__web_set_text_input_field(void *impl, void *native, const fx_platform_text_field *field) {
    (void)impl;
    web_text_field told = {u32_of(field->selection_start), u32_of(field->selection_end),
                           (field->password ? FIELD_PASSWORD : 0) | (field->multiline ? FIELD_MULTILINE : 0), u32_of(field->max_length)};
    fx__bytes font = {0};
    const fx_platform_text_look *look = field->look;
    if (look) {
        const fx_platform_text_box *f = &look->field, *b = &look->button;
        told.flags |= FIELD_LOOK;
        told.bar = look->bar, told.hint_color = look->hint_color, told.font_size = look->font_size;
        told.field_background = f->background, told.field_border = f->border, told.field_text = f->text;
        told.field_border_width = f->border_width, told.field_radius = f->corner_radius, told.field_padding_x = f->padding_x, told.field_padding_y = f->padding_y;
        told.button_background = b->background, told.button_border = b->border, told.button_text = b->text;
        told.button_border_width = b->border_width, told.button_radius = b->corner_radius, told.button_padding_x = b->padding_x,
        told.button_padding_y = b->padding_y;
        /* The face's file, from web.js's file system: the page loads it from the bytes. */
        FILE *file = look->font ? fopen(look->font, "rb") : NULL;
        char chunk[16384];
        for (size_t n; file && (n = fread(chunk, 1, sizeof chunk, file)) > 0;)
            if (!fx__bytes_append(&font, chunk, n)) break;
        if (file) fclose(file);
    }
    const char *text = field->text ? field->text : "", *hint = field->hint ? field->hint : "";
    web_set_text_input_field(((web_window *)native)->handle, &told, text, u32_of(strlen(text)), hint, u32_of(strlen(hint)),
                             (const uint8_t *)(font.items ? font.items : ""), u32_of(font.len));
    free(font.items);
    return FX_PLATFORM_OK;
}

fx_platform_error fx__web_set_clipboard_text(void *impl, const char *text, size_t len) {
    (void)impl;
    return web_set_clipboard(text, u32_of(len)) ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}

fx_platform_error fx__web_clipboard_text(void *impl, fx__bytes *out) {
    (void)impl;
    int32_t known = web_clipboard_size();
    if (known <= 0) return FX_PLATFORM_OK;
    if (!fx__bytes_reserve(out, (size_t)known)) return FX_PLATFORM_OUT_OF_MEMORY;
    out->len += FX_MIN(web_clipboard_read(out->items + out->len, (uint32_t)known), (uint32_t)known);
    return FX_PLATFORM_OK;
}

bool fx__web_has_clipboard_text(void *impl) {
    (void)impl;
    return web_clipboard_size() > 0;
}

/* The input's accept: ".png,.jpg", or none when any file will do. */
fx_platform_error fx__web_show_dialog(void *impl, const fx__dialog_request *request) {
    (void)impl;
    fx__bytes accept = {0};
    bool any = false, failed = false;
    for (size_t f = 0; f < request->filter_count && !any; f++) {
        for (size_t e = 0; e < request->filters[f].count && !any; e++) {
            const char *name = fx__bare_extension(request->filters[f].extensions[e]);
            any = !strcmp(name, "*");
            failed |= (accept.len && !fx__bytes_append(&accept, ",", 1)) || !fx__bytes_append(&accept, ".", 1) ||
                      !fx__bytes_append(&accept, name, strlen(name));
        }
    }
    if (any) accept.len = 0;
    uint32_t opened = failed ? 0
                             : web_open_file_dialog(request->window, request->id, (request->multiple ? 1 : 0) | (request->folder ? 2 : 0),
                                                    accept.items ? accept.items : "", u32_of(accept.len));
    free(accept.items);
    return failed ? FX_PLATFORM_OUT_OF_MEMORY : opened ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}
