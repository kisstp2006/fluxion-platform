/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Paths on a POSIX system: made whole without following links - a link moved
 * to the trash is the link, not what it points at - and the first of a list of
 * the places a system keeps a file that is there. */
#include "fluxion_platform_posix_internal.h"

#include <errno.h>
#include <limits.h>
#include <unistd.h>

char *fx__absolute_path(const char *path) {
    char here[PATH_MAX] = "";
    if (path[0] != '/' && !getcwd(here, sizeof here)) return NULL;
    size_t base = strlen(here), len = strlen(path);
    char *out = malloc(base + len + 2);
    if (!out) return NULL;
    size_t at = 0;
    /* Each part of here, then of path, onto out: "." dropped, ".." taking the last one off. */
    for (int round = 0; round < 2; round++) {
        const char *p = round ? path : here;
        while (*p) {
            while (*p == '/') p++;
            size_t n = strcspn(p, "/");
            if (n == 2 && p[0] == '.' && p[1] == '.') {
                while (at && out[at - 1] != '/') at--;
                if (at) at--;
            } else if (n && !(n == 1 && p[0] == '.')) {
                out[at++] = '/';
                memcpy(out + at, p, n);
                at += n;
            }
            p += n;
        }
    }
    if (!at) out[at++] = '/';
    out[at] = 0;
    return out;
}

fx_platform_error fx__path_exists(const char *path) {
    if (!access(path, F_OK)) return FX_PLATFORM_OK;
    return errno == ENOENT || errno == ENOTDIR ? FX_PLATFORM_NOT_FOUND : FX_PLATFORM_REFUSED;
}

fx_platform_error fx__first_file(const fx__known_file *files, size_t count, char *out, size_t cap, size_t *len, uint32_t *index) {
    for (size_t i = 0; i < count; i++) {
        if (access(files[i].path, F_OK)) continue;
        if (index) *index = files[i].index;
        return fx__put_text(out, cap, len, files[i].path, strlen(files[i].path));
    }
    return FX_PLATFORM_NOT_FOUND;
}
