/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Input as the page gives it: a key by KeyboardEvent.code, where it is on
 * the keyboard whatever the layout, with the USB HID usage the browser's own
 * table pairs it with as its scancode; buttons by MouseEvent.button; the
 * wheel in pixels, lines or pages; and controllers by the Gamepad API, which
 * maps those it knows to the standard layout itself. */
#include "fluxion_platform_web_internal.h"

#include <stdio.h>

typedef struct web_code {
    const char *code;
    fx_platform_key key;
    uint32_t usage;
} web_code;

/* Sorted by code, for a binary search. */
static const web_code codes[] = {
    {"Again", FX_PLATFORM_KEY_UNKNOWN, 0x070079}, {"AltLeft", FX_PLATFORM_KEY_LEFT_ALT, 0x0700E2}, {"AltRight", FX_PLATFORM_KEY_RIGHT_ALT, 0x0700E6},
    {"ArrowDown", FX_PLATFORM_KEY_DOWN, 0x070051}, {"ArrowLeft", FX_PLATFORM_KEY_LEFT, 0x070050}, {"ArrowRight", FX_PLATFORM_KEY_RIGHT, 0x07004F},
    {"ArrowUp", FX_PLATFORM_KEY_UP, 0x070052}, {"AudioVolumeDown", FX_PLATFORM_KEY_UNKNOWN, 0x070081},
    {"AudioVolumeMute", FX_PLATFORM_KEY_UNKNOWN, 0x07007F}, {"AudioVolumeUp", FX_PLATFORM_KEY_UNKNOWN, 0x070080},
    {"Backquote", FX_PLATFORM_KEY_GRAVE_ACCENT, 0x070035}, {"Backslash", FX_PLATFORM_KEY_BACKSLASH, 0x070031},
    {"Backspace", FX_PLATFORM_KEY_BACKSPACE, 0x07002A}, {"BracketLeft", FX_PLATFORM_KEY_LEFT_BRACKET, 0x07002F},
    {"BracketRight", FX_PLATFORM_KEY_RIGHT_BRACKET, 0x070030}, {"BrowserBack", FX_PLATFORM_KEY_UNKNOWN, 0x0C0224},
    {"BrowserFavorites", FX_PLATFORM_KEY_UNKNOWN, 0x0C022A}, {"BrowserForward", FX_PLATFORM_KEY_UNKNOWN, 0x0C0225},
    {"BrowserHome", FX_PLATFORM_KEY_UNKNOWN, 0x0C0223}, {"BrowserRefresh", FX_PLATFORM_KEY_UNKNOWN, 0x0C0227},
    {"BrowserSearch", FX_PLATFORM_KEY_UNKNOWN, 0x0C0221}, {"BrowserStop", FX_PLATFORM_KEY_UNKNOWN, 0x0C0226},
    {"CapsLock", FX_PLATFORM_KEY_CAPS_LOCK, 0x070039}, {"Comma", FX_PLATFORM_KEY_COMMA, 0x070036}, {"ContextMenu", FX_PLATFORM_KEY_MENU, 0x070065},
    {"ControlLeft", FX_PLATFORM_KEY_LEFT_CONTROL, 0x0700E0}, {"ControlRight", FX_PLATFORM_KEY_RIGHT_CONTROL, 0x0700E4},
    {"Convert", FX_PLATFORM_KEY_UNKNOWN, 0x07008A}, {"Copy", FX_PLATFORM_KEY_UNKNOWN, 0x07007C}, {"Cut", FX_PLATFORM_KEY_UNKNOWN, 0x07007B},
    {"Delete", FX_PLATFORM_KEY_DELETE, 0x07004C}, {"Digit0", FX_PLATFORM_KEY_0, 0x070027}, {"Digit1", FX_PLATFORM_KEY_1, 0x07001E},
    {"Digit2", FX_PLATFORM_KEY_2, 0x07001F}, {"Digit3", FX_PLATFORM_KEY_3, 0x070020}, {"Digit4", FX_PLATFORM_KEY_4, 0x070021},
    {"Digit5", FX_PLATFORM_KEY_5, 0x070022}, {"Digit6", FX_PLATFORM_KEY_6, 0x070023}, {"Digit7", FX_PLATFORM_KEY_7, 0x070024},
    {"Digit8", FX_PLATFORM_KEY_8, 0x070025}, {"Digit9", FX_PLATFORM_KEY_9, 0x070026}, {"Eject", FX_PLATFORM_KEY_UNKNOWN, 0x0C00B8},
    {"End", FX_PLATFORM_KEY_END, 0x07004D}, {"Enter", FX_PLATFORM_KEY_ENTER, 0x070028}, {"Equal", FX_PLATFORM_KEY_EQUAL, 0x07002E},
    {"Escape", FX_PLATFORM_KEY_ESCAPE, 0x070029}, {"F1", FX_PLATFORM_KEY_F1, 0x07003A}, {"F10", FX_PLATFORM_KEY_F10, 0x070043},
    {"F11", FX_PLATFORM_KEY_F11, 0x070044}, {"F12", FX_PLATFORM_KEY_F12, 0x070045}, {"F13", FX_PLATFORM_KEY_F13, 0x070068},
    {"F14", FX_PLATFORM_KEY_F14, 0x070069}, {"F15", FX_PLATFORM_KEY_F15, 0x07006A}, {"F16", FX_PLATFORM_KEY_F16, 0x07006B},
    {"F17", FX_PLATFORM_KEY_F17, 0x07006C}, {"F18", FX_PLATFORM_KEY_F18, 0x07006D}, {"F19", FX_PLATFORM_KEY_F19, 0x07006E},
    {"F2", FX_PLATFORM_KEY_F2, 0x07003B}, {"F20", FX_PLATFORM_KEY_F20, 0x07006F}, {"F21", FX_PLATFORM_KEY_F21, 0x070070},
    {"F22", FX_PLATFORM_KEY_F22, 0x070071}, {"F23", FX_PLATFORM_KEY_F23, 0x070072}, {"F24", FX_PLATFORM_KEY_F24, 0x070073},
    {"F3", FX_PLATFORM_KEY_F3, 0x07003C}, {"F4", FX_PLATFORM_KEY_F4, 0x07003D}, {"F5", FX_PLATFORM_KEY_F5, 0x07003E},
    {"F6", FX_PLATFORM_KEY_F6, 0x07003F}, {"F7", FX_PLATFORM_KEY_F7, 0x070040}, {"F8", FX_PLATFORM_KEY_F8, 0x070041},
    {"F9", FX_PLATFORM_KEY_F9, 0x070042}, {"Find", FX_PLATFORM_KEY_UNKNOWN, 0x07007E}, {"Help", FX_PLATFORM_KEY_UNKNOWN, 0x070075},
    {"Home", FX_PLATFORM_KEY_HOME, 0x07004A}, {"Insert", FX_PLATFORM_KEY_INSERT, 0x070049}, {"IntlBackslash", FX_PLATFORM_KEY_WORLD_2, 0x070064},
    {"IntlRo", FX_PLATFORM_KEY_UNKNOWN, 0x070087}, {"IntlYen", FX_PLATFORM_KEY_UNKNOWN, 0x070089}, {"KanaMode", FX_PLATFORM_KEY_UNKNOWN, 0x070088},
    {"KeyA", FX_PLATFORM_KEY_A, 0x070004}, {"KeyB", FX_PLATFORM_KEY_B, 0x070005}, {"KeyC", FX_PLATFORM_KEY_C, 0x070006},
    {"KeyD", FX_PLATFORM_KEY_D, 0x070007}, {"KeyE", FX_PLATFORM_KEY_E, 0x070008}, {"KeyF", FX_PLATFORM_KEY_F, 0x070009},
    {"KeyG", FX_PLATFORM_KEY_G, 0x07000A}, {"KeyH", FX_PLATFORM_KEY_H, 0x07000B}, {"KeyI", FX_PLATFORM_KEY_I, 0x07000C},
    {"KeyJ", FX_PLATFORM_KEY_J, 0x07000D}, {"KeyK", FX_PLATFORM_KEY_K, 0x07000E}, {"KeyL", FX_PLATFORM_KEY_L, 0x07000F},
    {"KeyM", FX_PLATFORM_KEY_M, 0x070010}, {"KeyN", FX_PLATFORM_KEY_N, 0x070011}, {"KeyO", FX_PLATFORM_KEY_O, 0x070012},
    {"KeyP", FX_PLATFORM_KEY_P, 0x070013}, {"KeyQ", FX_PLATFORM_KEY_Q, 0x070014}, {"KeyR", FX_PLATFORM_KEY_R, 0x070015},
    {"KeyS", FX_PLATFORM_KEY_S, 0x070016}, {"KeyT", FX_PLATFORM_KEY_T, 0x070017}, {"KeyU", FX_PLATFORM_KEY_U, 0x070018},
    {"KeyV", FX_PLATFORM_KEY_V, 0x070019}, {"KeyW", FX_PLATFORM_KEY_W, 0x07001A}, {"KeyX", FX_PLATFORM_KEY_X, 0x07001B},
    {"KeyY", FX_PLATFORM_KEY_Y, 0x07001C}, {"KeyZ", FX_PLATFORM_KEY_Z, 0x07001D}, {"Lang1", FX_PLATFORM_KEY_UNKNOWN, 0x070090},
    {"Lang2", FX_PLATFORM_KEY_UNKNOWN, 0x070091}, {"Lang3", FX_PLATFORM_KEY_UNKNOWN, 0x070092}, {"Lang4", FX_PLATFORM_KEY_UNKNOWN, 0x070093},
    {"Lang5", FX_PLATFORM_KEY_UNKNOWN, 0x070094}, {"LaunchApp1", FX_PLATFORM_KEY_UNKNOWN, 0x0C0194},
    {"LaunchApp2", FX_PLATFORM_KEY_UNKNOWN, 0x0C0192}, {"LaunchMail", FX_PLATFORM_KEY_UNKNOWN, 0x0C018A},
    {"LaunchMediaPlayer", FX_PLATFORM_KEY_UNKNOWN, 0x0C0183}, {"MediaPlayPause", FX_PLATFORM_KEY_UNKNOWN, 0x0C00CD},
    {"MediaSelect", FX_PLATFORM_KEY_UNKNOWN, 0x0C0183}, {"MediaStop", FX_PLATFORM_KEY_UNKNOWN, 0x0C00B7},
    {"MediaTrackNext", FX_PLATFORM_KEY_UNKNOWN, 0x0C00B5}, {"MediaTrackPrevious", FX_PLATFORM_KEY_UNKNOWN, 0x0C00B6},
    {"MetaLeft", FX_PLATFORM_KEY_LEFT_SUPER, 0x0700E3}, {"MetaRight", FX_PLATFORM_KEY_RIGHT_SUPER, 0x0700E7},
    {"Minus", FX_PLATFORM_KEY_MINUS, 0x07002D}, {"NonConvert", FX_PLATFORM_KEY_UNKNOWN, 0x07008B}, {"NumLock", FX_PLATFORM_KEY_NUM_LOCK, 0x070053},
    {"Numpad0", FX_PLATFORM_KEY_KP_0, 0x070062}, {"Numpad1", FX_PLATFORM_KEY_KP_1, 0x070059}, {"Numpad2", FX_PLATFORM_KEY_KP_2, 0x07005A},
    {"Numpad3", FX_PLATFORM_KEY_KP_3, 0x07005B}, {"Numpad4", FX_PLATFORM_KEY_KP_4, 0x07005C}, {"Numpad5", FX_PLATFORM_KEY_KP_5, 0x07005D},
    {"Numpad6", FX_PLATFORM_KEY_KP_6, 0x07005E}, {"Numpad7", FX_PLATFORM_KEY_KP_7, 0x07005F}, {"Numpad8", FX_PLATFORM_KEY_KP_8, 0x070060},
    {"Numpad9", FX_PLATFORM_KEY_KP_9, 0x070061}, {"NumpadAdd", FX_PLATFORM_KEY_KP_ADD, 0x070057}, {"NumpadComma", FX_PLATFORM_KEY_UNKNOWN, 0x070085},
    {"NumpadDecimal", FX_PLATFORM_KEY_KP_DECIMAL, 0x070063}, {"NumpadDivide", FX_PLATFORM_KEY_KP_DIVIDE, 0x070054},
    {"NumpadEnter", FX_PLATFORM_KEY_KP_ENTER, 0x070058}, {"NumpadEqual", FX_PLATFORM_KEY_KP_EQUAL, 0x070067},
    {"NumpadMultiply", FX_PLATFORM_KEY_KP_MULTIPLY, 0x070055}, {"NumpadParenLeft", FX_PLATFORM_KEY_UNKNOWN, 0x0700B6},
    {"NumpadParenRight", FX_PLATFORM_KEY_UNKNOWN, 0x0700B7}, {"NumpadSubtract", FX_PLATFORM_KEY_KP_SUBTRACT, 0x070056},
    {"OSLeft", FX_PLATFORM_KEY_LEFT_SUPER, 0x0700E3}, {"OSRight", FX_PLATFORM_KEY_RIGHT_SUPER, 0x0700E7},
    {"Open", FX_PLATFORM_KEY_UNKNOWN, 0x070074}, {"PageDown", FX_PLATFORM_KEY_PAGE_DOWN, 0x07004E}, {"PageUp", FX_PLATFORM_KEY_PAGE_UP, 0x07004B},
    {"Paste", FX_PLATFORM_KEY_UNKNOWN, 0x07007D}, {"Pause", FX_PLATFORM_KEY_PAUSE, 0x070048}, {"Period", FX_PLATFORM_KEY_PERIOD, 0x070037},
    {"Power", FX_PLATFORM_KEY_UNKNOWN, 0x070066}, {"PrintScreen", FX_PLATFORM_KEY_PRINT_SCREEN, 0x070046},
    {"Quote", FX_PLATFORM_KEY_APOSTROPHE, 0x070034}, {"ScrollLock", FX_PLATFORM_KEY_SCROLL_LOCK, 0x070047},
    {"Select", FX_PLATFORM_KEY_UNKNOWN, 0x070077}, {"Semicolon", FX_PLATFORM_KEY_SEMICOLON, 0x070033},
    {"ShiftLeft", FX_PLATFORM_KEY_LEFT_SHIFT, 0x0700E1}, {"ShiftRight", FX_PLATFORM_KEY_RIGHT_SHIFT, 0x0700E5},
    {"Slash", FX_PLATFORM_KEY_SLASH, 0x070038}, {"Sleep", FX_PLATFORM_KEY_UNKNOWN, 0x010082}, {"Space", FX_PLATFORM_KEY_SPACE, 0x07002C},
    {"Tab", FX_PLATFORM_KEY_TAB, 0x07002B}, {"Undo", FX_PLATFORM_KEY_UNKNOWN, 0x07007A}, {"WakeUp", FX_PLATFORM_KEY_UNKNOWN, 0x010083},
};

