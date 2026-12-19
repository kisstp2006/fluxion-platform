/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* What fontconfig makes of sans-serif, monospace and emoji, as a toolkit
 * would ask it; without fontconfig, where Debian, Fedora and Arch put the
 * fonts a desktop always has. Flags are in the emoji font here. */
#include "fluxion_platform_linux_internal.h"

#include <strings.h>

#define FC_CALLS(X, O)                                                     \
    X(void *, FcNameParse, (const char *name))                             \
    X(int, FcConfigSubstitute, (void *config, void *pattern, int kind))    \
    X(void, FcDefaultSubstitute, (void *pattern))                          \
    X(void *, FcFontMatch, (void *config, void *pattern, int *result))     \
    X(int, FcPatternGetString, (void *pattern, const char *object, int n, const char **out)) \
    X(int, FcPatternGetInteger, (void *pattern, const char *object, int n, int *out))        \
    X(void, FcPatternDestroy, (void *pattern))
FX_CALLS(fc_calls, FC_CALLS);

static const fx__known_file ui_files[] = {
    {"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 0},        {"/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf", 0},
    {"/usr/share/fonts/TTF/DejaVuSans.ttf", 0},                    {"/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf", 0},
    {"/usr/share/fonts/google-noto/NotoSans-Regular.ttf", 0},      {"/usr/share/fonts/noto/NotoSans-Regular.ttf", 0},
    {"/usr/share/fonts/liberation/LiberationSans-Regular.ttf", 0},
};
static const fx__known_file mono_files[] = {
    {"/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf", 0},          {"/usr/share/fonts/dejavu-sans-mono-fonts/DejaVuSansMono.ttf", 0},
    {"/usr/share/fonts/TTF/DejaVuSansMono.ttf", 0},                      {"/usr/share/fonts/truetype/noto/NotoSansMono-Regular.ttf", 0},
    {"/usr/share/fonts/google-noto/NotoSansMono-Regular.ttf", 0},        {"/usr/share/fonts/noto/NotoSansMono-Regular.ttf", 0},
    {"/usr/share/fonts/liberation/LiberationMono-Regular.ttf", 0},
};
static const fx__known_file emoji_files[] = {
    {"/usr/share/fonts/truetype/noto/NotoColorEmoji.ttf", 0},               {"/usr/share/fonts/google-noto-color-emoji-fonts/NotoColorEmoji.ttf", 0},
    {"/usr/share/fonts/google-noto-emoji/NotoColorEmoji.ttf", 0},           {"/usr/share/fonts/noto/NotoColorEmoji.ttf", 0},
    {"/usr/share/fonts/TTF/NotoColorEmoji.ttf", 0},                         {"/usr/share/fonts/noto-emoji/NotoColorEmoji.ttf", 0},
};

static bool has_emoji(const char *path) {
    const char *name = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
    for (; *name; name++)
        if (!strncasecmp(name, "emoji", 5)) return true;
    return false;
}

static fx_platform_error match(const char *family, char *out, size_t cap, size_t *len, uint32_t *index) {
    static const fx_dyn_field fields[] = FX_CALL_FIELDS(FC_CALLS);
    static const char *const names[] = {"libfontconfig.so.1", "libfontconfig.so"};
    fc_calls fc;
    fx_dyn_handle lib = fx__bind(names, FX_COUNT(names), fields, FX_COUNT(fields), fc.procs);
    if (!lib) return FX_PLATFORM_NOT_FOUND;
    fx_platform_error err = FX_PLATFORM_NOT_FOUND;
    void *pattern = fc.FcNameParse(family), *found = NULL;
    int result = 0, at = 0;
    const char *file = NULL;
    if (pattern && fc.FcConfigSubstitute(NULL, pattern, 0)) {
        fc.FcDefaultSubstitute(pattern);
        found = fc.FcFontMatch(NULL, pattern, &result);
    }
    if (found && !fc.FcPatternGetString(found, "file", 0, &file) && file && (strcmp(family, "emoji") || has_emoji(file))) {
        if (fc.FcPatternGetInteger(found, "index", 0, &at)) at = 0;
        if (index) *index = (uint32_t)FX_MAX(at, 0);
        err = fx__put_text(out, cap, len, file, strlen(file));
    }
    if (found) fc.FcPatternDestroy(found);
    if (pattern) fc.FcPatternDestroy(pattern);
    fx_dyn_close(lib);
    return err;
}

fx_platform_error fx_platform_font_path(fx_platform_font which, char *out, size_t cap, size_t *len, uint32_t *index) {
    if (index) *index = 0;
    static const char *const families[] = {"sans-serif", "monospace", "emoji"};
    static const fx__known_file *const lists[] = {ui_files, mono_files, emoji_files};
    static const size_t counts[] = {FX_COUNT(ui_files), FX_COUNT(mono_files), FX_COUNT(emoji_files)};
    if ((size_t)which >= FX_COUNT(families)) return FX_PLATFORM_NOT_FOUND;
    fx_platform_error err = match(families[which], out, cap, len, index);
    return err == FX_PLATFORM_NOT_FOUND ? fx__first_file(lists[which], counts[which], out, cap, len, index) : err;
}
