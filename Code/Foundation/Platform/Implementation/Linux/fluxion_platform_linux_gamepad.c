/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Controllers through evdev: every /dev/input/event node with X and Y axes
 * and a joystick or gamepad button is one, looked for again once a second.
 * A pad the kernel lays out as its gamepad spec says (BTN_SOUTH and the rest)
 * is mapped here; any other waits for an SDL mapping in the core. */
#include "fluxion_platform_linux_internal.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define MOST_NODES 32
#define RESCAN_PUMPS 60
#define NONE 255

typedef struct pad_node {
    int fd;
    uint8_t number, dpad_hat;
    bool follows_spec;
    uint16_t axis_codes[8], button_codes[32], hat_codes[4];
    int32_t axis_min[8], axis_max[8];
    uint8_t mapped_axis[FX_PLATFORM_PAD_AXIS_COUNT], mapped_button[FX_PLATFORM_PAD_BUTTON_COUNT];
} pad_node;

struct linux_gamepads {
    pad_node nodes[FX_PLATFORM_MAX_GAMEPADS];
    uint8_t countdown;
};

static const uint16_t axis_codes[FX_PLATFORM_PAD_AXIS_COUNT] = {ABS_X, ABS_Y, ABS_RX, ABS_RY, ABS_Z, ABS_RZ};
static const uint16_t button_codes[FX_PLATFORM_PAD_BUTTON_COUNT] = {
    BTN_SOUTH, BTN_EAST, BTN_WEST, BTN_NORTH, BTN_TL, BTN_TR, BTN_SELECT, BTN_START,
    BTN_MODE,  BTN_THUMBL, BTN_THUMBR, BTN_DPAD_UP, BTN_DPAD_RIGHT, BTN_DPAD_DOWN, BTN_DPAD_LEFT,
};

static void forget(pad_node *node) {
    *node = (pad_node){.fd = -1};
}

static bool bit(const uint8_t *bits, size_t size, size_t index) {
    return index / 8 < size && (bits[index / 8] >> (index % 8)) & 1;
}

static uint8_t find(const uint16_t *codes, uint8_t count, uint16_t code) {
    for (uint8_t i = 0; i < count; i++)
        if (codes[i] == code) return i;
    return NONE;
}

static void apply_layout(const pad_node *node, fx_platform_gamepad *pad) {
    memset(pad->axes, 0, sizeof pad->axes);
    memset(pad->buttons, 0, sizeof pad->buttons);
    for (int i = 0; i < FX_PLATFORM_PAD_AXIS_COUNT; i++)
        if (node->mapped_axis[i] != NONE) {
            float v = pad->raw_axes[node->mapped_axis[i]];
            pad->axes[i] = i >= FX_PLATFORM_PAD_LEFT_TRIGGER ? (v + 1) / 2 : v;
        }
    for (int i = 0; i < FX_PLATFORM_PAD_BUTTON_COUNT; i++)
        if (node->mapped_button[i] != NONE) pad->buttons[i] = pad->raw_buttons[node->mapped_button[i]];
    if (node->dpad_hat != NONE)
        for (int i = 0; i < 4; i++)
            if (pad->raw_hats[node->dpad_hat] & (1 << i)) pad->buttons[FX_PLATFORM_PAD_DPAD_UP + i] = true;
    /* Triggers that are only buttons, pressed all the way or not at all. */
    static const uint16_t digital[2] = {BTN_TL2, BTN_TR2};
    for (int i = 0; i < 2; i++) {
        uint8_t at = find(node->button_codes, pad->button_count, digital[i]);
        if (node->mapped_axis[FX_PLATFORM_PAD_LEFT_TRIGGER + i] == NONE && at != NONE && pad->raw_buttons[at]) pad->axes[FX_PLATFORM_PAD_LEFT_TRIGGER + i] = 1;
    }
    pad->mapped = true;
}

static bool describe(int fd, uint8_t number, pad_node *node, fx_platform_gamepad *pad) {
    uint8_t keys[(KEY_MAX + 1) / 8] = {0}, abs[(ABS_MAX + 1) / 8] = {0};
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys) < 0 || ioctl(fd, EVIOCGBIT(EV_ABS, sizeof abs), abs) < 0) return false;
    if (!bit(abs, sizeof abs, ABS_X) || !bit(abs, sizeof abs, ABS_Y)) return false;
    bool has_button = false;
    for (size_t code = BTN_JOYSTICK; code <= BTN_DPAD_RIGHT && !has_button; code++) has_button = bit(keys, sizeof keys, code);
    if (!has_button) return false;
    *node = (pad_node){.fd = fd, .number = number, .dpad_hat = NONE};
    memset(node->mapped_axis, NONE, sizeof node->mapped_axis);
    memset(node->mapped_button, NONE, sizeof node->mapped_button);
    fx__gamepad_clear(pad);
    pad->connected = true;
    if (ioctl(fd, EVIOCGNAME(sizeof pad->name - 1), pad->name) < 0) strcpy(pad->name, "Joystick");
    struct input_id id;
    if (ioctl(fd, EVIOCGID, &id) >= 0) fx__guid_from_usb(pad->guid, id.bustype, id.vendor, id.product, id.version);
    for (uint16_t code = 0; code <= ABS_MAX; code++) {
        if (!bit(abs, sizeof abs, code)) continue;
        if (code >= ABS_HAT0X && code <= ABS_HAT3Y) {
            if ((code - ABS_HAT0X) % 2 == 0 && pad->hat_count < FX_COUNT(node->hat_codes)) node->hat_codes[pad->hat_count++] = code;
            continue;
        }
        struct input_absinfo info;
        if (pad->axis_count >= FX_COUNT(node->axis_codes) || ioctl(fd, EVIOCGABS(code), &info) < 0 || info.maximum <= info.minimum) continue;
        node->axis_codes[pad->axis_count] = code;
        node->axis_min[pad->axis_count] = info.minimum;
        node->axis_max[pad->axis_count] = info.maximum;
        pad->raw_axes[pad->axis_count++] = fx__normalize_axis(info.value, info.minimum, info.maximum);
    }
    for (uint16_t code = BTN_JOYSTICK; code <= KEY_MAX && pad->button_count < FX_COUNT(node->button_codes); code++)
        if (bit(keys, sizeof keys, code)) node->button_codes[pad->button_count++] = code;
    for (int i = 0; i < FX_PLATFORM_PAD_AXIS_COUNT; i++) node->mapped_axis[i] = find(node->axis_codes, pad->axis_count, axis_codes[i]);
    for (int i = 0; i < FX_PLATFORM_PAD_BUTTON_COUNT; i++) node->mapped_button[i] = find(node->button_codes, pad->button_count, button_codes[i]);
    if (pad->hat_count && node->hat_codes[0] == ABS_HAT0X) node->dpad_hat = 0;
    node->follows_spec = node->mapped_button[FX_PLATFORM_PAD_A] != NONE;
    if (node->follows_spec) apply_layout(node, pad);
    return true;
}