typedef struct code_text {
    const char *text;
    size_t len;
} code_text;

static int compare(const void *a, const void *b) {
    const code_text *t = a;
    const char *code = ((const web_code *)b)->code;
    size_t n = strlen(code);
    int c = memcmp(t->text, code, FX_MIN(t->len, n));
    return c ? c : (t->len > n) - (t->len < n);
}

/* A code the table has not got is still a key on somebody's keyboard: its scancode a hash of it, the high bit set. */
fx_platform_key web_key(const char *code, size_t len, uint32_t *scancode) {
    code_text t = {code, len};
    const web_code *found = len ? bsearch(&t, codes, FX_COUNT(codes), sizeof *codes, compare) : NULL;
    if (found) return *scancode = found->usage, found->key;
    uint32_t hash = 0x811C9DC5u;
    for (size_t i = 0; i < len; i++) hash = (hash ^ (uint8_t)code[i]) * 0x01000193u;
    *scancode = len ? hash | 0x80000000u : 0;
    return FX_PLATFORM_KEY_UNKNOWN;
}

/* MouseEvent.button counts middle before right. */
fx_platform_mouse_button web_button(int32_t dom) {
    static const fx_platform_mouse_button order[] = {FX_PLATFORM_MOUSE_LEFT, FX_PLATFORM_MOUSE_MIDDLE, FX_PLATFORM_MOUSE_RIGHT};
    return dom >= 0 && dom < 3 ? order[dom] : (fx_platform_mouse_button)FX_MIN(FX_MAX(dom, 0), FX_PLATFORM_MOUSE_LAST);
}

