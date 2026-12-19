/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* D-Bus's wire format, as much as a portal call needs: a method call written
 * little-endian, and any message read, in either byte order. Values are
 * aligned to their size from the message's start; an array's length counts
 * the bytes after the padding before its first element. */
#include "fluxion_platform_linux_internal.h"

#include <stdio.h>

enum { FIELD_PATH = 1, FIELD_INTERFACE, FIELD_MEMBER, FIELD_ERROR_NAME, FIELD_REPLY_SERIAL, FIELD_DESTINATION, FIELD_SENDER, FIELD_SIGNATURE };

#define MAX_MESSAGE (128u * 1024 * 1024)

/* --- Writing -------------------------------------------------------------------- */

static void put(dbus_writer *w, const void *data, size_t n) {
    if (!w->failed && !fx__bytes_append(&w->bytes, data, n)) w->failed = true;
}

static void pad(dbus_writer *w, size_t alignment) {
    static const char zeros[8];
    put(w, zeros, (alignment - w->bytes.len % alignment) % alignment);
}

static void set32(char *at, uint32_t value) {
    for (int i = 0; i < 4; i++) at[i] = (char)(value >> (8 * i));
}

void dbus_byte(dbus_writer *w, uint8_t value) { put(w, &value, 1); }

void dbus_uint32(dbus_writer *w, uint32_t value) {
    char raw[4];
    set32(raw, value);
    pad(w, 4);
    put(w, raw, 4);
}

void dbus_bool(dbus_writer *w, bool value) { dbus_uint32(w, value); }

void dbus_string(dbus_writer *w, const char *value) {
    size_t n = strlen(value);
    dbus_uint32(w, (uint32_t)n);
    put(w, value, n + 1);
}

void dbus_signature(dbus_writer *w, const char *value) {
    size_t n = strlen(value);
    dbus_byte(w, (uint8_t)n);
    put(w, value, n + 1);
}

dbus_array dbus_begin_array(dbus_writer *w, size_t element_alignment) {
    dbus_uint32(w, 0);
    size_t length_at = w->bytes.len - 4;
    pad(w, element_alignment);
    return (dbus_array){length_at, w->bytes.len};
}

void dbus_end_array(dbus_writer *w, dbus_array array) {
    if (!w->failed) set32(w->bytes.items + array.length_at, (uint32_t)(w->bytes.len - array.start));
}

void dbus_bytes_with_zero(dbus_writer *w, const char *value) {
    dbus_array array = dbus_begin_array(w, 1);
    put(w, value, strlen(value) + 1);
    dbus_end_array(w, array);
}

void dbus_begin_struct(dbus_writer *w) { pad(w, 8); }

void dbus_option(dbus_writer *w, const char *key, const char *kind) {
    dbus_begin_struct(w);
    dbus_string(w, key);
    dbus_signature(w, kind);
}

static void field(dbus_writer *w, uint8_t code, const char *kind, const char *value) {
    pad(w, 8);
    dbus_byte(w, code);
    dbus_signature(w, kind);
    dbus_string(w, value);
}

void dbus_begin(dbus_writer *w, uint32_t serial, const dbus_call *call) {
    w->bytes.len = 0, w->failed = false;
    const char head[4] = {'l', DBUS_METHOD_CALL, call->no_reply, 1};
    put(w, head, 4);
    dbus_uint32(w, 0);
    dbus_uint32(w, serial);
    dbus_array fields = dbus_begin_array(w, 8);
    field(w, FIELD_PATH, "o", call->path);
    if (call->interface) field(w, FIELD_INTERFACE, "s", call->interface);
    field(w, FIELD_MEMBER, "s", call->member);
    if (call->destination) field(w, FIELD_DESTINATION, "s", call->destination);
    if (call->signature && call->signature[0]) {
        pad(w, 8);
        dbus_byte(w, FIELD_SIGNATURE);
        dbus_signature(w, "g");
        dbus_signature(w, call->signature);
    }
    dbus_end_array(w, fields);
    pad(w, 8);
    w->body_start = w->bytes.len;
}

const char *dbus_finish(dbus_writer *w, size_t *len) {
    if (w->failed) return NULL;
    set32(w->bytes.items + 4, (uint32_t)(w->bytes.len - w->body_start));
    *len = w->bytes.len;
    return w->bytes.items;
}

void dbus_writer_free(dbus_writer *w) {
    free(w->bytes.items);
    *w = (dbus_writer){0};
}

