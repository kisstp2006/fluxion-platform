/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Handing over to the desktop: the freedesktop.org calls where a session bus
 * answers them - the portal's OpenURI, which a sandboxed program has to use,
 * and the file manager's ShowItems - and xdg-open otherwise. */
#include "fluxion_platform_linux_internal.h"

static fx_platform_error xdg_open(const char *target) {
    const char *argv[] = {"xdg-open", target, NULL};
    return linux_outcome_error(linux_run("xdg-open", argv));
}

fx_platform_error fx_platform_open_path(const char *path) {
    fx_platform_error err = fx__path_exists(path);
    if (err) return err;
    char *whole = fx__absolute_path(path);
    if (!whole) return FX_PLATFORM_OUT_OF_MEMORY;
    err = xdg_open(whole);
    free(whole);
    return err;
}

fx_platform_error fx_platform_show_in_folder(const char *path) {
    fx_platform_error err = fx__path_exists(path);
    if (err) return err;
    char *whole = fx__absolute_path(path), *uri = whole ? portal_file_uri(whole) : NULL;
    if (!uri) err = FX_PLATFORM_OUT_OF_MEMORY;
    else if (!linux_bus_ask(portal_write_show_items, uri)) {
        /* No file manager on the bus: its folder, opened. */
        char *slash = strrchr(whole, '/');
        if (slash != whole) *slash = 0;
        err = xdg_open(whole);
    }
    free(uri), free(whole);
    return err;
}

fx_platform_error fx_platform_open_url(const char *url) {
    return linux_bus_ask(portal_write_open_uri, url) ? FX_PLATFORM_OK : xdg_open(url);
}
