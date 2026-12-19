/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* What a sandboxed system - a phone, a browser - does not let a program do:
 * move a file to a trash, or hand a file or its folder to another program. */
#include "fluxion_platform_posix_internal.h"

fx_platform_error fx_platform_trash(const char *path) {
    (void)path;
    return FX_PLATFORM_UNSUPPORTED;
}

fx_platform_error fx_platform_open_path(const char *path) {
    (void)path;
    return FX_PLATFORM_UNSUPPORTED;
}

fx_platform_error fx_platform_show_in_folder(const char *path) {
    (void)path;
    return FX_PLATFORM_UNSUPPORTED;
}