/* --- Reading -------------------------------------------------------------------- */

static uint32_t get32(const char *at, bool big) {
    const unsigned char *b = (const unsigned char *)at;
    return big ? (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3]
               : (uint32_t)b[3] << 24 | (uint32_t)b[2] << 16 | (uint32_t)b[1] << 8 | b[0];
}

ptrdiff_t dbus_message_length(const char *bytes, size_t len) {
    if (len < 16) return 0;
    if (bytes[0] != 'l' && bytes[0] != 'B') return -1;
    bool big = bytes[0] == 'B';
    uint32_t body = get32(bytes + 4, big), fields = get32(bytes + 12, big);
    if (body > MAX_MESSAGE || fields > MAX_MESSAGE) return -1;
    return (ptrdiff_t)((16 + (size_t)fields + 7) / 8 * 8 + body);
}

void dbus_align(dbus_reader *r, size_t alignment) {
    size_t aligned = (r->pos + alignment - 1) / alignment * alignment;
    if (aligned > r->len) r->bad = true;
    else r->pos = aligned;
}

static const char *take(dbus_reader *r, size_t n) {
    if (r->bad || n > r->len - r->pos) {
        r->bad = true;
        return NULL;
    }
    const char *at = r->bytes + r->pos;
    r->pos += n;
    return at;
}

uint8_t dbus_read_byte(dbus_reader *r) {
    const char *at = take(r, 1);
    return at ? (uint8_t)*at : 0;
}

uint32_t dbus_read_uint32(dbus_reader *r) {
    dbus_align(r, 4);
    const char *at = take(r, 4);
    return at ? get32(at, r->big) : 0;
}

static dbus_string_view ended(dbus_reader *r, size_t n) {
    const char *at = take(r, n + 1);
    if (!at || at[n]) {
        r->bad = true;
        return (dbus_string_view){"", 0};
    }
    return (dbus_string_view){at, n};
}

dbus_string_view dbus_read_string(dbus_reader *r) { return ended(r, dbus_read_uint32(r)); }
dbus_string_view dbus_read_signature(dbus_reader *r) { return ended(r, dbus_read_byte(r)); }

bool dbus_is(dbus_string_view s, const char *text) { return s.len == strlen(text) && !memcmp(s.text, text, s.len); }

static size_t alignment_of(char kind) {
    switch (kind) {
    case 'n': case 'q': return 2;
    case 'b': case 'i': case 'u': case 'h': case 's': case 'o': case 'a': return 4;
    case 'x': case 't': case 'd': case '(': case '{': return 8;
    default: return 1;
    }
}

size_t dbus_read_array(dbus_reader *r, const char *element) {
    uint32_t n = dbus_read_uint32(r);
    dbus_align(r, alignment_of(element[0]));
    if (r->bad || n > r->len - r->pos) {
        r->bad = true;
        return r->pos;
    }
    return r->pos + n;
}

/* How long the one complete type at the start of kind is; 0 when it is not one. */
static size_t complete_length(const char *kind, size_t len) {
    if (!len) return 0;
    if (kind[0] == 'a') {
        size_t inner = complete_length(kind + 1, len - 1);
        return inner ? inner + 1 : 0;
    }
    if (kind[0] != '(' && kind[0] != '{') return 1;
    char close = kind[0] == '(' ? ')' : '}';
    size_t at = 1;
    while (at < len && kind[at] != close) {
        size_t inner = complete_length(kind + at, len - at);
        if (!inner) return 0;
        at += inner;
    }
    return at < len ? at + 1 : 0;
}

void dbus_skip(dbus_reader *r, const char *kind, size_t len) {
    if (!len) {
        r->bad = true;
        return;
    }
    switch (kind[0]) {
    case 'y': take(r, 1); break;
    case 'n': case 'q': dbus_align(r, 2), take(r, 2); break;
    case 'b': case 'i': case 'u': case 'h': dbus_read_uint32(r); break;
    case 'x': case 't': case 'd': dbus_align(r, 8), take(r, 8); break;
    case 's': case 'o': dbus_read_string(r); break;
    case 'g': dbus_read_signature(r); break;
    case 'v': {
        dbus_string_view inner = dbus_read_signature(r);
        if (!r->bad) dbus_skip(r, inner.text, inner.len);
        break;
    }
    case 'a': r->pos = dbus_read_array(r, len > 1 ? kind + 1 : "y"); break;
    case '(': case '{': {
        size_t whole = complete_length(kind, len);
        if (!whole) {
            r->bad = true;
            break;
        }
        dbus_align(r, 8);
        for (size_t at = 1; at < whole - 1 && !r->bad;) {
            size_t n = complete_length(kind + at, whole - 1 - at);
            if (!n) r->bad = true;
            else dbus_skip(r, kind + at, n), at += n;
        }
        break;
    }
    default: r->bad = true;
    }
}

