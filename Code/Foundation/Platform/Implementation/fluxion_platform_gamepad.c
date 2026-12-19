/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Controllers: SDL-style mappings over what the backend reads raw. */
#include "fluxion_platform_internal.h"

#include <math.h>

typedef struct fx__source {
    uint8_t kind; /* 0 none, 1 button, 2 axis, 3 hat */
    uint8_t index, half; /* half: 0 whole, 1 positive, 2 negative */
    bool inverted;
    uint8_t hat_mask;
} fx__source;

struct fx__mapping {
    char guid[32];
    fx__source buttons[FX_PLATFORM_PAD_BUTTON_COUNT], axes[FX_PLATFORM_PAD_AXIS_COUNT];
};

static bool read_button(fx__source s, const fx_platform_gamepad *pad) {
    switch (s.kind) {
    case 1: return s.index < pad->button_count && pad->raw_buttons[s.index];
    case 2: return s.index < pad->axis_count && (s.half == 2 ? pad->raw_axes[s.index] < 0 : pad->raw_axes[s.index] > 0);
    case 3: return s.index < pad->hat_count && (pad->raw_hats[s.index] & s.hat_mask);
    default: return false;
    }
}

static float read_axis(fx__source s, const fx_platform_gamepad *pad, bool trigger) {
    float v;
    switch (s.kind) {
    case 2: {
        if (s.index >= pad->axis_count) return 0;
        float raw = pad->raw_axes[s.index];
        v = s.half == 1 ? FX_MAX(0.0f, raw) * 2 - 1 : s.half == 2 ? FX_MAX(0.0f, -raw) * 2 - 1 : raw;
        break;
    }
    case 1: v = s.index < pad->button_count && pad->raw_buttons[s.index] ? 1.0f : -1.0f; break;
    case 3: v = s.index < pad->hat_count && (pad->raw_hats[s.index] & s.hat_mask) ? 1.0f : -1.0f; break;
    default: return 0;
    }
    if (s.inverted) v = -v;
    if (trigger) return (v + 1) / 2;
    return v < -1 ? -1 : v > 1 ? 1 : v;
}

static void apply_mapping(const fx__mapping *m, fx_platform_gamepad *pad) {
    for (int i = 0; i < FX_PLATFORM_PAD_BUTTON_COUNT; i++) pad->buttons[i] = read_button(m->buttons[i], pad);
    for (int i = 0; i < FX_PLATFORM_PAD_AXIS_COUNT; i++) pad->axes[i] = read_axis(m->axes[i], pad, i >= FX_PLATFORM_PAD_LEFT_TRIGGER);
    pad->mapped = true;
}

static const fx__mapping *find_mapping(const fx_platform_context *ctx, const char *guid) {
    for (size_t i = 0; i < ctx->mapping_len; i++)
        if (!memcmp(ctx->mappings[i].guid, guid, 32)) return &ctx->mappings[i];
    return NULL;
}

void fx__refresh_gamepads(fx_platform_context *ctx) {
    if (!ctx->vt->poll_gamepads) return;
    bool before[FX_PLATFORM_MAX_GAMEPADS];
    for (int i = 0; i < FX_PLATFORM_MAX_GAMEPADS; i++) before[i] = ctx->pads[i].connected;
    ctx->vt->poll_gamepads(ctx->impl, ctx->pads);
    for (size_t i = 0; i < FX_PLATFORM_MAX_GAMEPADS; i++) {
        fx_platform_gamepad *pad = &ctx->pads[i];
        if (pad->connected && !pad->mapped) {
            const fx__mapping *m = find_mapping(ctx, pad->guid);
            if (m) apply_mapping(m, pad);
        }
        if (pad->connected == before[i]) continue;
        fx_platform_event e = {.kind = pad->connected ? FX_PLATFORM_EVENT_GAMEPAD_CONNECTED : FX_PLATFORM_EVENT_GAMEPAD_DISCONNECTED};
        e.gamepad.index = i;
        fx__push(ctx, &e);
    }
}

const fx_platform_gamepad *fx_platform_gamepads(const fx_platform_context *ctx) {
    return ctx->pads;
}

float fx_platform_axis_deadzone(float value, float dead) {
    float a = fabsf(value);
    if (a <= dead) return 0;
    return (value < 0 ? -1.0f : 1.0f) * (a - dead) / (1 - dead);
}

static const char *const button_names[FX_PLATFORM_PAD_BUTTON_COUNT] = {
    "a", "b", "x", "y", "leftshoulder", "rightshoulder", "back", "start", "guide", "leftstick", "rightstick", "dpup", "dpright", "dpdown", "dpleft",
};
static const char *const axis_names[FX_PLATFORM_PAD_AXIS_COUNT] = {"leftx", "lefty", "rightx", "righty", "lefttrigger", "righttrigger"};

static bool parse_number(const char *p, const char *end, uint8_t *out) {
    if (p >= end) return false;
    unsigned v = 0;
    for (; p < end; p++) {
        if (*p < '0' || *p > '9' || (v = v * 10 + (unsigned)(*p - '0')) > 255) return false;
    }
    return *out = (uint8_t)v, true;
}