/* A notch is 100 pixels, as Chrome and Firefox scroll one, or 3 lines; a page is 80 notches. */
void web_wheel(int32_t mode, double dx, double dy, double out[2]) {
    double per_notch = mode == 1 ? 3 : mode == 2 ? 1.0 / 80.0 : 100;
    out[0] = dx / per_notch + 0.0, out[1] = -dy / per_notch + 0.0;
}

bool web_char(int32_t value, uint32_t *out) {
    uint32_t c = (uint32_t)value;
    if (value < 0x20 || value > 0x10FFFF || c == 0x7F || (c >= 0x80 && c < 0xA0) || (c >= 0xD800 && c <= 0xDFFF)) return false;
    return *out = c, true;
}

/* --- Controllers ------------------------------------------------------------------------ */

/* The standard layout's buttons for each of ours, and where its triggers are. */
static const uint8_t standard_buttons[FX_PLATFORM_PAD_BUTTON_COUNT] = {0, 1, 2, 3, 4, 5, 8, 9, 16, 10, 11, 12, 15, 13, 14};
enum { STANDARD_LEFT_TRIGGER = 6, STANDARD_RIGHT_TRIGGER = 7 };

static bool hex16(const char *p, size_t left, uint16_t *out) {
    unsigned v = 0;
    for (size_t i = 0; i < 4; i++) {
        char c = i < left ? p[i] : 0;
        int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0) return false;
        v = v << 4 | (unsigned)d;
    }
    return *out = (uint16_t)v, true;
}

