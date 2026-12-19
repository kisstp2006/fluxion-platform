/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Controllers, as the input queue reports them: a device's keys and axes,
 * read into a slot of its own the first time it is heard, in the layout
 * Android gives every controller - so each is mapped as it comes. */
#include "fluxion_platform_android_internal.h"

#include <stdio.h>

/* The raw buttons, in the standard layout's order first, then what it has no place for. */
static const int32_t raw_buttons[] = {
    AKEYCODE_BUTTON_A,      AKEYCODE_BUTTON_B,      AKEYCODE_BUTTON_X,      AKEYCODE_BUTTON_Y,      AKEYCODE_BUTTON_L1,
    AKEYCODE_BUTTON_R1,     AKEYCODE_BUTTON_SELECT, AKEYCODE_BUTTON_START,  AKEYCODE_BUTTON_MODE,   AKEYCODE_BUTTON_THUMBL,
    AKEYCODE_BUTTON_THUMBR, AKEYCODE_BUTTON_L2,     AKEYCODE_BUTTON_R2,     AKEYCODE_BUTTON_C,      AKEYCODE_BUTTON_Z,
};
static const int32_t raw_axes[] = {
    AMOTION_EVENT_AXIS_X,     AMOTION_EVENT_AXIS_Y,     AMOTION_EVENT_AXIS_Z,        AMOTION_EVENT_AXIS_RZ,
    AMOTION_EVENT_AXIS_HAT_X, AMOTION_EVENT_AXIS_HAT_Y, AMOTION_EVENT_AXIS_LTRIGGER, AMOTION_EVENT_AXIS_RTRIGGER,
};
enum { MAPPED_BUTTONS = FX_PLATFORM_PAD_RIGHT_THUMB + 1, RAW_L2 = 11, RAW_R2 = 12 };

static bool is_controller(int32_t source) {
    return (source & AINPUT_SOURCE_GAMEPAD) == AINPUT_SOURCE_GAMEPAD || (source & AINPUT_SOURCE_JOYSTICK) == AINPUT_SOURCE_JOYSTICK;
}

static fx_platform_gamepad *slot_of(android_impl *self, int32_t device) {
    for (size_t i = 0; i < FX_PLATFORM_MAX_GAMEPADS; i++)
        if (self->pads[i].connected && self->pad_devices[i] == device) return &self->pads[i];
    for (size_t i = 0; i < FX_PLATFORM_MAX_GAMEPADS; i++) {
        fx_platform_gamepad *pad = &self->pads[i];
        if (pad->connected) continue;
        fx__gamepad_clear(pad);
        self->pad_devices[i] = device;
        pad->connected = pad->mapped = true;
        pad->axis_count = FX_COUNT(raw_axes), pad->button_count = FX_COUNT(raw_buttons), pad->hat_count = 1;
        pad->raw_axes[6] = pad->raw_axes[7] = -1; /* triggers at rest */
        snprintf(pad->name, sizeof pad->name, "Controller %d", (int)device);
        memcpy(pad->guid, "616e64726f6964", 14); /* "android" */
        return pad;
    }
    return NULL;
}

static void remap(fx_platform_gamepad *pad) {
    for (int i = 0; i < 4; i++) pad->axes[i] = pad->raw_axes[i];
    pad->axes[FX_PLATFORM_PAD_LEFT_TRIGGER] = pad->raw_buttons[RAW_L2] ? 1 : (pad->raw_axes[6] + 1) / 2;
    pad->axes[FX_PLATFORM_PAD_RIGHT_TRIGGER] = pad->raw_buttons[RAW_R2] ? 1 : (pad->raw_axes[7] + 1) / 2;
    memcpy(pad->buttons, pad->raw_buttons, MAPPED_BUTTONS * sizeof *pad->buttons);
    uint8_t hat = pad->raw_hats[0];
    pad->buttons[FX_PLATFORM_PAD_DPAD_UP] = hat & FX_PLATFORM_HAT_UP, pad->buttons[FX_PLATFORM_PAD_DPAD_RIGHT] = hat & FX_PLATFORM_HAT_RIGHT;
    pad->buttons[FX_PLATFORM_PAD_DPAD_DOWN] = hat & FX_PLATFORM_HAT_DOWN, pad->buttons[FX_PLATFORM_PAD_DPAD_LEFT] = hat & FX_PLATFORM_HAT_LEFT;
}

static bool pad_key(fx_platform_gamepad *pad, int32_t code, bool down) {
    static const struct { int32_t code; uint8_t bit; } dpad[] = {
        {AKEYCODE_DPAD_UP, FX_PLATFORM_HAT_UP}, {AKEYCODE_DPAD_RIGHT, FX_PLATFORM_HAT_RIGHT},
        {AKEYCODE_DPAD_DOWN, FX_PLATFORM_HAT_DOWN}, {AKEYCODE_DPAD_LEFT, FX_PLATFORM_HAT_LEFT},
    };
    for (size_t i = 0; i < FX_COUNT(raw_buttons); i++)
        if (raw_buttons[i] == code) return pad->raw_buttons[i] = down, true;
    for (size_t i = 0; i < FX_COUNT(dpad); i++)
        if (dpad[i].code == code) return pad->raw_hats[0] = (uint8_t)(down ? pad->raw_hats[0] | dpad[i].bit : pad->raw_hats[0] & ~dpad[i].bit), true;
    return false;
}

static bool is_pad_key(int32_t code) {
    for (size_t i = 0; i < FX_COUNT(raw_buttons); i++)
        if (raw_buttons[i] == code) return true;
    return code >= AKEYCODE_DPAD_UP && code <= AKEYCODE_DPAD_RIGHT;
}

bool android_pad_event(android_impl *self, const AInputEvent *event) {
    int32_t source = AInputEvent_getSource(event), type = AInputEvent_getType(event);
    if (!is_controller(source)) return false;
    if (type == AINPUT_EVENT_TYPE_KEY) {
        int32_t action = AKeyEvent_getAction(event), code = AKeyEvent_getKeyCode(event);
        fx_platform_gamepad *pad = (action == AKEY_EVENT_ACTION_DOWN || action == AKEY_EVENT_ACTION_UP) && is_pad_key(code)
                                       ? slot_of(self, AInputEvent_getDeviceId(event)) : NULL;
        if (!pad) return false;
        pad_key(pad, code, action == AKEY_EVENT_ACTION_DOWN);
        remap(pad);
        return true;
    }
    if (type != AINPUT_EVENT_TYPE_MOTION || !AMotionEvent_getPointerCount(event)) return false;
    fx_platform_gamepad *pad = slot_of(self, AInputEvent_getDeviceId(event));
    if (!pad) return false;
    for (size_t i = 0; i < FX_COUNT(raw_axes); i++) pad->raw_axes[i] = FX_MIN(FX_MAX(AMotionEvent_getAxisValue(event, raw_axes[i], 0), -1.0f), 1.0f);
    float x = pad->raw_axes[4], y = pad->raw_axes[5];
    pad->raw_hats[0] = (uint8_t)((x < -0.5f ? FX_PLATFORM_HAT_LEFT : 0) | (x > 0.5f ? FX_PLATFORM_HAT_RIGHT : 0) | (y < -0.5f ? FX_PLATFORM_HAT_UP : 0) |
                                 (y > 0.5f ? FX_PLATFORM_HAT_DOWN : 0));
    remap(pad);
    return true;
}

void fx__android_poll_gamepads(void *impl, fx_platform_gamepad pads[FX_PLATFORM_MAX_GAMEPADS]) {
    memcpy(pads, ((android_impl *)impl)->pads, sizeof ((android_impl *)impl)->pads);
}