static void apply(const pad_node *node, fx_platform_gamepad *pad, const struct input_event *ev) {
    uint8_t at;
    if (ev->type == EV_KEY && (at = find(node->button_codes, pad->button_count, ev->code)) != NONE) pad->raw_buttons[at] = ev->value != 0;
    if (ev->type != EV_ABS) return;
    for (uint8_t i = 0; i < pad->hat_count; i++) {
        uint16_t code = node->hat_codes[i];
        if (ev->code != code && ev->code != code + 1) continue;
        /* X sets left and right, Y up and down. */
        uint8_t less = ev->code == code ? FX_PLATFORM_HAT_LEFT : FX_PLATFORM_HAT_UP, more = ev->code == code ? FX_PLATFORM_HAT_RIGHT : FX_PLATFORM_HAT_DOWN;
        pad->raw_hats[i] = (uint8_t)((pad->raw_hats[i] & ~(less | more)) | (ev->value < 0 ? less : 0) | (ev->value > 0 ? more : 0));
        return;
    }
    if ((at = find(node->axis_codes, pad->axis_count, ev->code)) != NONE)
        pad->raw_axes[at] = fx__normalize_axis(ev->value, node->axis_min[at], node->axis_max[at]);
}

/* Whatever the node has said since; false when it is gone. */
static bool drain(const pad_node *node, fx_platform_gamepad *pad) {
    struct input_event events[16];
    for (;;) {
        ssize_t got = read(node->fd, events, sizeof events);
        if (got < 0) {
            if (errno == EINTR) continue;
            return errno == EAGAIN;
        }
        if (got == 0) return false;
        size_t count = (size_t)got / sizeof *events;
        for (size_t i = 0; i < count; i++) apply(node, pad, &events[i]);
        if (count < FX_COUNT(events)) return true;
    }
}

static void scan(linux_gamepads *g, fx_platform_gamepad pads[FX_PLATFORM_MAX_GAMEPADS]) {
    for (uint8_t number = 0; number < MOST_NODES; number++) {
        size_t slot = FX_PLATFORM_MAX_GAMEPADS;
        bool open_already = false;
        for (size_t i = 0; i < FX_PLATFORM_MAX_GAMEPADS; i++) {
            if (g->nodes[i].fd >= 0 && g->nodes[i].number == number) open_already = true;
            if (g->nodes[i].fd < 0 && slot == FX_PLATFORM_MAX_GAMEPADS) slot = i;
        }
        if (open_already) continue;
        if (slot == FX_PLATFORM_MAX_GAMEPADS) return;
        char path[32];
        snprintf(path, sizeof path, "/dev/input/event%u", number);
        int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        if (!describe(fd, number, &g->nodes[slot], &pads[slot])) {
            close(fd);
            forget(&g->nodes[slot]);
            fx__gamepad_clear(&pads[slot]);
        }
    }
}

linux_gamepads *linux_gamepads_open(void) {
    linux_gamepads *g = calloc(1, sizeof *g);
    if (g)
        for (size_t i = 0; i < FX_PLATFORM_MAX_GAMEPADS; i++) forget(&g->nodes[i]);
    return g;
}

void linux_gamepads_close(linux_gamepads *g) {
    if (!g) return;
    for (size_t i = 0; i < FX_PLATFORM_MAX_GAMEPADS; i++)
        if (g->nodes[i].fd >= 0) close(g->nodes[i].fd);
    free(g);
}

void linux_gamepads_poll(linux_gamepads *g, fx_platform_gamepad pads[FX_PLATFORM_MAX_GAMEPADS]) {
    if (!g) return;
    if (g->countdown == 0) scan(g, pads), g->countdown = RESCAN_PUMPS;
    else g->countdown--;
    for (size_t i = 0; i < FX_PLATFORM_MAX_GAMEPADS; i++) {
        pad_node *node = &g->nodes[i];
        if (node->fd < 0) continue;
        if (!drain(node, &pads[i])) {
            close(node->fd);
            forget(node);
            fx__gamepad_clear(&pads[i]);
        } else if (node->follows_spec) apply_layout(node, &pads[i]);
        else pads[i].mapped = false; /* the core's mapping, read again */
    }
}
