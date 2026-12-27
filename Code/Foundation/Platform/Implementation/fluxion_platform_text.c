/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* UTF-8, UTF-16 and WTF-8 for the backends, and the text input of a window:
 * its area and field, the composition and the edited text. */
#include "fluxion_platform_internal.h"

/* The length of the valid UTF-8 sequence at p (WTF-8's surrogates too when
 * wtf), or 0 with *bad the bytes of its maximal start that were right. */
static size_t utf8_sequence(const uint8_t *p, size_t left, uint32_t *cp, size_t *bad, bool wtf) {
    uint8_t c = p[0];
    if (c < 0x80) return *cp = c, 1;
    size_t n;
    uint32_t v;
    uint8_t lo = 0x80, hi = 0xBF;
    if (c >= 0xC2 && c <= 0xDF) n = 2, v = c & 0x1F;
    else if (c >= 0xE0 && c <= 0xEF) {
        n = 3, v = c & 0x0F;
        if (c == 0xE0) lo = 0xA0;
        if (c == 0xED && !wtf) hi = 0x9F;
    } else if (c >= 0xF0 && c <= 0xF4) {
        n = 4, v = c & 0x07;
        if (c == 0xF0) lo = 0x90;
        if (c == 0xF4) hi = 0x8F;
    } else return *bad = 1, 0;
    for (size_t i = 1; i < n; i++) {
        if (i >= left || p[i] < lo || p[i] > hi) return *bad = i, 0;
        v = v << 6 | (p[i] & 0x3F);
        lo = 0x80, hi = 0xBF;
    }
    *cp = v;
    return n;
}

bool fx__utf8_valid(const char *text, size_t len) {
    const uint8_t *p = (const uint8_t *)text;
    for (size_t i = 0; i < len;) {
        if (p[i] < 0x80) { i++; continue; }
        uint32_t cp;
        size_t bad, n = utf8_sequence(p + i, len - i, &cp, &bad, false);
        if (!n) return false;
        i += n;
    }
    return true;
}

size_t fx__utf8_truncate(const char *text, size_t len, size_t limit) {
    if (len <= limit) return len;
    size_t end = limit;
    while (end > 0 && ((uint8_t)text[end] & 0xC0) == 0x80) end--;
    return end;
}

static size_t utf8_encode(uint32_t c, char *out) {
    if (c < 0x80) return out[0] = (char)c, 1;
    if (c < 0x800) return out[0] = (char)(0xC0 | c >> 6), out[1] = (char)(0x80 | (c & 0x3F)), 2;
    if (c < 0x10000) return out[0] = (char)(0xE0 | c >> 12), out[1] = (char)(0x80 | (c >> 6 & 0x3F)), out[2] = (char)(0x80 | (c & 0x3F)), 3;
    out[0] = (char)(0xF0 | c >> 18), out[1] = (char)(0x80 | (c >> 12 & 0x3F)), out[2] = (char)(0x80 | (c >> 6 & 0x3F)), out[3] = (char)(0x80 | (c & 0x3F));
    return 4;
}

size_t fx__utf16_to_utf8(const uint16_t *units, size_t count, char *out, size_t cap, bool wtf) {
    size_t at = 0;
    for (size_t i = 0; i < count; i++) {
        uint32_t c = units[i];
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < count && units[i + 1] >= 0xDC00 && units[i + 1] <= 0xDFFF)
            c = 0x10000 + ((c - 0xD800) << 10) + (units[++i] - 0xDC00);
        else if (c >= 0xD800 && c <= 0xDFFF && !wtf) c = 0xFFFD;
        char seq[4];
        size_t n = utf8_encode(c, seq);
        if (at + n > cap) break;
        memcpy(out + at, seq, n);
        at += n;
    }
    return at;
}

size_t fx__utf16_to_utf8_len(const uint16_t *units, size_t count, bool wtf) {
    (void)wtf;
    size_t n = 0;
    for (size_t i = 0; i < count; i++) {
        uint32_t c = units[i];
        if (c < 0x80) n += 1;
        else if (c < 0x800) n += 2;
        else if (c >= 0xD800 && c <= 0xDBFF && i + 1 < count && units[i + 1] >= 0xDC00 && units[i + 1] <= 0xDFFF) n += 4, i++;
        else n += 3;
    }
    return n;
}

