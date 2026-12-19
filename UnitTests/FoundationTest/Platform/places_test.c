/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* What needs no context: the system's folders and fonts, the trash and the
 * shell (only with what is not there: nothing is started or thrown away), and
 * the person's culture - English everywhere, and the system's own where it
 * has ICU. */
#include "platform_test.h"

#include <stdio.h>

static bool absolute(const char *path) {
#if FX_PLATFORM_WINDOWS
    return (path[0] && path[1] == ':' && (path[2] == '\\' || path[2] == '/')) || (path[0] == '\\' && path[1] == '\\');
#else
    return path[0] == '/';
#endif
}

static bool there(const char *path) {
    FILE *f = fopen(path, "rb");
    if (f) fclose(f);
    return f != NULL;
}

static void test_folders(void) {
    for (int which = FX_PLATFORM_FOLDER_HOME; which <= FX_PLATFORM_FOLDER_CACHE; which++) {
        char path[1024];
        size_t len = 0;
        fx_platform_error err = fx_platform_folder_path((fx_platform_folder)which, path, sizeof path, &len);
        if (err == FX_PLATFORM_NOT_FOUND) continue;
        FX_CHECK(err == FX_PLATFORM_OK && len == strlen(path) && absolute(path));
        /* Too little room says how much it wants. */
        char tiny[2];
        size_t wanted = 0;
        FX_CHECK(fx_platform_folder_path((fx_platform_folder)which, tiny, sizeof tiny, &wanted) == FX_PLATFORM_OUT_OF_MEMORY && wanted == len);
    }
    FX_CHECK(fx_platform_folder_path((fx_platform_folder)99, NULL, 0, NULL) == FX_PLATFORM_NOT_FOUND);
}

static void test_fonts(void) {
    for (int which = FX_PLATFORM_FONT_UI; which <= FX_PLATFORM_FONT_EMOJI_FLAGS; which++) {
        char path[1024];
        size_t len = 0;
        uint32_t index = 99;
        fx_platform_error err = fx_platform_font_path((fx_platform_font)which, path, sizeof path, &len, &index);
        if (err == FX_PLATFORM_NOT_FOUND || err == FX_PLATFORM_UNSUPPORTED) continue;
        FX_CHECK(err == FX_PLATFORM_OK && absolute(path) && there(path) && index < 16);
    }
}

static void test_shell(void) {
    const char *missing = "fluxion-platform-no-such-file.txt";
    FX_CHECK(fx_platform_open_path(missing) == FX_PLATFORM_NOT_FOUND);
    FX_CHECK(fx_platform_show_in_folder(missing) == FX_PLATFORM_NOT_FOUND);
    FX_CHECK(fx_platform_trash(missing) == FX_PLATFORM_NOT_FOUND);
}

static bool same(const char *a, const char *b) {
    bool ok = !strcmp(a, b);
    if (!ok) fprintf(stderr, "  \"%s\" is not \"%s\"\n", a, b);
    return ok;
}

static void test_english(void) {
    fx_platform_culture *c = fx_platform_culture_open_english();
    FX_CHECK(c && !fx_platform_culture_from_system(c) && same(fx_platform_culture_tag(c), "en-US"));
    FX_CHECK(same(fx_platform_culture_month(c, 9, FX_PLATFORM_WIDE, FX_PLATFORM_IN_FORMAT), "September"));
    FX_CHECK(same(fx_platform_culture_weekday(c, 7, FX_PLATFORM_ABBREVIATED, FX_PLATFORM_STANDALONE), "Sun"));
    FX_CHECK(same(fx_platform_culture_date_time_pattern(c, FX_PLATFORM_STYLE_LONG, FX_PLATFORM_STYLE_SHORT), "MMMM d, y 'at' h:mm a"));
    FX_CHECK(same(fx_platform_culture_date_time_pattern(c, FX_PLATFORM_STYLE_SHORT, FX_PLATFORM_STYLE_SHORT), "M/d/yy, h:mm a"));
    FX_CHECK(same(fx_platform_culture_era(c, 1, FX_PLATFORM_ABBREVIATED), "AD") && same(fx_platform_culture_quarter(c, 4, FX_PLATFORM_ABBREVIATED), "Q4"));
    FX_CHECK(fx_platform_culture_first_weekday(c) == 7 && fx_platform_culture_twelve_hours(c));
    FX_CHECK(same(fx_platform_culture_month(c, 13, FX_PLATFORM_WIDE, FX_PLATFORM_IN_FORMAT), ""));
    char buf[64];
    fx_platform_culture_relative(c, -1, FX_PLATFORM_DAYS, FX_PLATFORM_WIDE, false, buf, sizeof buf);
    FX_CHECK(same(buf, "yesterday"));
    fx_platform_culture_relative(c, 3, FX_PLATFORM_HOURS, FX_PLATFORM_WIDE, false, buf, sizeof buf);
    FX_CHECK(same(buf, "in 3 hours"));
    fx_platform_culture_relative(c, -1, FX_PLATFORM_WEEKS, FX_PLATFORM_WIDE, false, buf, sizeof buf);
    FX_CHECK(same(buf, "last week"));
    fx_platform_culture_relative(c, -5, FX_PLATFORM_MINUTES, FX_PLATFORM_WIDE, true, buf, sizeof buf);
    FX_CHECK(same(buf, "5 minutes ago"));
    fx_platform_culture_amount(c, 1, FX_PLATFORM_HOURS, FX_PLATFORM_WIDE, buf, sizeof buf);
    FX_CHECK(same(buf, "1 hour"));
    fx_platform_culture_amount(c, 2.5, FX_PLATFORM_HOURS, FX_PLATFORM_NARROW, buf, sizeof buf);
    FX_CHECK(same(buf, "2.5h"));
    FX_CHECK(fx_platform_culture_plural(c, 1) == FX_PLATFORM_PLURAL_ONE && fx_platform_culture_plural(c, 2) == FX_PLATFORM_PLURAL_OTHER);
    const char *items[2] = {"1 hour", "5 minutes"};
    FX_CHECK(fx_platform_culture_list(c, items, 2, FX_PLATFORM_WIDE, buf, sizeof buf) == 17 && same(buf, "1 hour, 5 minutes"));
    /* Cut at a whole character, and ended. */
    FX_CHECK(fx_platform_culture_best_pattern(c, "yMMMd", buf, 4) == 3 && same(buf, "yMM"));
    FX_CHECK(fx_platform_culture_zone_name(c, 0, true, buf, sizeof buf) == 0);
    fx_platform_culture_close(c);
}

