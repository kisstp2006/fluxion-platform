/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The known folders, as the shell says where they are: documents redirected
 * to OneDrive are where a program finds them. Settings and data go in the
 * roaming profile, which follows the person; what can be made again in the
 * local one. */
#include "fluxion_platform_win_internal.h"

#include <shlobj.h>

static const GUID known[] = {
    {0x5E6C858F, 0x0E22, 0x4760, {0x9A, 0xFE, 0xEA, 0x33, 0x17, 0xB6, 0x71, 0x73}}, /* the profile */
    {0xFDD39AD0, 0x238F, 0x46AF, {0xAD, 0xB4, 0x6C, 0x85, 0x48, 0x03, 0x69, 0xC7}}, /* documents */
    {0x3EB685DB, 0x65F9, 0x4CF6, {0xA0, 0x3A, 0xE3, 0xEF, 0x65, 0x72, 0x9F, 0x3D}}, /* roaming app data */
    {0x3EB685DB, 0x65F9, 0x4CF6, {0xA0, 0x3A, 0xE3, 0xEF, 0x65, 0x72, 0x9F, 0x3D}},
    {0xF1B32785, 0x6FBA, 0x4FCF, {0x9D, 0x55, 0x7B, 0x8E, 0x7F, 0x15, 0x70, 0x91}}, /* local app data */
};

fx_platform_error fx_platform_folder_path(fx_platform_folder which, char *out, size_t cap, size_t *len) {
    if ((size_t)which >= FX_COUNT(known)) return FX_PLATFORM_NOT_FOUND;
    const win_ole *ole = fx__win_ole();
    if (!ole) return FX_PLATFORM_UNSUPPORTED;
    wchar_t *found = NULL;
    fx_platform_error err = SUCCEEDED(SHGetKnownFolderPath(&known[which], 0, NULL, &found)) && found ? fx__win_put_wide(out, cap, len, found, wcslen(found))
                                                                                                  : FX_PLATFORM_NOT_FOUND;
    ole->free(found);
    return err;
}
