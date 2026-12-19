/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The system's open dialog, IFileOpenDialog, on a thread of its own: it is
 * modal, and shown from the program's thread it would hold every event until
 * it closed. COM is ole32.dll's, opened for the first one. The request is turned
 * into UTF-16 before the thread starts; the thread writes only names and
 * count, read once it has ended. */
#define COBJMACROS
#include "fluxion_platform_win_internal.h"

#include <shobjidl.h>

static const GUID clsid_file_open_dialog = {0xDC1C5A9C, 0xE88A, 0x4DDE, {0xA5, 0xA1, 0x60, 0xF8, 0x2A, 0x20, 0xAE, 0xF7}};
static const GUID iid_file_open_dialog = {0xD57C7288, 0xD4AD, 0x4768, {0xBE, 0x02, 0x9D, 0x96, 0x95, 0x32, 0xD9, 0x60}};
static const GUID iid_shell_item = {0x43826D1E, 0xE718, 0x42EE, {0xBC, 0x55, 0xA1, 0xE2, 0x61, 0xC3, 0x7B, 0xFE}};

struct win_dialog {
    const win_ole *ole;
    HANDLE thread;
    HWND owner;
    fx_platform_window window;
    fx_platform_dialog id;
    FILEOPENDIALOGOPTIONS options;
    bool multiple;
    atomic_bool abandoned;
    wchar_t *title, *folder;
    COMDLG_FILTERSPEC *filters;
    UINT filter_count;
    wchar_t **names; /* the shell's, in COM's task memory */
    uint32_t count;
};

static void dialog_free(win_dialog *job) {
    if (job->thread) CloseHandle(job->thread);
    for (uint32_t i = 0; i < job->count; i++) job->ole->free(job->names[i]);
    if (job->names) job->ole->free(job->names);
    for (UINT i = 0; i < job->filter_count; i++) free((void *)job->filters[i].pszName), free((void *)job->filters[i].pszSpec);
    free(job->filters), free(job->title), free(job->folder), free(job);
}

static void keep(win_dialog *job, IShellItem *item) {
    wchar_t *name = NULL;
    if (SUCCEEDED(IShellItem_GetDisplayName(item, SIGDN_FILESYSPATH, &name)) && name) job->names[job->count++] = name;
}

static bool reserve(win_dialog *job, DWORD count) {
    return !count || (job->names = job->ole->alloc(count * sizeof *job->names)) != NULL;
}

static void ask(win_dialog *job) {
    IFileOpenDialog *box = NULL;
    if (FAILED(job->ole->create(&clsid_file_open_dialog, NULL, CLSCTX_INPROC_SERVER, &iid_file_open_dialog, (void **)&box))) return;
    FILEOPENDIALOGOPTIONS options = 0;
    bool ready = SUCCEEDED(IFileOpenDialog_GetOptions(box, &options)) && SUCCEEDED(IFileOpenDialog_SetOptions(box, options | job->options)) &&
                 (!job->filter_count || SUCCEEDED(IFileOpenDialog_SetFileTypes(box, job->filter_count, job->filters))) &&
                 (!job->title || SUCCEEDED(IFileOpenDialog_SetTitle(box, job->title)));
    IShellItem *start = NULL;
    if (ready && job->folder && SUCCEEDED(SHCreateItemFromParsingName(job->folder, NULL, &iid_shell_item, (void **)&start))) {
        IFileOpenDialog_SetFolder(box, start);
        IShellItem_Release(start);
    }
    if (ready && !atomic_load(&job->abandoned) && SUCCEEDED(IFileOpenDialog_Show(box, job->owner))) {
        if (job->multiple) {
            IShellItemArray *items = NULL;
            DWORD count = 0;
            if (SUCCEEDED(IFileOpenDialog_GetResults(box, &items)) && items) {
                if (SUCCEEDED(IShellItemArray_GetCount(items, &count)) && reserve(job, count))
                    for (DWORD i = 0; i < count; i++) {
                        IShellItem *item = NULL;
                        if (SUCCEEDED(IShellItemArray_GetItemAt(items, i, &item)) && item) keep(job, item), IShellItem_Release(item);
                    }
                IShellItemArray_Release(items);
            }
        } else {
            IShellItem *item = NULL;
            if (SUCCEEDED(IFileOpenDialog_GetResult(box, &item)) && item) {
                if (reserve(job, 1)) keep(job, item);
                IShellItem_Release(item);
            }
        }
    }
    IFileOpenDialog_Release(box);
}

static DWORD WINAPI run(void *param) {
    win_dialog *job = param;
    /* OLE, not bare COM: the dialog's view drags files and uses the clipboard. */
    if (FAILED(job->ole->ole_initialize(NULL))) return 0;
    ask(job);
    job->ole->ole_uninitialize();
    return 0;
}

static fx_platform_error prepare(win_dialog *job, const fx__dialog_request *request) {
    if (request->title && !(job->title = fx__win_wide(request->title, false))) return FX_PLATFORM_UNAVAILABLE;
    if (request->initial_folder) {
        if (!(job->folder = fx__win_wide(request->initial_folder, true))) return FX_PLATFORM_UNAVAILABLE;
        for (wchar_t *p = job->folder; *p; p++) /* the shell parses only backslashes */
            if (*p == '/') *p = '\\';
    }
    if (!request->filter_count) return FX_PLATFORM_OK;
    if (!(job->filters = calloc(request->filter_count, sizeof *job->filters))) return FX_PLATFORM_OUT_OF_MEMORY;
    for (; job->filter_count < request->filter_count; job->filter_count++) {
        const fx_platform_file_filter *filter = &request->filters[job->filter_count];
        char pattern[1024];
        fx__filter_pattern(filter, pattern, sizeof pattern);
        COMDLG_FILTERSPEC *spec = &job->filters[job->filter_count];
        spec->pszName = fx__win_wide(filter->name, false), spec->pszSpec = fx__win_wide(pattern, false);
        if (!spec->pszName || !spec->pszSpec) return job->filter_count++, FX_PLATFORM_OUT_OF_MEMORY;
    }
    return FX_PLATFORM_OK;
}

