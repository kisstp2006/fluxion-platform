/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* What the desktop portal is told and answers - FileChooser.OpenFile,
 * OpenURI.OpenURI, and the file manager's ShowItems - and what zenity or
 * kdialog are run with where no portal is. Filters are globs that take an
 * extension in either case, as a Linux file system does not. */
#include "fluxion_platform_linux_internal.h"

#include <ctype.h>
#include <stdio.h>
#include <strings.h>

#define FILE_MANAGER "org.freedesktop.FileManager1"

bool portal_request_path(char *out, size_t cap, const char *sender, const char *token) {
    size_t at = (size_t)snprintf(out, cap, PORTAL_PATH "/request/");
    for (const char *s = sender; *s && at + 1 < cap; s++)
        if (*s != ':') out[at++] = *s == '.' ? '_' : *s;
    int n = at < cap ? snprintf(out + at, cap - at, "/%s", token) : -1;
    return n >= 0 && at + (size_t)n < cap;
}

bool portal_match_rule(char *out, size_t cap, const char *request_path) {
    int n = snprintf(out, cap, "type='signal',sender='" PORTAL_SERVICE "',interface='" PORTAL_REQUEST "',member='Response',path='%s'", request_path);
    return n >= 0 && (size_t)n < cap;
}

size_t portal_caseless_glob(char *out, size_t cap, const char *extension) {
    if (!strcmp(extension, "*") || cap < 3) return (size_t)snprintf(out, cap, "*");
    size_t at = (size_t)snprintf(out, cap, "*.");
    for (const unsigned char *e = (const unsigned char *)extension; *e; e++) {
        if (isalpha(*e)) {
            if (at + 5 > cap) return (size_t)snprintf(out, cap, "*");
            at += (size_t)snprintf(out + at, cap - at, "[%c%c]", tolower(*e), toupper(*e));
        } else {
            if (at + 2 > cap) return (size_t)snprintf(out, cap, "*");
            out[at++] = (char)*e, out[at] = 0;
        }
    }
    return at;
}

void portal_write_open_file(dbus_writer *w, uint32_t serial, const fx__dialog_request *r, const char *parent, const char *token) {
    dbus_call call = {PORTAL_SERVICE, PORTAL_PATH, PORTAL_FILE_CHOOSER, "OpenFile", "ssa{sv}", false};
    dbus_begin(w, serial, &call);
    dbus_string(w, parent);
    dbus_string(w, r->title ? r->title : r->folder ? "Open Folder" : "Open File");
    dbus_array options = dbus_begin_array(w, 8);
    dbus_option(w, "handle_token", "s");
    dbus_string(w, token);
    dbus_option(w, "modal", "b");
    dbus_bool(w, true);
    dbus_option(w, "multiple", "b");
    dbus_bool(w, r->multiple);
    if (r->folder) {
        dbus_option(w, "directory", "b");
        dbus_bool(w, true);
    }
    if (r->filter_count) {
        dbus_option(w, "filters", "a(sa(us))");
        dbus_array filters = dbus_begin_array(w, 8);
        for (size_t i = 0; i < r->filter_count; i++) {
            dbus_begin_struct(w);
            dbus_string(w, r->filters[i].name);
            dbus_array patterns = dbus_begin_array(w, 8);
            for (size_t j = 0; j < r->filters[i].count; j++) {
                char glob[256];
                portal_caseless_glob(glob, sizeof glob, fx__bare_extension(r->filters[i].extensions[j]));
                dbus_begin_struct(w);
                dbus_uint32(w, 0);
                dbus_string(w, glob);
            }
            dbus_end_array(w, patterns);
        }
        dbus_end_array(w, filters);
    }
    if (r->initial_folder) {
        dbus_option(w, "current_folder", "ay");
        dbus_bytes_with_zero(w, r->initial_folder);
    }
    dbus_end_array(w, options);
}

/* A web address, or anything but a file://, which the portal only takes as an open file. */
void portal_write_open_uri(dbus_writer *w, uint32_t serial, const char *uri) {
    dbus_call call = {PORTAL_SERVICE, PORTAL_PATH, "org.freedesktop.portal.OpenURI", "OpenURI", "ssa{sv}", false};
    dbus_begin(w, serial, &call);
    dbus_string(w, "");
    dbus_string(w, uri);
    dbus_end_array(w, dbus_begin_array(w, 8));
}

void portal_write_show_items(dbus_writer *w, uint32_t serial, const char *uri) {
    dbus_call call = {FILE_MANAGER, "/org/freedesktop/FileManager1", FILE_MANAGER, "ShowItems", "ass", false};
    dbus_begin(w, serial, &call);
    dbus_array uris = dbus_begin_array(w, 4);
    dbus_string(w, uri);
    dbus_end_array(w, uris);
    dbus_string(w, "");
}

