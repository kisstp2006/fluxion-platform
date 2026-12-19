/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Where a key is, as the Linux kernel numbers it (input-event-codes.h): X11
 * hands out the same numbers plus eight, Wayland as they are, and neither
 * depends on the layout. A code not named here is KEY_UNKNOWN, a key on
 * somebody's keyboard rather than a mistake. And what an X keysym types,
 * and a key's events as both backends push them. */
#include "fluxion_platform_linux_internal.h"

static const int16_t evdev_keys[] = {
    [1] = 256, [2] = '1', [3] = '2', [4] = '3', [5] = '4', [6] = '5', [7] = '6', [8] = '7', [9] = '8', [10] = '9', [11] = '0',
    [12] = '-', [13] = '=', [14] = 259, [15] = 258, [16] = 'Q', [17] = 'W', [18] = 'E', [19] = 'R', [20] = 'T', [21] = 'Y',
    [22] = 'U', [23] = 'I', [24] = 'O', [25] = 'P', [26] = '[', [27] = ']', [28] = 257, [29] = 341, [30] = 'A', [31] = 'S',
    [32] = 'D', [33] = 'F', [34] = 'G', [35] = 'H', [36] = 'J', [37] = 'K', [38] = 'L', [39] = ';', [40] = '\'', [41] = '`',
    [42] = 340, [43] = '\\', [44] = 'Z', [45] = 'X', [46] = 'C', [47] = 'V', [48] = 'B', [49] = 'N', [50] = 'M', [51] = ',',
    [52] = '.', [53] = '/', [54] = 344, [55] = 332, [56] = 342, [57] = ' ', [58] = 280, [59] = 290, [60] = 291, [61] = 292,
    [62] = 293, [63] = 294, [64] = 295, [65] = 296, [66] = 297, [67] = 298, [68] = 299, [69] = 282, [70] = 281, [71] = 327,
    [72] = 328, [73] = 329, [74] = 333, [75] = 324, [76] = 325, [77] = 326, [78] = 334, [79] = 321, [80] = 322, [81] = 323,
    [82] = 320, [83] = 330, [86] = 162, [87] = 300, [88] = 301, [96] = 335, [97] = 345, [98] = 331, [99] = 283, [100] = 346,
    [102] = 268, [103] = 265, [104] = 266, [105] = 263, [106] = 262, [107] = 269, [108] = 264, [109] = 267, [110] = 260,
    [111] = 261, [119] = 284, [125] = 343, [126] = 347, [127] = 348, [183] = 302, [184] = 303, [185] = 304, [186] = 305,
    [187] = 306, [188] = 307, [189] = 308, [190] = 309, [191] = 310, [192] = 311, [193] = 312, [194] = 313,
};

fx_platform_key linux_key_from_evdev(uint32_t code) {
    return code < FX_COUNT(evdev_keys) && evdev_keys[code] ? (fx_platform_key)evdev_keys[code] : FX_PLATFORM_KEY_UNKNOWN;
}

uint32_t linux_typed_by_keysym(uint32_t sym) {
    if ((sym >= 0x20 && sym <= 0x7E) || (sym >= 0xA0 && sym <= 0xFF)) return sym;
    if (sym >= 0x01000100 && sym <= 0x0110FFFF) return sym - 0x01000000;
    if (sym >= 0x100 && sym < 0xFD00) return 0xFFFD;
    return 0;
}

uint32_t linux_mods(uint32_t held, uint32_t locked) {
    return (held & 1 ? FX_PLATFORM_MOD_SHIFT : 0) | (held & 4 ? FX_PLATFORM_MOD_CONTROL : 0) | (held & 8 ? FX_PLATFORM_MOD_ALT : 0) |
           (held & 64 ? FX_PLATFORM_MOD_SUPER : 0) | (held & 128 ? FX_PLATFORM_MOD_ALT_GRAPH : 0) | (locked & 2 ? FX_PLATFORM_MOD_CAPS_LOCK : 0) |
           (locked & 16 ? FX_PLATFORM_MOD_NUM_LOCK : 0);
}

void linux_push_key(fx_platform_context *ctx, fx_platform_window id, uint32_t code, uint32_t scancode, uint32_t base_sym, bool down, uint32_t mods) {
    fx_platform_event e = {.kind = FX_PLATFORM_EVENT_KEY, .window = id};
    e.key.key = linux_key_from_evdev(code);
    e.key.virtual_key = fx__virtual_from_typed(e.key.key, linux_typed_by_keysym(base_sym));
    e.key.scancode = scancode;
    e.key.action = down ? FX_PLATFORM_PRESS : FX_PLATFORM_RELEASE;
    e.key.mods = mods;
    fx__push(ctx, &e);
}