static void test_system_culture(void) {
    char tag[FX_PLATFORM_MAX_TAG];
    FX_CHECK(fx_platform_user_locale(tag) >= 2 && strlen(tag) >= 2);
    /* Somewhere on Earth, at any moment. */
    int32_t offset = fx_platform_utc_offset(1790358125000);
    FX_CHECK(offset >= -14 * 3600 && offset <= 14 * 3600);
    char zone[128];
    fx_platform_time_zone_name(zone, sizeof zone);

    fx_platform_culture *hu = fx_platform_culture_open("hu-HU");
    FX_CHECK(hu != NULL);
    if (!hu || !fx_platform_culture_from_system(hu)) return fx_platform_culture_close(hu);
    char buf[128];
    FX_CHECK(same(fx_platform_culture_tag(hu), "hu-HU"));
    FX_CHECK(same(fx_platform_culture_month(hu, 9, FX_PLATFORM_WIDE, FX_PLATFORM_IN_FORMAT), "szeptember"));
    FX_CHECK(same(fx_platform_culture_weekday(hu, 1, FX_PLATFORM_WIDE, FX_PLATFORM_IN_FORMAT), "hétfő"));
    FX_CHECK(same(fx_platform_culture_date_pattern(hu, FX_PLATFORM_STYLE_LONG), "y. MMMM d."));
    FX_CHECK(same(fx_platform_culture_time_pattern(hu, FX_PLATFORM_STYLE_SHORT), "H:mm"));
    FX_CHECK(fx_platform_culture_first_weekday(hu) == 1 && !fx_platform_culture_twelve_hours(hu));
    fx_platform_culture_relative(hu, -1, FX_PLATFORM_DAYS, FX_PLATFORM_WIDE, false, buf, sizeof buf);
    FX_CHECK(same(buf, "tegnap"));
    fx_platform_culture_relative(hu, 0, FX_PLATFORM_SECONDS, FX_PLATFORM_WIDE, false, buf, sizeof buf);
    FX_CHECK(same(buf, "most"));
    fx_platform_culture_relative(hu, -5, FX_PLATFORM_MINUTES, FX_PLATFORM_WIDE, true, buf, sizeof buf);
    FX_CHECK(same(buf, "5 perccel ezelőtt"));
    fx_platform_culture_amount(hu, 5, FX_PLATFORM_HOURS, FX_PLATFORM_WIDE, buf, sizeof buf);
    FX_CHECK(same(buf, "5 óra"));
    fx_platform_culture_best_pattern(hu, "MMMMd", buf, sizeof buf);
    FX_CHECK(same(buf, "MMMM d."));
    FX_CHECK(fx_platform_culture_zone_name(hu, 1790358125000, true, buf, sizeof buf) > 0);
    fx_platform_culture_close(hu);

    fx_platform_culture *pl = fx_platform_culture_open("pl-PL");
    FX_CHECK(same(fx_platform_culture_month(pl, 9, FX_PLATFORM_WIDE, FX_PLATFORM_IN_FORMAT), "września"));
    FX_CHECK(same(fx_platform_culture_month(pl, 9, FX_PLATFORM_WIDE, FX_PLATFORM_STANDALONE), "wrzesień"));
    FX_CHECK(fx_platform_culture_plural(pl, 22) == FX_PLATFORM_PLURAL_FEW && fx_platform_culture_plural(pl, 25) == FX_PLATFORM_PLURAL_MANY);
    FX_CHECK(fx_platform_culture_plural(pl, 1) == FX_PLATFORM_PLURAL_ONE);
    fx_platform_culture_close(pl);

    fx_platform_culture *us = fx_platform_culture_open("en-US");
    FX_CHECK(fx_platform_culture_twelve_hours(us) && fx_platform_culture_first_weekday(us) == 7);
    const char *items[2] = {"1 hour", "5 minutes"};
    fx_platform_culture_list(us, items, 2, FX_PLATFORM_WIDE, buf, sizeof buf);
    FX_CHECK(same(buf, "1 hour, 5 minutes"));
    fx_platform_culture_close(us);

    /* A tag the system does not know is the nearest it does; none at all is the person's own. */
    fx_platform_culture *odd = fx_platform_culture_open("hu-XX");
    FX_CHECK(same(fx_platform_culture_month(odd, 9, FX_PLATFORM_WIDE, FX_PLATFORM_IN_FORMAT), "szeptember"));
    fx_platform_culture_close(odd);
    fx_platform_culture *mine = fx_platform_culture_open(NULL);
    FX_CHECK(mine && fx_platform_culture_from_system(mine) && strlen(fx_platform_culture_month(mine, 1, FX_PLATFORM_WIDE, FX_PLATFORM_IN_FORMAT)) > 0);
    fx_platform_culture_close(mine);
}

void test_places(void) {
    test_folders();
    test_fonts();
    test_shell();
    test_english();
    test_system_culture();
}

FILE_FAILURES(places)
