/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The culture's part on Linux and Android. Android 12 and later give apps the
 * system's ICU as libicu.so, its C names unversioned; a Linux has two
 * libraries named with their major version, and every C name with it too -
 * udat_open_74 - unless it was built without. Without ICU the locale is
 * LC_ALL, LC_TIME or LANG, and the offset localtime_r's. */
#include "fluxion_platform_posix_internal.h"

#include <stdio.h>
#include <time.h>

#if FX_PLATFORM_ANDROID

bool fx__icu_open(fx_dyn_resolver *resolver, char suffix[8]) {
    suffix[0] = 0;
    return fx_dyn_open("libicu.so", &resolver->library) == FX_DYN_OK;
}

#else

static fx_dyn_handle icu_libraries[2];

static fx_dyn_proc either(void *context, const char *name) {
    (void)context;
    fx_dyn_proc found = fx_dyn_symbol(icu_libraries[0], name);
    return found ? found : fx_dyn_symbol(icu_libraries[1], name);
}

bool fx__icu_open(fx_dyn_resolver *resolver, char suffix[8]) {
    for (int version = 90; version >= 50; version--) {
        char common[32], dates[32];
        snprintf(common, sizeof common, "libicuuc.so.%d", version);
        snprintf(dates, sizeof dates, "libicui18n.so.%d", version);
        if (fx_dyn_open(common, &icu_libraries[0]) != FX_DYN_OK) continue;
        if (fx_dyn_open(dates, &icu_libraries[1]) != FX_DYN_OK) {
            fx_dyn_close(icu_libraries[0]);
            continue;
        }
        snprintf(suffix, 8, "_%d", version);
        resolver->resolve = either;
        return true;
    }
    return false;
}

#endif

/* hu_HU.UTF-8 or hu_HU@euro as hu-HU; C and POSIX as English. */
size_t fx__native_locale(char out[FX_PLATFORM_MAX_TAG]) {
    static const char *const names[] = {"LC_ALL", "LC_TIME", "LANG"};
    for (size_t i = 0; i < FX_COUNT(names); i++) {
        const char *value = getenv(names[i]);
        if (!value || !*value) continue;
        size_t n = strcspn(value, ".@");
        if (!n || n >= FX_PLATFORM_MAX_TAG || (n == 1 && value[0] == 'C') || (n == 5 && !memcmp(value, "POSIX", 5))) break;
        for (size_t j = 0; j < n; j++) out[j] = value[j] == '_' ? '-' : value[j];
        out[n] = 0;
        return n;
    }
    memcpy(out, "en-US", 6);
    return 5;
}

int32_t fx__native_offset(int64_t unix_ms) {
    time_t seconds = (time_t)(unix_ms >= 0 ? unix_ms / 1000 : -((999 - unix_ms) / 1000));
    struct tm parts;
    return localtime_r(&seconds, &parts) ? (int32_t)parts.tm_gmtoff : 0;
}
