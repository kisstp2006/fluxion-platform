/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The input queue: an input method sees each event first; controllers go to
 * the gamepads; keys are keys and, through KeyEvent's character map, text;
 * and touches are fingers, the first of them a left mouse button as well. */
#include "fluxion_platform_android_internal.h"

/* Android's key codes (KeyEvent.KEYCODE_*) to keys; 0 is none. */
static const int16_t android_keys[] = {
    [7] = '0', [8] = '1', [9] = '2', [10] = '3', [11] = '4', [12] = '5', [13] = '6', [14] = '7', [15] = '8', [16] = '9',
    [19] = 265, [20] = 264, [21] = 263, [22] = 262, [23] = 257, /* the d-pad's centre is its enter */
    [29] = 'A', [30] = 'B', [31] = 'C', [32] = 'D', [33] = 'E', [34] = 'F', [35] = 'G', [36] = 'H', [37] = 'I', [38] = 'J', [39] = 'K',
    [40] = 'L', [41] = 'M', [42] = 'N', [43] = 'O', [44] = 'P', [45] = 'Q', [46] = 'R', [47] = 'S', [48] = 'T', [49] = 'U', [50] = 'V',
    [51] = 'W', [52] = 'X', [53] = 'Y', [54] = 'Z', [55] = ',', [56] = '.', [57] = 342, [58] = 346, [59] = 340, [60] = 344, [61] = 258,
    [62] = ' ', [66] = 257, [67] = 259, [68] = '`', [69] = '-', [70] = '=', [71] = '[', [72] = ']', [73] = '\\', [74] = ';', [75] = '\'',
    [76] = '/', [82] = 348, [92] = 266, [93] = 267, [111] = 256, [112] = 261, [113] = 341, [114] = 345, [115] = 280, [116] = 281,
    [117] = 343, [118] = 347, [120] = 283, [121] = 284, [122] = 268, [123] = 269, [124] = 260, [131] = 290, [132] = 291, [133] = 292,
    [134] = 293, [135] = 294, [136] = 295, [137] = 296, [138] = 297, [139] = 298, [140] = 299, [141] = 300, [142] = 301, [143] = 282,
    [144] = 320, [145] = 321, [146] = 322, [147] = 323, [148] = 324, [149] = 325, [150] = 326, [151] = 327, [152] = 328, [153] = 329,
    [154] = 331, [155] = 332, [156] = 333, [157] = 334, [158] = 330, [160] = 335, [161] = 336,
};

/* A double tap's two taps, at most this many dp apart. */
#define DOUBLE_TAP_DP 100.0

static fx_platform_key key_of(int32_t code) {
    int16_t k = code >= 0 && (size_t)code < FX_COUNT(android_keys) ? android_keys[code] : 0;
    return k ? (fx_platform_key)k : FX_PLATFORM_KEY_UNKNOWN;
}

static uint32_t mods_of(int32_t meta) {
    return (meta & AMETA_SHIFT_ON ? FX_PLATFORM_MOD_SHIFT : 0) | (meta & AMETA_CTRL_ON ? FX_PLATFORM_MOD_CONTROL : 0) |
           (meta & AMETA_ALT_ON ? FX_PLATFORM_MOD_ALT : 0) | (meta & AMETA_META_ON ? FX_PLATFORM_MOD_SUPER : 0) |
           (meta & AMETA_CAPS_LOCK_ON ? FX_PLATFORM_MOD_CAPS_LOCK : 0) | (meta & AMETA_NUM_LOCK_ON ? FX_PLATFORM_MOD_NUM_LOCK : 0);
}

/* Back is left to the system, which ends the activity with it. */
static bool key(android_impl *self, const AInputEvent *event) {
    int32_t action = AKeyEvent_getAction(event);
    if (action != AKEY_EVENT_ACTION_DOWN && action != AKEY_EVENT_ACTION_UP) return false;
    int32_t code = AKeyEvent_getKeyCode(event), meta = AKeyEvent_getMetaState(event);
    fx_platform_event e = {.kind = FX_PLATFORM_EVENT_KEY, .window = self->win.id};
    e.key.key = key_of(code);
    e.key.virtual_key = fx__virtual_from_typed(e.key.key, android_unicode_char(action, code, 0));
    e.key.scancode = (uint32_t)AKeyEvent_getScanCode(event);
    e.key.action = action == AKEY_EVENT_ACTION_UP ? FX_PLATFORM_RELEASE : AKeyEvent_getRepeatCount(event) ? FX_PLATFORM_REPEAT : FX_PLATFORM_PRESS;
    e.key.mods = mods_of(meta);
    fx__push(self->ctx, &e);
    uint32_t c = action == AKEY_EVENT_ACTION_DOWN ? android_unicode_char(action, code, meta) : 0;
    if (c >= 0x20 && c != 0x7F) {
        fx_platform_event ch = {.kind = FX_PLATFORM_EVENT_CHAR, .window = self->win.id};
        ch.character.codepoint = c, ch.character.mods = e.key.mods;
        fx__push(self->ctx, &ch);
    }
    return code != AKEYCODE_BACK;
}

/* --- Fingers -------------------------------------------------------------------------- */