fx_platform_error fx__win_show_dialog(void *impl, const fx__dialog_request *request) {
    win_impl *self = impl;
    if (self->dialog) return FX_PLATFORM_UNAVAILABLE;
    const win_ole *ole = fx__win_ole();
    win_dialog *job = ole ? calloc(1, sizeof *job) : NULL;
    if (!job) return ole ? FX_PLATFORM_OUT_OF_MEMORY : FX_PLATFORM_UNAVAILABLE;
    job->ole = ole, job->window = request->window, job->id = request->id, job->multiple = request->multiple;
    job->owner = request->owner ? ((win_window *)request->owner)->hwnd : NULL;
    job->options = FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR | FOS_PATHMUSTEXIST | (request->folder ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST) |
                   (request->multiple ? FOS_ALLOWMULTISELECT : 0);
    fx_platform_error err = prepare(job, request);
    if (!err && !(job->thread = CreateThread(NULL, 0, run, job, 0, NULL))) err = FX_PLATFORM_UNAVAILABLE;
    if (err) return dialog_free(job), err;
    self->dialog = job;
    return FX_PLATFORM_OK;
}

/* Before the dialog is shown, its thread gives up of itself; after, closing its window is Cancel. */
static BOOL CALLBACK close_if_dialog(HWND hwnd, LPARAM param) {
    (void)param;
    wchar_t name[8];
    if (GetClassNameW(hwnd, name, FX_COUNT(name)) && !wcscmp(name, L"#32770")) PostMessageW(hwnd, WM_CLOSE, 0, 0);
    return TRUE;
}

static void close_dialog(win_dialog *job) {
    atomic_store(&job->abandoned, true);
    DWORD thread = GetThreadId(job->thread);
    if (thread) EnumThreadWindows(thread, close_if_dialog, 0);
}

void fx__win_dialog_owner_gone(win_impl *self, HWND owner) {
    if (self->dialog && self->dialog->owner == owner) close_dialog(self->dialog);
}

HANDLE fx__win_dialog_thread(win_impl *self) {
    return self->dialog ? self->dialog->thread : NULL;
}

/* The thread has ended: what it left becomes an event, paths in the pump's arena. */
void fx__win_dialog_pump(win_impl *self) {
    win_dialog *job = self->dialog;
    if (!job || WaitForSingleObject(job->thread, 0) != WAIT_OBJECT_0) return;
    self->dialog = NULL;
    fx_platform_event e = {.kind = FX_PLATFORM_EVENT_FILE_DIALOG, .window = job->window};
    e.paths.dialog = job->id;
    char **paths = job->count ? fx__arena_alloc(self->ctx, job->count * sizeof *paths) : NULL;
    for (uint32_t i = 0; paths && i < job->count; i++) {
        const uint16_t *name = (const uint16_t *)job->names[i];
        size_t n = wcslen(job->names[i]), len = fx__utf16_to_utf8_len(name, n, true);
        char *path = fx__arena_alloc(self->ctx, len + 1);
        if (!path) break;
        path[fx__utf16_to_utf8(name, n, path, len, true)] = 0;
        paths[e.paths.count++] = path;
    }
    e.paths.paths = (const char *const *)paths;
    fx__win_push(self, e);
    dialog_free(job);
}

/* Close the dialog and wait for its thread, answering what it sends here
 * meanwhile: giving the owner back its keyboard is a message across threads. */
void fx__win_dialogs_close(win_impl *self) {
    win_dialog *job = self->dialog;
    if (job) {
        for (;;) {
            close_dialog(job);
            if (MsgWaitForMultipleObjects(1, &job->thread, FALSE, 50, QS_SENDMESSAGE) == WAIT_OBJECT_0) break;
            MSG msg;
            PeekMessageW(&msg, NULL, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
        }
        dialog_free(job);
        self->dialog = NULL;
    }
}

fx_platform_error fx__win_chosen_file(void *impl, size_t index, const char *path, fx__bytes *out) {
    (void)impl, (void)index;
    wchar_t *name = fx__win_wide(path, true);
    if (!name) return FX_PLATFORM_UNAVAILABLE;
    HANDLE file = CreateFileW(name, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    free(name);
    if (file == INVALID_HANDLE_VALUE) return FX_PLATFORM_UNAVAILABLE;
    LARGE_INTEGER size;
    fx_platform_error err = GetFileSizeEx(file, &size) && !fx__bytes_reserve(out, (size_t)size.QuadPart) ? FX_PLATFORM_OUT_OF_MEMORY : FX_PLATFORM_OK;
    for (DWORD got = 1; !err && got;) {
        if (!fx__bytes_reserve(out, 64 * 1024)) err = FX_PLATFORM_OUT_OF_MEMORY;
        else if (!ReadFile(file, out->items + out->len, (DWORD)FX_MIN(out->cap - out->len - 1, (size_t)1 << 30), &got, NULL)) err = FX_PLATFORM_UNAVAILABLE;
        else out->len += got;
    }
    CloseHandle(file);
    return err;
}