ptrdiff_t fx__utf8_to_utf16(const char *text, size_t len, uint16_t *out, size_t cap, bool crlf, bool wtf) {
    const uint8_t *p = (const uint8_t *)text;
    size_t at = 0;
    uint32_t previous = 0;
    for (size_t i = 0; i < len;) {
        uint32_t c;
        size_t bad, n = utf8_sequence(p + i, len - i, &c, &bad, wtf);
        if (!n) return -1;
        i += n;
        size_t need = (crlf && c == '\n' && previous != '\r') + (c >= 0x10000 ? 2 : 1);
        if (out) {
            if (at + need > cap) return -1;
            if (crlf && c == '\n' && previous != '\r') out[at++] = '\r';
            if (c >= 0x10000) out[at++] = (uint16_t)(0xD800 + ((c - 0x10000) >> 10)), out[at++] = (uint16_t)(0xDC00 + ((c - 0x10000) & 0x3FF));
            else out[at++] = (uint16_t)c;
        } else at += need;
        previous = c;
    }
    return (ptrdiff_t)at;
}

void fx__push_text(fx_platform_context *ctx, fx_platform_window id, const char *text, size_t len, uint32_t mods) {
    if (!fx__utf8_valid(text, len)) return;
    fx_platform_event e = {.kind = FX_PLATFORM_EVENT_CHAR, .window = id};
    e.character.mods = mods;
    for (const unsigned char *p = (const unsigned char *)text, *end = p + len; p < end;) {
        unsigned n = *p < 0x80 ? 1 : *p < 0xE0 ? 2 : *p < 0xF0 ? 3 : 4;
        uint32_t c = n == 1 ? *p : *p & (0xFF >> (n + 1));
        for (unsigned i = 1; i < n; i++) c = c << 6 | (p[i] & 0x3F);
        p += n;
        if (c >= 0x20 && c != 0x7F) e.character.codepoint = c, fx__push(ctx, &e);
    }
}

bool fx__normalize_text(fx__bytes *text) {
    size_t end = text->len;
    while (end > 0 && text->items[end - 1] == 0) end--;
    size_t kept = 0;
    for (size_t i = 0; i < end; i++) {
        if (text->items[i] == '\r' && i + 1 < end && text->items[i + 1] == '\n') continue;
        text->items[kept++] = text->items[i];
    }
    text->len = kept;
    if (text->items) text->items[kept] = 0;
    if (fx__utf8_valid(text->items, kept)) return true;
    fx__bytes repaired = {0};
    if (!fx__bytes_reserve(&repaired, kept + kept / 2 + 4)) return false;
    const uint8_t *p = (const uint8_t *)text->items;
    for (size_t i = 0; i < kept;) {
        uint32_t cp;
        size_t bad, n = utf8_sequence(p + i, kept - i, &cp, &bad, false);
        bool ok = n ? fx__bytes_append(&repaired, p + i, n) : fx__bytes_append(&repaired, "\xEF\xBF\xBD", 3);
        if (!ok) return free(repaired.items), false;
        i += n ? n : bad;
    }
    free(text->items);
    *text = repaired;
    return true;
}

fx_platform_error fx_platform_window_set_text_input(fx_platform_context *ctx, fx_platform_window w, bool on) { REMEMBERED(set_text_input, text_input, on); }
bool fx_platform_window_text_input(const fx_platform_context *ctx, fx_platform_window w) { fx__entry *e = fx__entry_of(ctx, w); return e && e->text_input; }

fx_platform_error fx_platform_window_set_text_input_area(fx_platform_context *ctx, fx_platform_window w, int32_t x, int32_t y, uint32_t width,
                                                         uint32_t height) {
    fx__entry *e = fx__entry_of(ctx, w);
    if (!e || !ctx->vt->set_text_input_area) return FX_PLATFORM_UNAVAILABLE;
    e->text_area = (fx_platform_rect){x, y, width, height};
    return e->is_elsewhere ? FX_PLATFORM_OK : ctx->vt->set_text_input_area(ctx->impl, e->native, x, y, width, height);
}

fx_platform_rect fx_platform_window_text_input_area(const fx_platform_context *ctx, fx_platform_window w) {
    fx__entry *e = fx__entry_of(ctx, w);
    return e ? e->text_area : (fx_platform_rect){0};
}

fx_platform_error fx_platform_window_set_text_input_field(fx_platform_context *ctx, fx_platform_window w, const fx_platform_text_field *field) {
    fx__entry *e = fx__entry_of(ctx, w);
    if (!e) return FX_PLATFORM_UNAVAILABLE;
    return ctx->vt->set_text_input_field ? ctx->vt->set_text_input_field(ctx->impl, e->native, field) : FX_PLATFORM_OK;
}

void fx_platform_preedit_get(const fx_platform_context *ctx, fx_platform_preedit *out) {
    *out = ctx->preedit;
}

fx_platform_edited_text fx_platform_edited_text_get(const fx_platform_context *ctx) {
    fx_platform_edited_text t = ctx->edited;
    if (!t.text) t.text = "";
    return t;
}
