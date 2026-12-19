/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* A culture: one locale's names and patterns, read once from the system's ICU,
 * and its way of counting and saying how long ago, asked each time. Where
 * there is no ICU it is English as the United States writes it - what CLDR's
 * en-US says. Finding ICU is the backend's (fx__icu_open); what is asked of
 * it is the same on every system. */
#include "fluxion_platform_internal.h"

#include <stdio.h>

typedef uint16_t UChar;
typedef int32_t UErrorCode; /* above nought a failure, below it a warning */

enum {
    UDAT_NONE = -1, UDAT_SHORT = 3, UDAT_PATTERN = -2, UCAL_GREGORIAN = 1, UCAL_FIRST_DAY_OF_WEEK = 1, UCAL_MINIMAL_DAYS = 2,
    UCAL_ZONE_OFFSET = 15, UCAL_DST_OFFSET = 16, CAPITALIZATION_NONE = 1 << 8, ULISTFMT_UNITS = 2,
};

/* The calls, as ICU names them. The number and list calls came later than the rest, and a system without them still formats dates. */
#define ICU_CALLS(X)                                                                                                   \
    X(void *, udat_open, (int, int, const char *, const UChar *, int32_t, const UChar *, int32_t, UErrorCode *), 0)    \
    X(void, udat_close, (void *), 0)                                                                                   \
    X(int32_t, udat_toPattern, (void *, int8_t, UChar *, int32_t, UErrorCode *), 0)                                    \
    X(int32_t, udat_getSymbols, (void *, int, int32_t, UChar *, int32_t, UErrorCode *), 0)                             \
    X(int32_t, udat_format, (void *, double, UChar *, int32_t, void *, UErrorCode *), 0)                               \
    X(void *, udatpg_open, (const char *, UErrorCode *), 0)                                                            \
    X(void, udatpg_close, (void *), 0)                                                                                 \
    X(int32_t, udatpg_getBestPattern, (void *, const UChar *, int32_t, UChar *, int32_t, UErrorCode *), 0)             \
    X(void *, ureldatefmt_open, (const char *, void *, int, int, UErrorCode *), 0)                                     \
    X(void, ureldatefmt_close, (void *), 0)                                                                            \
    X(int32_t, ureldatefmt_format, (void *, double, int, UChar *, int32_t, UErrorCode *), 0)                           \
    X(int32_t, ureldatefmt_formatNumeric, (void *, double, int, UChar *, int32_t, UErrorCode *), 0)                    \
    X(void *, uplrules_open, (const char *, UErrorCode *), 0)                                                          \
    X(void, uplrules_close, (void *), 0)                                                                               \
    X(int32_t, uplrules_select, (void *, double, UChar *, int32_t, UErrorCode *), 0)                                   \
    X(void *, ucal_open, (const UChar *, int32_t, const char *, int, UErrorCode *), 0)                                 \
    X(void, ucal_close, (void *), 0)                                                                                   \
    X(int32_t, ucal_getAttribute, (void *, int), 0)                                                                    \
    X(void, ucal_setMillis, (void *, double, UErrorCode *), 0)                                                         \
    X(int32_t, ucal_get, (void *, int, UErrorCode *), 0)                                                               \
    X(int32_t, ucal_getDefaultTimeZone, (UChar *, int32_t, UErrorCode *), 0)                                           \
    X(const char *, uloc_getDefault, (void), 0)                                                                        \
    X(int32_t, uloc_forLanguageTag, (const char *, char *, int32_t, int32_t *, UErrorCode *), 0)                       \
    X(int32_t, uloc_toLanguageTag, (const char *, char *, int32_t, int8_t, UErrorCode *), 0)                           \
    X(int32_t, uloc_getBaseName, (const char *, char *, int32_t, UErrorCode *), 0)                                     \
    X(void *, unumf_openForSkeletonAndLocale, (const UChar *, int32_t, const char *, UErrorCode *), 1)                 \
    X(void, unumf_close, (void *), 1)                                                                                  \
    X(void *, unumf_openResult, (UErrorCode *), 1)                                                                     \
    X(void, unumf_closeResult, (void *), 1)                                                                            \
    X(void, unumf_formatDouble, (void *, double, void *, UErrorCode *), 1)                                             \
    X(int32_t, unumf_resultToString, (void *, UChar *, int32_t, UErrorCode *), 1)                                      \
    X(void *, ulistfmt_openForType, (const char *, int, int, UErrorCode *), 1)                                         \
    X(void, ulistfmt_close, (void *), 1)                                                                               \
    X(int32_t, ulistfmt_format, (void *, const UChar *const *, const int32_t *, int32_t, UChar *, int32_t, UErrorCode *), 1)