static void push_touch(android_impl *self, const android_finger *f, fx_platform_touch_phase phase) {
    fx_platform_event e = {.kind = FX_PLATFORM_EVENT_TOUCH, .window = self->win.id};
    e.touch.finger = (uint32_t)f->id, e.touch.phase = phase, e.touch.x = f->x, e.touch.y = f->y;
    e.touch.pressure = FX_MIN(FX_MAX(f->pressure, 0.0f), 1.0f);
    fx__push(self->ctx, &e);
}

static void push_button(android_impl *self, const android_finger *f, bool press, bool twice) {
    fx_platform_event e = {.kind = FX_PLATFORM_EVENT_MOUSE_BUTTON, .window = self->win.id};
    e.button.action = press ? FX_PLATFORM_PRESS : FX_PLATFORM_RELEASE;
    e.button.x = f->x, e.button.y = f->y, e.button.double_click = twice, e.button.from_touch = true;
    fx__push(self->ctx, &e);
}

static void push_cursor(android_impl *self, const android_finger *f, double dx, double dy) {
    fx_platform_event e = {.kind = FX_PLATFORM_EVENT_CURSOR, .window = self->win.id};
    e.cursor.x = f->x, e.cursor.y = f->y, e.cursor.dx = dx, e.cursor.dy = dy, e.cursor.from_touch = true;
    fx__push(self->ctx, &e);
}

static android_finger *find(android_impl *self, int32_t id) {
    for (size_t i = 0; i < self->finger_count; i++)
        if (self->fingers[i].id == id) return &self->fingers[i];
    return NULL;
}

/* The first finger down, while it is the only one, is the mouse too. */
static void touched(android_impl *self, android_finger f, uint32_t time_ms) {
    push_touch(self, &f, FX_PLATFORM_TOUCH_DOWN);
    if (!find(self, f.id) && self->finger_count < ANDROID_MAX_FINGERS) self->fingers[self->finger_count++] = f;
    if (self->finger_count != 1 || self->has_mouse) {
        self->taps = (fx__clicks){.button = -1};
        return;
    }
    self->mouse = f, self->has_mouse = true;
    push_cursor(self, &f, 0, 0);
    push_button(self, &f, true, fx__clicks_press(&self->taps, self->win.id, 0, f.x, f.y, time_ms, fx__android_double_click_time(self), DOUBLE_TAP_DP * self->density));
}

static void moved(android_impl *self, android_finger f) {
    android_finger *was = find(self, f.id);
    if (!was || (was->x == f.x && was->y == f.y)) return;
    *was = f;
    push_touch(self, &f, FX_PLATFORM_TOUCH_MOVE);
    if (!self->has_mouse || self->mouse.id != f.id) return;
    push_cursor(self, &f, f.x - self->mouse.x, f.y - self->mouse.y);
    self->mouse = f;
}

static void lifted(android_impl *self, android_finger f, uint32_t time_ms) {
    push_touch(self, &f, FX_PLATFORM_TOUCH_UP);
    android_finger *was = find(self, f.id);
    if (was) *was = self->fingers[--self->finger_count];
    if (!self->has_mouse || self->mouse.id != f.id) return;
    self->has_mouse = false;
    fx__clicks_release(&self->taps, 0, time_ms);
    push_button(self, &f, false, false);
}

static void cancelled(android_impl *self) {
    for (size_t i = 0; i < self->finger_count; i++) push_touch(self, &self->fingers[i], FX_PLATFORM_TOUCH_CANCEL);
    self->finger_count = 0;
    self->taps = (fx__clicks){.button = -1};
    if (self->has_mouse) self->has_mouse = false, push_button(self, &self->mouse, false, false);
}

static android_finger finger_at(const AInputEvent *event, size_t i) {
    return (android_finger){AMotionEvent_getPointerId(event, i), AMotionEvent_getX(event, i), AMotionEvent_getY(event, i),
                            AMotionEvent_getPressure(event, i)};
}

static bool motion(android_impl *self, const AInputEvent *event) {
    int32_t raw = AMotionEvent_getAction(event);
    size_t count = AMotionEvent_getPointerCount(event);
    size_t at = (size_t)((raw & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
    uint32_t time_ms = (uint32_t)(AMotionEvent_getEventTime(event) / 1000000);
    if (!count || at >= count) return false;
    switch (raw & AMOTION_EVENT_ACTION_MASK) {
    case AMOTION_EVENT_ACTION_DOWN:
    case AMOTION_EVENT_ACTION_POINTER_DOWN: touched(self, finger_at(event, at), time_ms); return true;
    case AMOTION_EVENT_ACTION_MOVE:
        for (size_t i = 0; i < count; i++) moved(self, finger_at(event, i));
        return true;
    case AMOTION_EVENT_ACTION_UP:
    case AMOTION_EVENT_ACTION_POINTER_UP: lifted(self, finger_at(event, at), time_ms); return true;
    case AMOTION_EVENT_ACTION_CANCEL: cancelled(self); return true;
    default: return false;
    }
}

void android_drain_input(android_impl *self, AInputQueue *queue) {
    for (AInputEvent *event = NULL; AInputQueue_getEvent(queue, &event) >= 0; event = NULL) {
        if (AInputQueue_preDispatchEvent(queue, event)) continue; /* an input method's, which finishes it */
        int32_t type = AInputEvent_getType(event);
        bool handled = android_pad_event(self, event) || (type == AINPUT_EVENT_TYPE_KEY ? key(self, event)
                                                          : type == AINPUT_EVENT_TYPE_MOTION && motion(self, event));
        AInputQueue_finishEvent(queue, event, handled);
    }
}