static bool parse_source(const char *p, const char *end, fx__source *s) {
    *s = (fx__source){0};
    if (end - p < 2) return false;
    if (*p == '+') s->half = 1, p++;
    else if (*p == '-') s->half = 2, p++;
    if (p < end && end[-1] == '~') s->inverted = true, end--;
    if (end - p < 2) return false;
    if (*p == 'b') return s->kind = 1, parse_number(p + 1, end, &s->index);
    if (*p == 'a') return s->kind = 2, parse_number(p + 1, end, &s->index);
    if (*p == 'h') {
        const char *dot = memchr(p, '.', (size_t)(end - p));
        uint8_t mask;
        if (!dot || !parse_number(p + 1, dot, &s->index) || !parse_number(dot + 1, end, &mask)) return false;
        return s->kind = 3, s->hat_mask = mask & 15, true;
    }
    return false;
}

static void trim(const char **p, const char **end) {
    while (*p < *end && strchr(" \t\r", **p)) (*p)++;
    while (*end > *p && strchr(" \t\r", (*end)[-1])) (*end)--;
}

static bool for_this_system(const char *line, const char *end) {
    static const char marker[] = "platform:";
    const char *at = NULL;
    for (const char *p = line; p + sizeof marker - 1 <= end; p++)
        if (!memcmp(p, marker, sizeof marker - 1)) { at = p + sizeof marker - 1; break; }
    if (!at) return true;
    const char *stop = memchr(at, ',', (size_t)(end - at));
    if (!stop) stop = end;
    trim(&at, &stop);
#if FX_PLATFORM_WINDOWS
    static const char ours[] = "Windows";
#elif FX_PLATFORM_ANDROID
    static const char ours[] = "Android";
#elif FX_PLATFORM_LINUX
    static const char ours[] = "Linux";
#elif FX_PLATFORM_APPLE
    static const char ours[] = "Mac OS X";
#else
    static const char ours[] = "";
    return true;
#endif
    return (size_t)(stop - at) == sizeof ours - 1 && !memcmp(at, ours, sizeof ours - 1);
}

static bool parse_mapping(const char *p, const char *end, fx__mapping *m) {
    *m = (fx__mapping){{0}};
    const char *comma = memchr(p, ',', (size_t)(end - p));
    if (!comma) return false;
    const char *g = p, *ge = comma;
    trim(&g, &ge);
    if (ge - g != 32) return false;
    memcpy(m->guid, g, 32);
    p = memchr(comma + 1, ',', (size_t)(end - comma - 1)); /* past the name */
    if (!p) return true;
    while (p < end) {
        const char *f = p + 1, *fe = memchr(f, ',', (size_t)(end - f));
        if (!fe) fe = end;
        p = fe;
        trim(&f, &fe);
        const char *colon = memchr(f, ':', (size_t)(fe - f));
        if (!colon) continue;
        size_t key_len = (size_t)(colon - f);
        fx__source s;
        for (int i = 0; i < FX_PLATFORM_PAD_BUTTON_COUNT; i++)
            if (strlen(button_names[i]) == key_len && !memcmp(f, button_names[i], key_len) && parse_source(colon + 1, fe, &s)) m->buttons[i] = s;
        for (int i = 0; i < FX_PLATFORM_PAD_AXIS_COUNT; i++)
            if (strlen(axis_names[i]) == key_len && !memcmp(f, axis_names[i], key_len) && parse_source(colon + 1, fe, &s)) m->axes[i] = s;
    }
    return true;
}

size_t fx_platform_update_gamepad_mappings(fx_platform_context *ctx, const char *text, size_t len) {
    size_t taken = 0;
    for (const char *p = text, *end = text + len; p < end;) {
        const char *line = p, *stop = memchr(p, '\n', (size_t)(end - p));
        if (!stop) stop = end;
        p = stop + 1;
        trim(&line, &stop);
        if (line == stop || *line == '#' || !for_this_system(line, stop)) continue;
        fx__mapping m;
        if (!parse_mapping(line, stop, &m)) continue;
        fx__mapping *slot = (fx__mapping *)find_mapping(ctx, m.guid);
        if (!slot) {
            if (!GROW(ctx->mappings, ctx->mapping_cap, ctx->mapping_len + 1)) break;
            slot = &ctx->mappings[ctx->mapping_len++];
        }
        *slot = m;
        taken++;
    }
    for (int i = 0; i < FX_PLATFORM_MAX_GAMEPADS; i++) {
        const fx__mapping *m = ctx->pads[i].connected ? find_mapping(ctx, ctx->pads[i].guid) : NULL;
        if (m) apply_mapping(m, &ctx->pads[i]);
    }
    return taken;
}

static void hex16(char *out, uint16_t v) {
    static const char hex[] = "0123456789abcdef";
    out[0] = hex[(v >> 4) & 15], out[1] = hex[v & 15], out[2] = hex[(v >> 12) & 15], out[3] = hex[(v >> 8) & 15];
}

void fx__gamepad_clear(fx_platform_gamepad *pad) {
    *pad = (fx_platform_gamepad){0};
    memset(pad->guid, '0', 32);
}

void fx__guid_from_usb(char out[33], uint16_t bus, uint16_t vendor, uint16_t product, uint16_t version) {
    memset(out, '0', 32);
    out[32] = 0;
    hex16(out, bus), hex16(out + 8, vendor), hex16(out + 16, product), hex16(out + 24, version);
}

float fx__normalize_axis(int32_t value, int32_t minimum, int32_t maximum) {
    if (maximum <= minimum) return 0;
    float v = (float)(value - minimum) / (float)(maximum - minimum) * 2 - 1;
    return v < -1 ? -1 : v > 1 ? 1 : v;
}
