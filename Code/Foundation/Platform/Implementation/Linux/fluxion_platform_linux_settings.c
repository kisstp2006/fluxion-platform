/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* What the desktop says about wheels, double clicks and carets: KDE writes it
 * into kdeglobals' [KDE] group; elsewhere the usual values stand. */
#include "fluxion_platform_linux_internal.h"

#include <stdio.h>

/* The number key= says in [KDE] (or [KDE][$i]), or fallback. */
static uint32_t kde_number(const char *wanted, uint32_t fallback) {
    char path[4096];
    const char *config = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
    if (config && config[0] == '/') snprintf(path, sizeof path, "%s/kdeglobals", config);
    else if (home) snprintf(path, sizeof path, "%s/.config/kdeglobals", home);
    else return fallback;
    fx__bytes contents = {0};
    uint32_t found = fallback;
    if (!linux_read_file(path, &contents) && contents.items) {
        bool in_kde = false;
        size_t want = strlen(wanted);
        for (char *line = contents.items, *next; *line; line = next) {
            next = line + strcspn(line, "\n");
            if (*next) *next++ = 0;
            line += strspn(line, " \t");
            if (*line == '[') {
                in_kde = !strncmp(line, "[KDE]", 5) && (line[5] == 0 || line[5] == '\r' || line[5] == ' ' || !strncmp(line + 5, "[$", 2));
                continue;
            }
            size_t key = strcspn(line, "=[ \t");
            if (!in_kde || key != want || strncmp(line, wanted, want)) continue;
            char *equals = strchr(line, '=');
            unsigned value;
            if (equals && sscanf(equals + 1, " %u", &value) == 1) found = value;
            break;
        }
    }
    free(contents.items);
    return found;
}

fx_platform_scroll_lines linux_scroll_lines(void *impl) {
    (void)impl;
    float lines = (float)kde_number("WheelScrollLines", 3);
    return (fx_platform_scroll_lines){lines, lines, false};
}

uint32_t linux_double_click_time(void *impl) {
    (void)impl;
    return kde_number("DoubleClickInterval", 400);
}

uint32_t linux_caret_blink_time(void *impl) {
    (void)impl;
    return kde_number("CursorBlinkRate", 600) / 2; /* a whole cycle there; 0, never */
}
