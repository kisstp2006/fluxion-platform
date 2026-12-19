/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* A drop's text/uri-list - one URI a line, # lines comments - made the
 * local paths it names: file:/path, file:///path or file://localhost/path,
 * percent-decoded; a %00 or another host's file is left out. */
#include "fluxion_platform_linux_internal.h"

#include <strings.h>

static int hex(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/* The path in [uri, end), decoded into the arena; NULL if not a local file. */
static char *local_path(fx_platform_context *ctx, const char *uri, const char *end) {
    if (end - uri < 6 || strncasecmp(uri, "file:", 5)) return NULL;
    const char *p = uri + 5;
    if (end - p >= 2 && p[0] == '/' && p[1] == '/') {
        const char *host = p + 2, *slash = memchr(host, '/', (size_t)(end - host));
        if (!slash || (slash > host && !(slash - host == 9 && !strncasecmp(host, "localhost", 9)))) return NULL;
        p = slash;
    } else if (*p != '/') return NULL;
    char *out = fx__arena_alloc(ctx, (size_t)(end - p) + 1), *o = out;
    if (!out) return NULL;
    for (; p < end; p++) {
        if (*p != '%') {
            *o++ = *p;
            continue;
        }
        int high = p + 2 < end ? hex(p[1]) : -1, low = high >= 0 ? hex(p[2]) : -1;
        if (low < 0 || (high | low) == 0) return NULL;
        *o++ = (char)(high << 4 | low), p += 2;
    }
    *o = 0;
    return out;
}

size_t linux_push_drop(fx_platform_context *ctx, fx_platform_window id, const char *text, size_t len, double x, double y) {
    size_t lines = 1;
    for (size_t i = 0; i < len; i++) lines += text[i] == '\n';
    const char **paths = fx__arena_alloc(ctx, lines * sizeof *paths);
    size_t count = 0;
    for (const char *p = text, *end = text + len; paths && p < end;) {
        const char *line = p, *stop = memchr(p, '\n', (size_t)(end - p));
        if (!stop) stop = end;
        p = stop + 1;
        while (line < stop && strchr(" \t\r", *line)) line++;
        while (stop > line && strchr(" \t\r", stop[-1])) stop--;
        if (line == stop || *line == '#') continue;
        char *path = local_path(ctx, line, stop);
        if (path) paths[count++] = path;
    }
    if (!count) return 0;
    fx_platform_event e = {.kind = FX_PLATFORM_EVENT_DROP, .window = id};
    e.paths.paths = paths, e.paths.count = count, e.paths.x = x, e.paths.y = y;
    fx__push(ctx, &e);
    return count;
}
