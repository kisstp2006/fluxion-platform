/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* A page's places: web.js's file system keeps what the program writes under
 * /user, kept with the page, and what can be made again under /tmp; fonts
 * are the files the page put in /fonts. A link opens in a new tab. The
 * culture is the browser's: it has no ICU to lend, but says the language,
 * the offset and the zone itself. */
#include "fluxion_platform_web_internal.h"

fx_platform_error fx_platform_folder_path(fx_platform_folder which, char *out, size_t cap, size_t *len) {
    const char *path = which == FX_PLATFORM_FOLDER_CACHE ? "/tmp" : "/user";
    return fx__put_text(out, cap, len, path, strlen(path));
}

fx_platform_error fx_platform_font_path(fx_platform_font which, char *out, size_t cap, size_t *len, uint32_t *index) {
    static const fx__known_file ui[] = {{"/fonts/ui.ttf", 0}}, mono[] = {{"/fonts/mono.ttf", 0}, {"/fonts/ui.ttf", 0}};
    static const fx__known_file emoji[] = {{"/fonts/emoji.ttf", 0}}, flags[] = {{"/fonts/emoji-flags.ttf", 0}};
    static const fx__known_file *const lists[] = {ui, mono, emoji, flags};
    static const size_t counts[] = {FX_COUNT(ui), FX_COUNT(mono), FX_COUNT(emoji), FX_COUNT(flags)};
    if (index) *index = 0;
    return (size_t)which < FX_COUNT(lists) ? fx__first_file(lists[which], counts[which], out, cap, len, index) : FX_PLATFORM_NOT_FOUND;
}

fx_platform_error fx_platform_open_url(const char *url) {
    return web_open_url(url, (uint32_t)strlen(url)) ? FX_PLATFORM_OK : FX_PLATFORM_REFUSED;
}

bool fx__icu_open(fx_dyn_resolver *resolver, char suffix[8]) {
    (void)resolver;
    suffix[0] = 0;
    return false;
}

size_t fx__native_locale(char out[FX_PLATFORM_MAX_TAG]) {
    uint32_t n = web_locale_tag(out, FX_PLATFORM_MAX_TAG - 1);
    if (!n || n >= FX_PLATFORM_MAX_TAG) return memcpy(out, "en-US", 6), 5;
    out[n] = 0;
    return n;
}

int32_t fx__native_offset(int64_t unix_ms) {
    return web_utc_offset((double)unix_ms);
}

size_t fx__native_zone(char *out, size_t cap) {
    if (!cap) return 0;
    uint32_t n = FX_MIN(web_time_zone(out, (uint32_t)FX_MIN(cap - 1, UINT32_MAX)), (uint32_t)(cap - 1));
    out[n] = 0;
    return n;
}