#define ICU_FIELD(ret, name, params, optional) ret(*name) params;
#define ICU_NAME(ret, name, params, optional) {#name, NULL, 0, optional, 0},
#define ICU_ONE(ret, name, params, optional) +1

typedef union icu_calls {
    struct {
        ICU_CALLS(ICU_FIELD)
    } c;
    fx_dyn_proc procs[0 ICU_CALLS(ICU_ONE)];
} icu_calls;

static icu_calls icu_table;
static bool icu_tried, icu_there;
static void *zone_calendar;

/* The system's ICU, found the first time it is asked for, and kept. */
static const icu_calls *icu(void) {
    if (!icu_tried) {
        icu_tried = true;
        static const fx_dyn_field fields[] = {ICU_CALLS(ICU_NAME)};
        fx_dyn_resolver resolver = {0};
        char suffix[8] = "";
        if (fx__icu_open(&resolver, suffix)) {
            const char *const suffixes[1] = {suffix};
            fx_dyn_naming naming = {NULL, suffixes, suffix[0] ? 1 : 0, FX_DYN_CAPITALIZE_NEVER, 0};
            icu_there = fx_dyn_load_fields(&resolver, fields, FX_COUNT(fields), &naming, icu_table.procs, NULL) == FX_DYN_OK;
        }
    }
    return icu_there ? &icu_table : NULL;
}

/* --- Writing text out ---------------------------------------------------- */

static size_t put(char *out, size_t cap, const char *text, size_t len) {
    if (!cap) return 0;
    size_t n = fx__utf8_truncate(text, len, cap - 1);
    memcpy(out, text, n);
    out[n] = 0;
    return n;
}

static size_t put_wide(char *out, size_t cap, const UChar *wide, int32_t len) {
    if (!cap) return 0;
    size_t n = fx__utf16_to_utf8(wide, (size_t)len, out, cap - 1, false);
    out[n] = 0;
    return n;
}

/* What an ICU call that writes UTF-16 said, kept if it said anything. */
#define SAID(len, wide, status) ((status) <= 0 && (len) > 0 && (len) <= (int32_t)FX_COUNT(wide))

static size_t put_number(char *out, size_t cap, double value) {
    int n = snprintf(out, cap, "%.15g", value);
    return n < 0 ? 0 : FX_MIN((size_t)n, cap ? cap - 1 : 0);
}

static size_t wide_of(const char *text, UChar *out, size_t cap) {
    ptrdiff_t n = fx__utf8_to_utf16(text, strlen(text), out, cap, false, false);
    return n < 0 ? 0 : (size_t)n;
}

/* --- English, where there is nothing to ask -------------------------------- */

typedef struct culture_names {
    const char *months[2][3][12], *weekdays[2][3][7], *day_periods[2], *eras[2][2], *quarters[2][4];
    const char *date_times[4][4], *dates[4], *times[4];
} culture_names;

struct fx_platform_culture {
    culture_names names;
    char tag[FX_PLATFORM_MAX_TAG];
    bool from_system, twelve_hours;
    uint8_t first_weekday, minimal_days;
    char *text;  /* the system's names and patterns, one after another */
    char id[128]; /* ICU's id for it; "" for English */
    void *relative[3], *plurals, *generator, *units[8][3], *lists[3];
};

