/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The XDG base directories - $XDG_CONFIG_HOME and the rest, a relative value
 * ignored as the spec says - and the documents folder user-dirs.dirs names in
 * the desktop's language; without one ~/Documents where it is there. */
#include "fluxion_platform_linux_internal.h"

#include <stdio.h>
#include <unistd.h>

/* parent/child into out, the parent's trailing slashes dropped. */
static fx_platform_error under(char *out, size_t cap, size_t *len, const char *parent, const char *child) {
    size_t p = strlen(parent);
    while (p > 1 && parent[p - 1] == '/') p--;
    char whole[4096];
    int n = snprintf(whole, sizeof whole, "%.*s/%s", (int)p, parent, child);
    if (n < 0 || (size_t)n >= sizeof whole) return FX_PLATFORM_NOT_FOUND;
    return fx__put_text(out, cap, len, whole, (size_t)n);
}

static fx_platform_error base(char *out, size_t cap, size_t *len, const char *name, const char *home, const char *fallback) {
    const char *set = getenv(name);
    if (set && set[0] == '/') return fx__put_text(out, cap, len, set, strlen(set));
    return under(out, cap, len, home, fallback);
}

/* One XDG_DOCUMENTS_DIR="..." line: $HOME/... or absolute, shell-escaped. */
static fx_platform_error user_dir(const char *contents, const char *home, char *out, size_t cap, size_t *len) {
    static const char key[] = "XDG_DOCUMENTS_DIR=\"";
    for (const char *line = contents; *line; line += strcspn(line, "\n"), line += *line == '\n') {
        while (*line == ' ' || *line == '\t') line++;
        if (strncmp(line, key, sizeof key - 1)) continue;
        const char *quoted = line + sizeof key - 1, *end = quoted + strcspn(quoted, "\n");
        while (end > quoted && end[-1] != '"') end--;
        if (end == quoted) continue;
        char value[4096];
        size_t n = 0;
        for (const char *p = quoted; p < end - 1 && n + 1 < sizeof value; p++) {
            if (*p == '\\' && p + 1 < end - 1) p++;
            value[n++] = *p;
        }
        value[n] = 0;
        if (!strncmp(value, "$HOME", 5)) {
            const char *tail = value + 5;
            while (*tail == '/') tail++;
            return *tail ? under(out, cap, len, home, tail) : fx__put_text(out, cap, len, home, strlen(home));
        }
        if (value[0] == '/') return fx__put_text(out, cap, len, value, n);
    }
    return FX_PLATFORM_NOT_FOUND;
}

static fx_platform_error documents(const char *home, char *out, size_t cap, size_t *len) {
    char config[4096], dirs[4096];
    if (base(config, sizeof config, NULL, "XDG_CONFIG_HOME", home, ".config") || snprintf(dirs, sizeof dirs, "%s/user-dirs.dirs", config) >= (int)sizeof dirs)
        return FX_PLATFORM_NOT_FOUND;
    fx__bytes contents = {0};
    if (!linux_read_file(dirs, &contents) && contents.items) {
        fx_platform_error err = user_dir(contents.items, home, out, cap, len);
        free(contents.items);
        if (err != FX_PLATFORM_NOT_FOUND) return err;
    } else free(contents.items);
    char guess[4096];
    if (!under(guess, sizeof guess, NULL, home, "Documents") && !access(guess, F_OK)) return fx__put_text(out, cap, len, guess, strlen(guess));
    return fx__put_text(out, cap, len, home, strlen(home));
}

fx_platform_error fx_platform_folder_path(fx_platform_folder which, char *out, size_t cap, size_t *len) {
    const char *home = getenv("HOME");
    if (!home || home[0] != '/') return FX_PLATFORM_NOT_FOUND;
    switch (which) {
    case FX_PLATFORM_FOLDER_HOME: return fx__put_text(out, cap, len, home, strlen(home));
    case FX_PLATFORM_FOLDER_DOCUMENTS: return documents(home, out, cap, len);
    case FX_PLATFORM_FOLDER_CONFIG: return base(out, cap, len, "XDG_CONFIG_HOME", home, ".config");
    case FX_PLATFORM_FOLDER_DATA: return base(out, cap, len, "XDG_DATA_HOME", home, ".local/share");
    case FX_PLATFORM_FOLDER_CACHE: return base(out, cap, len, "XDG_CACHE_HOME", home, ".cache");
    }
    return FX_PLATFORM_NOT_FOUND;
}