bool dbus_parse(const char *message, size_t len, dbus_header *h) {
    *h = (dbus_header){0};
    dbus_reader r = {message, len, 1, message[0] == 'B', message[0] != 'l' && message[0] != 'B'};
    h->kind = dbus_read_byte(&r);
    dbus_read_byte(&r);
    if (dbus_read_byte(&r) != 1) return false;
    uint32_t body_len = dbus_read_uint32(&r);
    h->serial = dbus_read_uint32(&r);
    uint32_t fields_len = dbus_read_uint32(&r);
    size_t fields_end = r.pos + fields_len;
    if (r.bad || fields_end > len) return false;
    while (r.pos < fields_end && !r.bad) {
        dbus_align(&r, 8);
        uint8_t code = dbus_read_byte(&r);
        dbus_string_view kind = dbus_read_signature(&r);
        switch (code) {
        case FIELD_PATH: case FIELD_INTERFACE: case FIELD_MEMBER: case FIELD_ERROR_NAME: case FIELD_SENDER: case FIELD_DESTINATION: {
            if (kind.len != 1 || (kind.text[0] != 's' && kind.text[0] != 'o')) return false;
            dbus_string_view value = dbus_read_string(&r);
            dbus_string_view *slot = code == FIELD_PATH ? &h->path : code == FIELD_INTERFACE ? &h->interface : code == FIELD_MEMBER ? &h->member
                                   : code == FIELD_ERROR_NAME ? &h->error_name : code == FIELD_SENDER ? &h->sender : NULL;
            if (slot) *slot = value;
            break;
        }
        case FIELD_REPLY_SERIAL: h->reply_serial = dbus_read_uint32(&r); break;
        case FIELD_SIGNATURE: h->signature = dbus_read_signature(&r); break;
        default: dbus_skip(&r, kind.text, kind.len);
        }
    }
    dbus_align(&r, 8);
    if (r.bad || r.pos + body_len > len) return false;
    h->body = (dbus_reader){message, r.pos + body_len, r.pos, r.big, false};
    return true;
}

/* --- The address and the login -------------------------------------------------------- */

static int hex(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

bool dbus_parse_address(const char *list, char *out, size_t cap, size_t *len, bool *abstract) {
    for (const char *address = list; *address; address += strcspn(address, ";"), address += *address == ';') {
        if (strncmp(address, "unix:", 5)) continue;
        const char *pair = address + 5, *end = address + strcspn(address, ";");
        while (pair < end) {
            size_t pair_len = strcspn(pair, ",;");
            const char *eq = memchr(pair, '=', pair_len);
            size_t key = eq ? (size_t)(eq - pair) : 0;
            bool is_path = key == 4 && !memcmp(pair, "path", 4), is_abstract = key == 8 && !memcmp(pair, "abstract", 8);
            if (is_path || is_abstract) {
                size_t n = 0;
                bool ok = true;
                for (const char *v = eq + 1; v < pair + pair_len && ok; n++) {
                    if (n >= cap) ok = false;
                    else if (*v == '%') {
                        int hi = v + 2 < pair + pair_len ? hex(v[1]) : -1, lo = hi >= 0 ? hex(v[2]) : -1;
                        if (lo < 0) ok = false;
                        else out[n] = (char)(hi << 4 | lo), v += 3;
                    } else out[n] = *v++;
                }
                if (ok) return *len = n, *abstract = is_abstract, true;
            }
            pair += pair_len + (pair[pair_len] == ',');
        }
    }
    return false;
}

size_t dbus_auth_line(char *out, size_t cap, uint32_t uid) {
    char decimal[12];
    int digits = snprintf(decimal, sizeof decimal, "%u", uid);
    size_t at = (size_t)snprintf(out, cap, "AUTH EXTERNAL ");
    for (int i = 0; i < digits && at + 2 < cap; i++) at += (size_t)snprintf(out + at, cap - at, "%02x", (unsigned char)decimal[i]);
    return at + (size_t)snprintf(out + at, cap - at, "\r\n");
}