#define ENGLISH_MONTHS                                                                                                                           \
    {{"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"},              \
     {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"},                                                       \
     {"J", "F", "M", "A", "M", "J", "J", "A", "S", "O", "N", "D"}}
#define ENGLISH_WEEKDAYS                                                                                                                         \
    {{"Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"},                                                             \
     {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"},                                                                                          \
     {"M", "T", "W", "T", "F", "S", "S"}}
#define ENGLISH_DATE_LONG(d) d " 'at' "
#define ENGLISH_DATE_SHORT(d) d ", "
#define ENGLISH_TIMES(join) {join "h:mm:ss a zzzz", join "h:mm:ss a z", join "h:mm:ss a", join "h:mm a"}

static const culture_names english = {
    .months = {ENGLISH_MONTHS, ENGLISH_MONTHS},
    .weekdays = {ENGLISH_WEEKDAYS, ENGLISH_WEEKDAYS},
    .day_periods = {"AM", "PM"},
    .eras = {{"Before Christ", "Anno Domini"}, {"BC", "AD"}},
    .quarters = {{"1st quarter", "2nd quarter", "3rd quarter", "4th quarter"}, {"Q1", "Q2", "Q3", "Q4"}},
    /* With "at" for the two longer date styles, and a comma for the two shorter. */
    .date_times = {ENGLISH_TIMES(ENGLISH_DATE_LONG("EEEE, MMMM d, y")), ENGLISH_TIMES(ENGLISH_DATE_LONG("MMMM d, y")),
                   ENGLISH_TIMES(ENGLISH_DATE_SHORT("MMM d, y")), ENGLISH_TIMES(ENGLISH_DATE_SHORT("M/d/yy"))},
    .dates = {"EEEE, MMMM d, y", "MMMM d, y", "MMM d, y", "M/d/yy"},
    .times = ENGLISH_TIMES(""),
};

static const char *const unit_names[8] = {"second", "minute", "hour", "day", "week", "month", "quarter", "year"};

static void be_english(fx_platform_culture *c) {
    free(c->text);
    *c = (fx_platform_culture){.names = english, .tag = "en-US", .first_weekday = 7, .minimal_days = 1, .twelve_hours = true};
}

static size_t english_amount(char *out, size_t cap, double value, fx_platform_time_unit unit, fx_platform_width width) {
    static const char *const short_names[8] = {"sec", "min", "hr", "day", "wk", "mth", "qtr", "yr"};
    static const char *const narrow_names[8] = {"s", "m", "h", "d", "w", "m", "q", "y"};
    char number[32];
    put_number(number, sizeof number, value);
    int n = width == FX_PLATFORM_WIDE        ? snprintf(out, cap, "%s %s%s", number, unit_names[unit], value == 1 ? "" : "s")
            : width == FX_PLATFORM_NARROW    ? snprintf(out, cap, "%s%s", number, narrow_names[unit])
                                             : snprintf(out, cap, "%s %s", number, short_names[unit]);
    return n < 0 || !cap ? 0 : FX_MIN((size_t)n, cap - 1);
}

static size_t english_relative(char *out, size_t cap, double value, fx_platform_time_unit unit, bool numeric) {
    if (!numeric) {
        static const char *const days[3] = {"yesterday", "today", "tomorrow"};
        static const char *const which[3] = {"last", "this", "next"};
        if (value == 0 && unit == FX_PLATFORM_SECONDS) return put(out, cap, "now", 3);
        if (unit == FX_PLATFORM_DAYS && (value == -1 || value == 0 || value == 1)) return put(out, cap, days[(int)value + 1], strlen(days[(int)value + 1]));
        if (unit > FX_PLATFORM_HOURS && (value == -1 || value == 0 || value == 1)) {
            int n = snprintf(out, cap, "%s %s", which[(int)value + 1], unit_names[unit]);
            return n < 0 || !cap ? 0 : FX_MIN((size_t)n, cap - 1);
        }
    }
    char counted[48];
    english_amount(counted, sizeof counted, value < 0 ? -value : value, unit, FX_PLATFORM_WIDE);
    int n = snprintf(out, cap, value < 0 ? "%s ago" : "in %s", counted);
    return n < 0 || !cap ? 0 : FX_MIN((size_t)n, cap - 1);
}

/* --- From the system --------------------------------------------------------- */

static bool tag_of(const icu_calls *lib, const char *id, char out[FX_PLATFORM_MAX_TAG]) {
    UErrorCode status = 0;
    int32_t len = lib->c.uloc_toLanguageTag(id, out, FX_PLATFORM_MAX_TAG - 1, 0, &status);
    if (status > 0 || len <= 0) return false;
    out[len] = 0;
    return true;
}

/* While a culture is read, a name is its offset in the text; made a pointer at the end, when the text has stopped moving. */
static bool keep(fx__bytes *text, const char **slot, const UChar *wide, int32_t len) {
    size_t at = text->len, n = len > 0 ? fx__utf16_to_utf8_len(wide, (size_t)len, false) : 0;
    if (!fx__bytes_reserve(text, n + 1)) return false;
    text->len += fx__utf16_to_utf8(wide, (size_t)FX_MAX(len, 0), text->items + at, n, false);
    text->items[text->len++] = 0;
    *slot = (const char *)(uintptr_t)at;
    return true;
}

static bool pattern_of(const icu_calls *lib, const char *id, fx__bytes *text, const char **slot, int date, int time) {
    UErrorCode status = 0;
    void *formatter = lib->c.udat_open(time, date, id, NULL, 0, NULL, 0, &status);
    if (!formatter) return false;
    UChar wide[128];
    int32_t len = status > 0 ? 0 : lib->c.udat_toPattern(formatter, 0, wide, FX_COUNT(wide), &status);
    lib->c.udat_close(formatter);
    return SAID(len, wide, status) && keep(text, slot, wide, len);
}

static bool symbol(const icu_calls *lib, void *formatter, fx__bytes *text, const char **slot, int kind, int32_t index) {
    UChar wide[64];
    UErrorCode status = 0;
    int32_t len = lib->c.udat_getSymbols(formatter, kind, index, wide, FX_COUNT(wide), &status);
    return keep(text, slot, wide, SAID(len, wide, status) ? len : 0);
}

static bool twelve_hours(const char *pattern) {
    bool quoted = false;
    for (; *pattern; pattern++)
        if (*pattern == '\'') quoted = !quoted;
        else if (!quoted && (*pattern == 'h' || *pattern == 'K')) return true;
    return false;
}

/* false: the system would not, and the culture stays English. */
static bool from_system(fx_platform_culture *c, const icu_calls *lib, const char *tag) {
    if (!tag || !*tag) {
        const char *system = lib->c.uloc_getDefault();
        if (!system || strlen(system) >= sizeof c->id) return false;
        strcpy(c->id, system);
    } else {
        UErrorCode status = 0;
        int32_t len = strlen(tag) < FX_PLATFORM_MAX_TAG ? lib->c.uloc_forLanguageTag(tag, c->id, sizeof c->id - 1, NULL, &status) : 0;
        if (status > 0 || len <= 0) return false;
        c->id[len] = 0;
    }
    char base[FX_PLATFORM_MAX_TAG];
    UErrorCode status = 0;
    int32_t base_len = lib->c.uloc_getBaseName(c->id, base, sizeof base - 1, &status);
    if (status <= 0 && base_len > 0) base[base_len] = 0, tag_of(lib, base, c->tag);

    fx__bytes text = {0};
    culture_names *n = &c->names;
    bool ok = fx__bytes_reserve(&text, 4096);
    for (int d = 0; ok && d < 4; d++) {
        ok = pattern_of(lib, c->id, &text, &n->dates[d], d, UDAT_NONE) && pattern_of(lib, c->id, &text, &n->times[d], UDAT_NONE, d);
        for (int t = 0; ok && t < 4; t++) ok = pattern_of(lib, c->id, &text, &n->date_times[d][t], d, t);
    }
    status = 0;
    void *formatter = ok ? lib->c.udat_open(UDAT_SHORT, UDAT_SHORT, c->id, NULL, 0, NULL, 0, &status) : NULL;
    ok = formatter && status <= 0;
    static const int month_kinds[2][3] = {{1, 2, 8}, {10, 11, 12}}, day_kinds[2][3] = {{3, 4, 9}, {13, 14, 15}};
    for (int x = 0; ok && x < 2; x++)
        for (int w = 0; ok && w < 3; w++) {
            for (int m = 0; ok && m < 12; m++) ok = symbol(lib, formatter, &text, &n->months[x][w][m], month_kinds[x][w], m);
            /* The system counts from Sunday at 1; these start on Monday. */
            for (int d = 0; ok && d < 7; d++) ok = symbol(lib, formatter, &text, &n->weekdays[x][w][d], day_kinds[x][w], (d + 1) % 7 + 1);
        }
    for (int i = 0; ok && i < 2; i++)
        ok = symbol(lib, formatter, &text, &n->day_periods[i], 5, i) && symbol(lib, formatter, &text, &n->eras[0][i], 7, i) &&
             symbol(lib, formatter, &text, &n->eras[1][i], 0, i);
    for (int q = 0; ok && q < 4; q++)
        ok = symbol(lib, formatter, &text, &n->quarters[0][q], 16, q) && symbol(lib, formatter, &text, &n->quarters[1][q], 17, q);
    if (formatter) lib->c.udat_close(formatter);

    status = 0;
    void *cal = ok ? lib->c.ucal_open(NULL, -1, c->id, UCAL_GREGORIAN, &status) : NULL;
    if (cal) {
        int32_t first = lib->c.ucal_getAttribute(cal, UCAL_FIRST_DAY_OF_WEEK), minimal = lib->c.ucal_getAttribute(cal, UCAL_MINIMAL_DAYS);
        c->first_weekday = (uint8_t)(first == 1 ? 7 : FX_MAX(1, FX_MIN(first - 1, 7)));
        c->minimal_days = (uint8_t)FX_MAX(1, FX_MIN(minimal, 7));
        lib->c.ucal_close(cal);
    }
    if (!cal) return free(text.items), false;
    c->text = text.items;
    const char **slots = (const char **)n;
    for (size_t i = 0; i < sizeof *n / sizeof *slots; i++) slots[i] = c->text + (uintptr_t)slots[i];
    c->twelve_hours = twelve_hours(n->times[FX_PLATFORM_STYLE_SHORT]);
    c->from_system = true;
    return true;
}

fx_platform_culture *fx_platform_culture_open_english(void) {
    fx_platform_culture *c = calloc(1, sizeof *c);
    if (c) be_english(c);
    return c;
}

fx_platform_culture *fx_platform_culture_open(const char *tag) {
    fx_platform_culture *c = fx_platform_culture_open_english();
    const icu_calls *lib = icu();
    if (c && lib && !from_system(c, lib, tag)) be_english(c);
    return c;
}

void fx_platform_culture_close(fx_platform_culture *c) {
    if (!c) return;
    const icu_calls *lib = icu();
    if (lib && c->from_system) {
        for (int w = 0; w < 3; w++) {
            if (c->relative[w]) lib->c.ureldatefmt_close(c->relative[w]);
            if (c->lists[w]) lib->c.ulistfmt_close(c->lists[w]);
            for (int u = 0; u < 8; u++)
                if (c->units[u][w]) lib->c.unumf_close(c->units[u][w]);
        }
        if (c->plurals) lib->c.uplrules_close(c->plurals);
        if (c->generator) lib->c.udatpg_close(c->generator);
    }
    free(c->text);
    free(c);
}

/* --- What it holds ------------------------------------------------------------ */

#define IN(value, count) ((uint32_t)(value) < (count))

const char *fx_platform_culture_tag(const fx_platform_culture *c) { return c->tag; }
bool fx_platform_culture_from_system(const fx_platform_culture *c) { return c->from_system; }
uint32_t fx_platform_culture_first_weekday(const fx_platform_culture *c) { return c->first_weekday; }
uint32_t fx_platform_culture_minimal_days(const fx_platform_culture *c) { return c->minimal_days; }
bool fx_platform_culture_twelve_hours(const fx_platform_culture *c) { return c->twelve_hours; }

const char *fx_platform_culture_month(const fx_platform_culture *c, uint32_t month, fx_platform_width width, fx_platform_name_context context) {
    return IN(month - 1, 12) && IN(width, 3) && IN(context, 2) ? c->names.months[context][width][month - 1] : "";
}

const char *fx_platform_culture_weekday(const fx_platform_culture *c, uint32_t day, fx_platform_width width, fx_platform_name_context context) {
    return IN(day - 1, 7) && IN(width, 3) && IN(context, 2) ? c->names.weekdays[context][width][day - 1] : "";
}

const char *fx_platform_culture_day_period(const fx_platform_culture *c, uint32_t which) { return IN(which, 2) ? c->names.day_periods[which] : ""; }

const char *fx_platform_culture_era(const fx_platform_culture *c, uint32_t which, fx_platform_width width) {
    return IN(which, 2) && IN(width, 2) ? c->names.eras[width][which] : "";
}

const char *fx_platform_culture_quarter(const fx_platform_culture *c, uint32_t quarter, fx_platform_width width) {
    return IN(quarter - 1, 4) && IN(width, 2) ? c->names.quarters[width][quarter - 1] : "";
}

const char *fx_platform_culture_date_pattern(const fx_platform_culture *c, fx_platform_style style) { return IN(style, 4) ? c->names.dates[style] : ""; }
const char *fx_platform_culture_time_pattern(const fx_platform_culture *c, fx_platform_style style) { return IN(style, 4) ? c->names.times[style] : ""; }

const char *fx_platform_culture_date_time_pattern(const fx_platform_culture *c, fx_platform_style date, fx_platform_style time) {
    return IN(date, 4) && IN(time, 4) ? c->names.date_times[date][time] : "";
}

/* --- What is asked each time ---------------------------------------------------- */

size_t fx_platform_culture_best_pattern(fx_platform_culture *c, const char *skeleton, char *out, size_t cap) {
    const icu_calls *lib = icu();
    if (lib && c->from_system && !c->generator) {
        UErrorCode status = 0;
        c->generator = lib->c.udatpg_open(c->id, &status);
        if (status > 0) c->generator = NULL;
    }
    if (c->generator) {
        UChar wide_skeleton[64], wide[128];
        size_t n = wide_of(skeleton, wide_skeleton, FX_COUNT(wide_skeleton));
        UErrorCode status = 0;
        int32_t len = n ? lib->c.udatpg_getBestPattern(c->generator, wide_skeleton, (int32_t)n, wide, FX_COUNT(wide), &status) : 0;
        if (SAID(len, wide, status)) return put_wide(out, cap, wide, len);
    }
    return put(out, cap, skeleton, strlen(skeleton));
}

size_t fx_platform_culture_relative(fx_platform_culture *c, double value, fx_platform_time_unit unit, fx_platform_width width, bool numeric, char *out,
                                    size_t cap) {
    static const int icu_units[8] = {7, 6, 5, 4, 3, 2, 1, 0};
    if (!IN(unit, 8) || !IN(width, 3)) return put(out, cap, "", 0);
    const icu_calls *lib = icu();
    if (lib && c->from_system && !c->relative[width]) {
        UErrorCode status = 0;
        c->relative[width] = lib->c.ureldatefmt_open(c->id, NULL, (int)width, CAPITALIZATION_NONE, &status);
        if (status > 0) c->relative[width] = NULL;
    }
    if (c->relative[width]) {
        UChar wide[128];
        UErrorCode status = 0;
        int32_t len = (numeric ? lib->c.ureldatefmt_formatNumeric : lib->c.ureldatefmt_format)(c->relative[width], value, icu_units[unit], wide,
                                                                                            FX_COUNT(wide), &status);
        if (SAID(len, wide, status)) return put_wide(out, cap, wide, len);
    }
    return english_relative(out, cap, value, unit, numeric);
}

fx_platform_plural fx_platform_culture_plural(fx_platform_culture *c, double n) {
    const icu_calls *lib = icu();
    if (lib && c->from_system && !c->plurals) {
        UErrorCode status = 0;
        c->plurals = lib->c.uplrules_open(c->id, &status);
        if (status > 0) c->plurals = NULL;
    }
    if (c->plurals) {
        static const char *const words[6] = {"zero", "one", "two", "few", "many", "other"};
        UChar wide[16];
        UErrorCode status = 0;
        int32_t len = lib->c.uplrules_select(c->plurals, n, wide, FX_COUNT(wide), &status);
        char word[16];
        if (SAID(len, wide, status) && put_wide(word, sizeof word, wide, len))
            for (int i = 0; i < 6; i++)
                if (!strcmp(word, words[i])) return (fx_platform_plural)i;
        return FX_PLATFORM_PLURAL_OTHER;
    }
    return n == 1 ? FX_PLATFORM_PLURAL_ONE : FX_PLATFORM_PLURAL_OTHER;
}

size_t fx_platform_culture_amount(fx_platform_culture *c, double value, fx_platform_time_unit unit, fx_platform_width width, char *out, size_t cap) {
    if (!IN(unit, 8) || !IN(width, 3)) return put(out, cap, "", 0);
    const icu_calls *lib = icu();
    void **slot = &c->units[unit][width];
    if (lib && c->from_system && !*slot && unit != FX_PLATFORM_QUARTERS && lib->c.unumf_openForSkeletonAndLocale && lib->c.unumf_openResult) {
        static const char *const widths[3] = {"full-name", "short", "narrow"};
        char skeleton[96];
        UChar wide[96];
        snprintf(skeleton, sizeof skeleton, "measure-unit/duration-%s unit-width-%s", unit_names[unit], widths[width]);
        size_t n = wide_of(skeleton, wide, FX_COUNT(wide));
        UErrorCode status = 0;
        *slot = lib->c.unumf_openForSkeletonAndLocale(wide, (int32_t)n, c->id, &status);
        if (status > 0) *slot = NULL;
    }
    if (*slot) {
        UErrorCode status = 0;
        void *result = lib->c.unumf_openResult(&status);
        if (result) {
            UChar wide[64];
            lib->c.unumf_formatDouble(*slot, value, result, &status);
            int32_t len = status > 0 ? 0 : lib->c.unumf_resultToString(result, wide, FX_COUNT(wide), &status);
            lib->c.unumf_closeResult(result);
            if (SAID(len, wide, status)) return put_wide(out, cap, wide, len);
        }
    }
    return english_amount(out, cap, value, unit, width);
}

size_t fx_platform_culture_list(fx_platform_culture *c, const char *const *items, size_t count, fx_platform_width width, char *out, size_t cap) {
    const icu_calls *lib = icu();
    void **slot = &c->lists[IN(width, 3) ? width : 0];
    if (lib && c->from_system && !*slot && lib->c.ulistfmt_openForType && lib->c.ulistfmt_format) {
        UErrorCode status = 0;
        *slot = lib->c.ulistfmt_openForType(c->id, ULISTFMT_UNITS, (int)width, &status);
        if (status > 0) *slot = NULL;
    }
    if (*slot && count <= 8) {
        UChar wide_items[8][64], wide[256];
        const UChar *starts[8];
        int32_t lengths[8];
        for (size_t i = 0; i < count; i++) {
            ptrdiff_t n = fx__utf8_to_utf16(items[i], fx__utf8_truncate(items[i], strlen(items[i]), 60), wide_items[i], 64, false, false);
            starts[i] = wide_items[i], lengths[i] = n < 0 ? 0 : (int32_t)n;
        }
        UErrorCode status = 0;
        int32_t len = lib->c.ulistfmt_format(*slot, starts, lengths, (int32_t)count, wide, FX_COUNT(wide), &status);
        if (SAID(len, wide, status)) return put_wide(out, cap, wide, len);
    }
    size_t at = 0;
    for (size_t i = 0; i < count && cap; i++) {
        if (i) at += put(out + at, cap - at, ", ", 2);
        at += put(out + at, cap - at, items[i], strlen(items[i]));
    }
    return cap ? (out[at] = 0, at) : 0;
}

size_t fx_platform_culture_zone_name(const fx_platform_culture *c, int64_t unix_ms, bool long_name, char *out, size_t cap) {
    const icu_calls *lib = icu();
    if (!lib || !c->from_system) return put(out, cap, "", 0);
    static const UChar pattern[4] = {'z', 'z', 'z', 'z'};
    UErrorCode status = 0;
    void *formatter = lib->c.udat_open(UDAT_PATTERN, UDAT_PATTERN, c->id, NULL, 0, pattern, long_name ? 4 : 1, &status);
    UChar wide[96];
    int32_t len = formatter && status <= 0 ? lib->c.udat_format(formatter, (double)unix_ms, wide, FX_COUNT(wide), NULL, &status) : 0;
    if (formatter) lib->c.udat_close(formatter);
    return SAID(len, wide, status) ? put_wide(out, cap, wide, len) : put(out, cap, "", 0);
}

/* --- The person, and the time zone --------------------------------------------- */

size_t fx_platform_user_locale(char out[FX_PLATFORM_MAX_TAG]) {
    const icu_calls *lib = icu();
    const char *id = lib ? lib->c.uloc_getDefault() : NULL;
    if (id) {
        char base[FX_PLATFORM_MAX_TAG];
        UErrorCode status = 0;
        int32_t len = lib->c.uloc_getBaseName(id, base, sizeof base - 1, &status);
        if (status <= 0 && len > 0) {
            base[len] = 0;
            if (!tag_of(lib, base, out)) strcpy(out, "en-US");
            return strlen(out);
        }
    }
    return fx__native_locale(out);
}

int32_t fx_platform_utc_offset(int64_t unix_ms) {
    const icu_calls *lib = icu();
    if (lib && !zone_calendar) {
        UErrorCode status = 0;
        zone_calendar = lib->c.ucal_open(NULL, 0, "en", UCAL_GREGORIAN, &status);
        if (status > 0) zone_calendar = NULL;
    }
    if (zone_calendar) {
        UErrorCode status = 0;
        lib->c.ucal_setMillis(zone_calendar, (double)unix_ms, &status);
        int32_t zone = lib->c.ucal_get(zone_calendar, UCAL_ZONE_OFFSET, &status), dst = lib->c.ucal_get(zone_calendar, UCAL_DST_OFFSET, &status);
        if (status <= 0) return (zone + dst) / 1000;
    }
    return fx__native_offset(unix_ms);
}

size_t fx_platform_time_zone_name(char *out, size_t cap) {
#if FX_PLATFORM_WEB
    return fx__native_zone(out, cap);
#else
    const icu_calls *lib = icu();
    UChar wide[128];
    UErrorCode status = 0;
    int32_t len = lib ? lib->c.ucal_getDefaultTimeZone(wide, FX_COUNT(wide), &status) : 0;
    return SAID(len, wide, status) ? put_wide(out, cap, wide, len) : put(out, cap, "", 0);
#endif
}
