/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The culture's Windows part: ICU is icu.dll, beside the rest of the system
 * since Windows 10 1903, its C names unversioned; without it the locale is
 * the one the person chose, and the time zone's offset Windows' own for now. */
#include "fluxion_platform_win_internal.h"

bool fx__icu_open(fx_dyn_resolver *resolver, char suffix[8]) {
    suffix[0] = 0;
    return fx_dyn_open_system("icu.dll", &resolver->library) == FX_DYN_OK;
}

size_t fx__native_locale(char out[FX_PLATFORM_MAX_TAG]) {
    wchar_t wide[LOCALE_NAME_MAX_LENGTH];
    int len = GetUserDefaultLocaleName(wide, LOCALE_NAME_MAX_LENGTH);
    size_t n = len > 1 ? fx__utf16_to_utf8((const uint16_t *)wide, (size_t)len - 1, out, FX_PLATFORM_MAX_TAG - 1, false) : 0;
    if (!n) memcpy(out, "en-US", n = 5);
    out[n] = 0;
    return n;
}

/* The rule for now, where ICU would give the one for any moment. */
int32_t fx__native_offset(int64_t unix_ms) {
    (void)unix_ms;
    TIME_ZONE_INFORMATION info;
    DWORD which = GetTimeZoneInformation(&info);
    if (which == TIME_ZONE_ID_INVALID) return 0;
    return -(int32_t)(info.Bias + (which == TIME_ZONE_ID_DAYLIGHT ? info.DaylightBias : info.StandardBias)) * 60;
}