static const char *find(const char *text, size_t len, const char *word) {
    size_t n = strlen(word);
    for (size_t i = 0; i + n <= len; i++)
        if (!memcmp(text + i, word, n)) return text + i;
    return NULL;
}

/* Gamepad.id's name and USB ids: Chrome's "Name (... Vendor: 054c Product: 09cc)", Firefox's "054c-09cc-Name". */
static void identify(fx_platform_gamepad *pad, const char *id, size_t len) {
    while (len && id[len - 1] == ' ') len--;
    while (len && *id == ' ') id++, len--;
    const char *name = id, *vendor = find(id, len, "Vendor: "), *product = find(id, len, "Product: ");
    size_t name_len = len;
    uint16_t v = 0, p = 0;
    bool has = vendor && hex16(vendor + 8, (size_t)(id + len - vendor - 8), &v);
    if (has && product) hex16(product + 9, (size_t)(id + len - product - 9), &p);
    const char *open = NULL;
    for (const char *q = id; q < id + len; q++)
        if (*q == '(') open = q;
    if (open && (find(open, (size_t)(id + len - open), "Vendor") || find(open, (size_t)(id + len - open), "GAMEPAD"))) {
        name_len = (size_t)(open - id);
        while (name_len && id[name_len - 1] == ' ') name_len--;
    }
    if (!has && len > 2) {
        const char *dash = memchr(id, '-', len), *dash2 = dash ? memchr(dash + 1, '-', (size_t)(id + len - dash - 1)) : NULL;
        if (dash && dash2 && dash - id <= 4 && dash2 - dash - 1 <= 4 && dash > id && dash2 > dash + 1) {
            char a[5] = "0000", b[5] = "0000";
            memcpy(a + 4 - (dash - id), id, (size_t)(dash - id));
            memcpy(b + 4 - (dash2 - dash - 1), dash + 1, (size_t)(dash2 - dash - 1));
            if (hex16(a, 4, &v) && hex16(b, 4, &p)) {
                has = true, name = dash2 + 1, name_len = (size_t)(id + len - name);
                while (name_len && *name == ' ') name++, name_len--;
            }
        }
    }
    fx__set_name(pad->name, sizeof pad->name, name, name_len);
    if (has) fx__guid_from_usb(pad->guid, 0x03, v, p, 0);
}

