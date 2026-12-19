/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Controllers through XInput: four slots, the Xbox layout, so every pad is
 * mapped without a mapping file. Asking about an empty slot takes from a
 * fraction of a millisecond to several, so the pump never does: a thread of
 * its own asks about the empty ones when the system says a device arrived
 * (and every few seconds besides, for a device it said nothing about), and
 * the pump reads only the slots that thread found a pad in. */
#include "fluxion_platform_win_internal.h"

#include <dbt.h>

#define SLOTS 4
#define PROBE_EVERY_MS 2000

/* GUID_DEVINTERFACE_HID and XUSB's: a pad on Bluetooth, and one on a cable or a receiver. */
static const GUID hid_interface = {0x4D1E55B2, 0xF16F, 0x11CF, {0x88, 0xCB, 0x00, 0x11, 0x11, 0x00, 0x00, 0x30}};
static const GUID xusb_interface = {0xEC87F1E3, 0xC13B, 0x4100, {0xB5, 0xF7, 0x8B, 0x84, 0xD5, 0x42, 0x60, 0xCB}};

typedef struct xinput_pad {
    WORD buttons;
    BYTE left_trigger, right_trigger;
    SHORT thumb_lx, thumb_ly, thumb_rx, thumb_ry;
} xinput_pad;

typedef struct xinput_state {
    DWORD packet;
    xinput_pad pad;
} xinput_state;

typedef struct xinput_caps {
    BYTE type, sub_type;
    WORD flags;
    xinput_pad pad;
    WORD vibration[2];
} xinput_caps;

typedef DWORD(WINAPI *get_state_fn)(DWORD, xinput_state *);
typedef DWORD(WINAPI *get_caps_fn)(DWORD, DWORD, xinput_caps *);

enum {
    DPAD_UP = 0x0001, DPAD_DOWN = 0x0002, DPAD_LEFT = 0x0004, DPAD_RIGHT = 0x0008, START = 0x0010, BACK = 0x0020,
    LEFT_THUMB = 0x0040, RIGHT_THUMB = 0x0080, LEFT_SHOULDER = 0x0100, RIGHT_SHOULDER = 0x0200, A = 0x1000, B = 0x2000, X = 0x4000, Y = 0x8000,
};

static DWORD WINAPI probe(void *param) {
    win_pads *pads = param;
    get_state_fn get_state = (get_state_fn)(void (*)(void))pads->get_state;
    do {
        unsigned present = atomic_load(&pads->present);
        for (DWORD i = 0; i < SLOTS; i++) {
            xinput_state state;
            if (!(present & 1u << i) && get_state(i, &state) == ERROR_SUCCESS) atomic_fetch_or(&pads->present, 1u << i);
        }
        HANDLE ends[2] = {pads->stop, pads->rescan};
        if (WaitForMultipleObjects(2, ends, FALSE, PROBE_EVERY_MS) == WAIT_OBJECT_0) return 0;
        Sleep(50); /* a device arriving is ready for XInput a moment later */
    } while (true);
}

void fx__win_pads_rescan(win_pads *pads) {
    if (pads->rescan) SetEvent(pads->rescan);
}