static int hex(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

char *portal_path_from_uri(const char *uri, size_t len) {
    if (len < 7 || strncasecmp(uri, "file://", 7)) return NULL;
    const char *rest = uri + 7, *end = uri + len;
    if (rest < end && *rest != '/') {
        if (end - rest < 10 || strncasecmp(rest, "localhost/", 10)) return NULL;
        rest += 9;
    }
    char *out = malloc((size_t)(end - rest) + 1);
    if (!out) return NULL;
    size_t n = 0;
    while (rest < end) {
        int hi = *rest == '%' && end - rest >= 3 ? hex(rest[1]) : -1, lo = hi >= 0 ? hex(rest[2]) : -1;
        if (lo >= 0) out[n++] = (char)(hi << 4 | lo), rest += 3;
        else out[n++] = *rest++;
    }
    out[n] = 0;
    return out;
}

char *portal_file_uri(const char *absolute) {
    size_t len = strlen(absolute);
    char *out = malloc(7 + len * 3 + 1);
    if (!out) return NULL;
    size_t at = (size_t)sprintf(out, "file://");
    for (const unsigned char *p = (const unsigned char *)absolute; *p; p++)
        if (isalnum(*p) || strchr("-_.~/", *p)) out[at++] = (char)*p;
        else at += (size_t)sprintf(out + at, "%%%02X", *p);
    out[at] = 0;
    return out;
}

bool portal_read_response(dbus_reader *body, char ***paths, size_t *count) {
    dbus_read_uint32(body);
    size_t end = dbus_read_array(body, "{sv}");
    while (body->pos < end && !body->bad) {
        dbus_align(body, 8);
        dbus_string_view key = dbus_read_string(body), kind = dbus_read_signature(body);
        if (!dbus_is(key, "uris") || !dbus_is(kind, "as")) {
            dbus_skip(body, kind.text, kind.len);
            continue;
        }
        size_t uris_end = dbus_read_array(body, "s");
        while (body->pos < uris_end && !body->bad) {
            dbus_string_view uri = dbus_read_string(body);
            char *local = portal_path_from_uri(uri.text, uri.len);
            if (!local) continue;
            char **grown = realloc(*paths, (*count + 1) * sizeof *grown);
            if (!grown) return free(local), false;
            *paths = grown, grown[(*count)++] = local;
        }
    }
    return !body->bad;
}

/* --- zenity and kdialog -------------------------------------------------------- */

typedef struct arg_list {
    const char *items[64];
    size_t len;
    fx__bytes strings; /* offsets into it, fixed into pointers at the end */
    size_t offsets[64];
    bool owned[64];
} arg_list;

static void add(arg_list *a, const char *literal) {
    if (a->len < FX_COUNT(a->items) - 1) a->items[a->len++] = literal;
}

/* A string of its own, built from printf's parts. */
static void add_printf(arg_list *a, const char *format, const char *x, const char *y) {
    if (a->len >= FX_COUNT(a->items) - 1) return;
    int n = snprintf(NULL, 0, format, x, y);
    if (n < 0 || !fx__bytes_reserve(&a->strings, (size_t)n + 1)) return;
    a->offsets[a->len] = a->strings.len, a->owned[a->len] = true;
    snprintf(a->strings.items + a->strings.len, (size_t)n + 1, format, x, y);
    a->strings.len += (size_t)n + 1;
    a->len++;
}

static void append_text(arg_list *a, const char *text) { fx__bytes_append(&a->strings, text, strlen(text)); }

char **portal_tool_args(linux_tool tool, const fx__dialog_request *r) {
    arg_list a = {0};
    char glob[256];
    if (tool == TOOL_ZENITY) {
        add(&a, "zenity"), add(&a, "--file-selection"), add(&a, "--separator=\n");
        if (r->folder) add(&a, "--directory");
        if (r->multiple) add(&a, "--multiple");
        if (r->title) add_printf(&a, "--title=%s%s", r->title, "");
        if (r->initial_folder) {
            size_t n = strlen(r->initial_folder);
            add_printf(&a, "--filename=%s%s", r->initial_folder, n && r->initial_folder[n - 1] == '/' ? "" : "/");
        }
        for (size_t i = 0; i < r->filter_count && a.len < FX_COUNT(a.items) - 1; i++) {
            a.offsets[a.len] = a.strings.len, a.owned[a.len++] = true;
            append_text(&a, "--file-filter="), append_text(&a, r->filters[i].name), append_text(&a, " |");
            for (size_t j = 0; j < r->filters[i].count; j++) {
                portal_caseless_glob(glob, sizeof glob, fx__bare_extension(r->filters[i].extensions[j]));
                append_text(&a, " "), append_text(&a, glob);
            }
            fx__bytes_append(&a.strings, "", 1);
        }
    } else {
        add(&a, "kdialog");
        if (r->title) add(&a, "--title"), add(&a, r->title);
        add(&a, r->folder ? "--getexistingdirectory" : "--getopenfilename");
        add(&a, r->initial_folder ? r->initial_folder : ".");
        if (!r->folder && r->filter_count) {
            a.offsets[a.len] = a.strings.len, a.owned[a.len++] = true;
            for (size_t i = 0; i < r->filter_count; i++) {
                if (i) append_text(&a, "\n");
                for (size_t j = 0; j < r->filters[i].count; j++) {
                    portal_caseless_glob(glob, sizeof glob, fx__bare_extension(r->filters[i].extensions[j]));
                    if (j) append_text(&a, " ");
                    append_text(&a, glob);
                }
                append_text(&a, "|"), append_text(&a, r->filters[i].name);
            }
            fx__bytes_append(&a.strings, "", 1);
        }
        if (!r->folder && r->multiple) add(&a, "--multiple"), add(&a, "--separate-output");
    }
    /* One block: the pointers, then every string - borrowed ones copied too. */
    size_t borrowed = 0;
    for (size_t i = 0; i < a.len; i++)
        if (!a.owned[i]) borrowed += strlen(a.items[i]) + 1;
    char **out = malloc((a.len + 1) * sizeof *out + a.strings.len + borrowed);
    if (!out) return free(a.strings.items), NULL;
    char *text = (char *)(out + a.len + 1);
    memcpy(text, a.strings.items ? a.strings.items : "", a.strings.len);
    char *more = text + a.strings.len;
    for (size_t i = 0; i < a.len; i++) {
        if (a.owned[i]) out[i] = text + a.offsets[i];
        else {
            size_t n = strlen(a.items[i]) + 1;
            out[i] = memcpy(more, a.items[i], n), more += n;
        }
    }
    out[a.len] = NULL;
    free(a.strings.items);
    return out;
}
