/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The Recycle Bin, through SHFileOperationW with "allow undo": the call
 * Explorer's own Delete makes. Something the bin cannot take - on a drive with
 * none, or too big for it - is asked about by the shell before it is deleted
 * for good, rather than deleted without a word. */
#include "fluxion_platform_win_internal.h"

#include <shellapi.h>

fx_platform_error fx_platform_trash(const char *path) {
    wchar_t *whole;
    fx_platform_error err = fx__win_full_path(path, &whole);
    if (err) return err;
    SHFILEOPSTRUCTW op = {0};
    op.wFunc = FO_DELETE, op.pFrom = whole;
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI | FOF_WANTNUKEWARNING;
    int result = SHFileOperationW(&op);
    free(whole);
    if (op.fAnyOperationsAborted) return FX_PLATFORM_CANCELLED;
    return result ? FX_PLATFORM_REFUSED : FX_PLATFORM_OK;
}