static bool pads_open(win_pads *pads, HWND listener) {
    if (pads->tried) return pads->thread != NULL;
    pads->tried = true;
    static const wchar_t *const names[] = {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"};
    for (size_t i = 0; i < FX_COUNT(names) && !pads->lib; i++) pads->lib = LoadLibraryExW(names[i], NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!pads->lib || !(pads->get_state = GetProcAddress(pads->lib, "XInputGetState"))) return false;
    pads->get_caps = GetProcAddress(pads->lib, "XInputGetCapabilities");
    if (!(pads->stop = CreateEventW(NULL, TRUE, FALSE, NULL)) || !(pads->rescan = CreateEventW(NULL, FALSE, FALSE, NULL))) return false;
    DEV_BROADCAST_DEVICEINTERFACE_W filter = {sizeof filter, DBT_DEVTYP_DEVICEINTERFACE};
    const GUID *interfaces[2] = {&hid_interface, &xusb_interface};
    for (int i = 0; i < 2; i++) {
        filter.dbcc_classguid = *interfaces[i];
        pads->notify[i] = RegisterDeviceNotificationW(listener, &filter, DEVICE_NOTIFY_WINDOW_HANDLE);
    }
    pads->thread = CreateThread(NULL, 64 * 1024, probe, pads, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    return pads->thread != NULL;
}

void fx__win_pads_close(win_pads *pads) {
    if (pads->thread) {
        SetEvent(pads->stop);
        WaitForSingleObject(pads->thread, INFINITE);
        CloseHandle(pads->thread);
    }
    for (int i = 0; i < 2; i++)
        if (pads->notify[i]) UnregisterDeviceNotification(pads->notify[i]);
    if (pads->stop) CloseHandle(pads->stop);
    if (pads->rescan) CloseHandle(pads->rescan);
    if (pads->lib) FreeLibrary(pads->lib);
    *pads = (win_pads){0};
}

static const char *sub_type_name(BYTE sub_type) {
    switch (sub_type) {
    case 2: return "Xbox Wheel";
    case 3: return "Xbox Arcade Stick";
    case 4: return "Xbox Flight Stick";
    case 5: return "Xbox Dance Pad";
    case 6: return "Xbox Guitar";
    case 7: return "Xbox Guitar (alternate)";
    case 8: return "Xbox Drum Kit";
    case 11: return "Xbox Guitar Bass";
    case 19: return "Xbox Arcade Pad";
    default: return "Xbox Controller";
    }
}

static float stick(SHORT v) {
    float f = (float)v / 32767.0f;
    return f < -1 ? -1 : f;
}

/* Raw as SDL and GLFW order XInput (up negative, triggers -1 to 1), and mapped straight across. */
static void fill_state(fx_platform_gamepad *pad, const xinput_pad *x) {
    static const WORD order[10] = {A, B, X, Y, LEFT_SHOULDER, RIGHT_SHOULDER, BACK, START, LEFT_THUMB, RIGHT_THUMB};
    static const WORD mapped[FX_PLATFORM_PAD_BUTTON_COUNT] = {
        A, B, X, Y, LEFT_SHOULDER, RIGHT_SHOULDER, BACK, START, 0, LEFT_THUMB, RIGHT_THUMB, DPAD_UP, DPAD_RIGHT, DPAD_DOWN, DPAD_LEFT,
    };
    pad->axis_count = 6, pad->button_count = 10, pad->hat_count = 1;
    pad->raw_axes[0] = stick(x->thumb_lx), pad->raw_axes[1] = -stick(x->thumb_ly);
    pad->raw_axes[2] = stick(x->thumb_rx), pad->raw_axes[3] = -stick(x->thumb_ry);
    pad->raw_axes[4] = (float)x->left_trigger / 127.5f - 1, pad->raw_axes[5] = (float)x->right_trigger / 127.5f - 1;
    for (int i = 0; i < 10; i++) pad->raw_buttons[i] = (x->buttons & order[i]) != 0;
    pad->raw_hats[0] = (uint8_t)((x->buttons & DPAD_UP ? FX_PLATFORM_HAT_UP : 0) | (x->buttons & DPAD_RIGHT ? FX_PLATFORM_HAT_RIGHT : 0) |
                                 (x->buttons & DPAD_DOWN ? FX_PLATFORM_HAT_DOWN : 0) | (x->buttons & DPAD_LEFT ? FX_PLATFORM_HAT_LEFT : 0));
    memcpy(pad->axes, pad->raw_axes, 4 * sizeof *pad->axes);
    pad->axes[FX_PLATFORM_PAD_LEFT_TRIGGER] = (float)x->left_trigger / 255.0f;
    pad->axes[FX_PLATFORM_PAD_RIGHT_TRIGGER] = (float)x->right_trigger / 255.0f;
    for (int i = 0; i < FX_PLATFORM_PAD_BUTTON_COUNT; i++) pad->buttons[i] = (x->buttons & mapped[i]) != 0;
    pad->mapped = true;
}

void fx__win_poll_gamepads(void *impl, fx_platform_gamepad pads[FX_PLATFORM_MAX_GAMEPADS]) {
    win_impl *self = impl;
    win_pads *x = &self->pads;
    if (!pads_open(x, self->wake)) return;
    get_state_fn get_state = (get_state_fn)(void (*)(void))x->get_state;
    unsigned present = atomic_load(&x->present);
    for (DWORD i = 0; i < SLOTS; i++) {
        fx_platform_gamepad *pad = &pads[i];
        if (!(present & 1u << i)) continue;
        xinput_state state;
        if (get_state(i, &state) != ERROR_SUCCESS) {
            atomic_fetch_and(&x->present, ~(1u << i));
            fx__gamepad_clear(pad);
            continue;
        }
        if (!pad->connected) {
            xinput_caps caps;
            get_caps_fn get_caps = (get_caps_fn)(void (*)(void))x->get_caps;
            const char *name = get_caps && get_caps(i, 0, &caps) == ERROR_SUCCESS ? sub_type_name(caps.sub_type) : "Xbox Controller";
            fx__set_name(pad->name, sizeof pad->name, name, strlen(name));
            memcpy(pad->guid, "78696e70757400000000000000000000", 33);
            pad->connected = true;
        }
        fill_state(pad, &state.pad);
    }
}