static void fill(fx_platform_gamepad *pad, const web_gamepad_record *r) {
    fx__gamepad_clear(pad);
    pad->connected = true;
    identify(pad, r->id, FX_MIN(r->id_len, sizeof r->id));
    pad->axis_count = (uint8_t)FX_MIN(r->axis_count, FX_COUNT(pad->raw_axes));
    pad->button_count = (uint8_t)FX_MIN(r->button_count, FX_COUNT(pad->raw_buttons));
    for (size_t i = 0; i < pad->axis_count; i++) pad->raw_axes[i] = FX_MIN(FX_MAX(r->axes[i], -1.0f), 1.0f);
    for (size_t i = 0; i < pad->button_count; i++) pad->raw_buttons[i] = r->pressed >> i & 1;
    if (!r->standard) return;
    for (size_t i = 0; i < FX_PLATFORM_PAD_BUTTON_COUNT; i++)
        pad->buttons[i] = standard_buttons[i] < pad->button_count && pad->raw_buttons[standard_buttons[i]];
    for (size_t i = 0; i < 4 && i < pad->axis_count; i++) pad->axes[i] = pad->raw_axes[i];
    pad->axes[FX_PLATFORM_PAD_LEFT_TRIGGER] = STANDARD_LEFT_TRIGGER < pad->button_count ? FX_MIN(FX_MAX(r->values[STANDARD_LEFT_TRIGGER], 0.0f), 1.0f) : 0;
    pad->axes[FX_PLATFORM_PAD_RIGHT_TRIGGER] = STANDARD_RIGHT_TRIGGER < pad->button_count ? FX_MIN(FX_MAX(r->values[STANDARD_RIGHT_TRIGGER], 0.0f), 1.0f) : 0;
    pad->mapped = true;
}

void fx__web_poll_gamepads(void *impl, fx_platform_gamepad pads[FX_PLATFORM_MAX_GAMEPADS]) {
    web_impl *self = impl;
    uint32_t n = FX_MIN(web_gamepads(self->pads, FX_PLATFORM_MAX_GAMEPADS), FX_PLATFORM_MAX_GAMEPADS);
    for (size_t i = 0; i < FX_PLATFORM_MAX_GAMEPADS; i++) pads[i] = (fx_platform_gamepad){0};
    for (uint32_t i = 0; i < n; i++)
        if (self->pads[i].index < FX_PLATFORM_MAX_GAMEPADS) fill(&pads[self->pads[i].index], &self->pads[i]);
}
