/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The freedesktop.org Trash specification: the file goes into files in
 * $XDG_DATA_HOME/Trash, and a .trashinfo of the same name into info beside
 * it, saying where it was and when it went - what a file manager's Restore
 * reads. The name is claimed by making that info file, which only one program
 * can, so two moving files of one name at once cannot take the same place. A
 * file on another file system than the home trash's is OTHER_DRIVE: moving it
 * there would be copying it. */
#include "fluxion_platform_linux_internal.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* Past this many files of one name a trash is refused rather than searched further. */
#define MOST_OF_ONE_NAME 10000

static bool unreserved(unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr("-_.!~*'()/", c);
}

/* Where it was, every byte a URL would not carry as it is written as %XX, and when. */
static char *info_text(const char *path) {
    size_t n = strlen(path);
    char *info = malloc(64 + n * 3);
    if (!info) return NULL;
    size_t at = (size_t)sprintf(info, "[Trash Info]\nPath=");
    for (const unsigned char *p = (const unsigned char *)path; *p; p++)
        if (unreserved(*p)) info[at++] = (char)*p;
        else at += (size_t)sprintf(info + at, "%%%02X", *p);
    time_t now = time(NULL);
    struct tm t;
    localtime_r(&now, &t);
    sprintf(info + at, "\nDeletionDate=%04d-%02d-%02dT%02d:%02d:%02d\n", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, FX_MIN(t.tm_sec, 59));
    return info;
}

static fx_platform_error move(const char *path, const char *trash) {
    char files[4096], record[4096];
    snprintf(files, sizeof files, "%s/files", trash);
    snprintf(record, sizeof record, "%s/info", trash);
    if ((mkdir(files, 0700) && errno != EEXIST) || (mkdir(record, 0700) && errno != EEXIST)) return FX_PLATFORM_REFUSED;
    char *info = info_text(path);
    if (!info) return FX_PLATFORM_OUT_OF_MEMORY;
    const char *name = strrchr(path, '/') + 1;
    fx_platform_error err = FX_PLATFORM_REFUSED;
    for (int number = 1; number <= MOST_OF_ONE_NAME; number++) {
        int a = number == 1 ? snprintf(files, sizeof files, "%s/files/%s", trash, name) : snprintf(files, sizeof files, "%s/files/%s.%d", trash, name, number);
        int b = number == 1 ? snprintf(record, sizeof record, "%s/info/%s.trashinfo", trash, name)
                            : snprintf(record, sizeof record, "%s/info/%s.%d.trashinfo", trash, name, number);
        if (a < 0 || b < 0 || (size_t)a >= sizeof files || (size_t)b >= sizeof record) break;
        if (!access(files, F_OK)) continue;
        /* The claim: made only if no other program made it first. */
        int fd = open(record, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
        if (fd < 0) {
            if (errno == EEXIST) continue;
            break;
        }
        size_t len = strlen(info);
        bool written = write(fd, info, len) == (ssize_t)len;
        close(fd);
        if (written && !rename(path, files)) {
            err = FX_PLATFORM_OK;
            break;
        }
        err = !written ? FX_PLATFORM_REFUSED : errno == EXDEV ? FX_PLATFORM_OTHER_DRIVE : errno == ENOENT ? FX_PLATFORM_NOT_FOUND : FX_PLATFORM_REFUSED;
        unlink(record);
        break;
    }
    free(info);
    return err;
}

static bool make_path(char *path) {
    for (char *p = path + 1; *p; p++)
        if (*p == '/') {
            *p = 0;
            bool ok = !mkdir(path, 0700) || errno == EEXIST;
            *p = '/';
            if (!ok) return false;
        }
    return !mkdir(path, 0700) || errno == EEXIST;
}

fx_platform_error fx_platform_trash(const char *path) {
    fx_platform_error err = fx__path_exists(path);
    if (err) return err;
    char trash[4096];
    if (fx_platform_folder_path(FX_PLATFORM_FOLDER_DATA, trash, sizeof trash - 8, NULL)) return FX_PLATFORM_UNSUPPORTED;
    strcat(trash, "/Trash");
    if (!make_path(trash)) return FX_PLATFORM_REFUSED;
    char *whole = fx__absolute_path(path);
    if (!whole) return FX_PLATFORM_OUT_OF_MEMORY;
    err = move(whole, trash);
    free(whole);
    return err;
}
