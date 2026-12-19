/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* libxkbcommon, opened when a compositor first sends a keymap: what a key is
 * with nothing held, and what it types - through the locale's compose table
 * where the library has one, so dead keys and Compose sequences work. */
#include "fluxion_platform_linux_internal.h"

typedef struct xkb_context xkb_context;
typedef struct xkb_keymap xkb_keymap;
typedef struct xkb_state xkb_state;
typedef struct xkb_compose_table xkb_compose_table;
typedef struct xkb_compose_state xkb_compose_state;

enum { KEYMAP_FORMAT_TEXT_V1 = 1, COMPOSE_COMPOSING = 1, COMPOSE_COMPOSED, COMPOSE_CANCELLED, COMPOSE_ACCEPTED = 1 };

#define XKB_CALLS(X, O)                                                                                                                    \
    X(xkb_context *, xkb_context_new, (int))                                                                                               \
    X(void, xkb_context_unref, (xkb_context *))                                                                                            \
    X(xkb_keymap *, xkb_keymap_new_from_string, (xkb_context *, const char *, int, int))                                                   \
    X(void, xkb_keymap_unref, (xkb_keymap *))                                                                                              \
    X(xkb_state *, xkb_state_new, (xkb_keymap *))                                                                                          \
    X(void, xkb_state_unref, (xkb_state *))                                                                                                \
    X(int, xkb_state_update_mask, (xkb_state *, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t))                               \
    X(int, xkb_state_key_get_utf8, (xkb_state *, uint32_t, char *, size_t))                                                                \
    X(uint32_t, xkb_state_key_get_one_sym, (xkb_state *, uint32_t))                                                                        \
    O(uint32_t, xkb_state_key_get_layout, (xkb_state *, uint32_t))                                                                         \
    O(int, xkb_keymap_key_get_syms_by_level, (xkb_keymap *, uint32_t, uint32_t, uint32_t, const uint32_t **))                             \
    O(xkb_compose_table *, xkb_compose_table_new_from_locale, (xkb_context *, const char *, int))                                         \
    O(void, xkb_compose_table_unref, (xkb_compose_table *))                                                                                \
    O(xkb_compose_state *, xkb_compose_state_new, (xkb_compose_table *, int))                                                              \
    O(void, xkb_compose_state_unref, (xkb_compose_state *))                                                                                \
    O(int, xkb_compose_state_feed, (xkb_compose_state *, uint32_t))                                                                        \
    O(int, xkb_compose_state_get_status, (xkb_compose_state *))                                                                            \
    O(int, xkb_compose_state_get_utf8, (xkb_compose_state *, char *, size_t))                                                              \
    O(void, xkb_compose_state_reset, (xkb_compose_state *))
FX_CALLS(xkb_calls, XKB_CALLS);

struct linux_xkb {
    fx_dyn_handle lib;
    xkb_calls x;
    xkb_context *context;
    xkb_keymap *keymap;
    xkb_state *state;
    xkb_compose_table *table;
    xkb_compose_state *compose;
};

static const fx_dyn_field xkb_fields[] = FX_CALL_FIELDS(XKB_CALLS);

static const char *locale(void) {
    static const char *const names[] = {"LC_ALL", "LC_CTYPE", "LANG"};
    for (size_t i = 0; i < FX_COUNT(names); i++) {
        const char *value = getenv(names[i]);
        if (value && *value) return value;
    }
    return "C";
}

static void open_compose(linux_xkb *k) {
    xkb_calls *x = &k->x;
    bool whole = x->xkb_compose_table_new_from_locale && x->xkb_compose_state_new && x->xkb_compose_state_feed && x->xkb_compose_state_get_status &&
                 x->xkb_compose_state_get_utf8 && x->xkb_compose_state_reset && x->xkb_compose_state_unref && x->xkb_compose_table_unref;
    if (!whole || !(k->table = x->xkb_compose_table_new_from_locale(k->context, locale(), 0))) return;
    if (!(k->compose = x->xkb_compose_state_new(k->table, 0))) x->xkb_compose_table_unref(k->table), k->table = NULL;
}

linux_xkb *linux_xkb_open(void) {
    static const char *const names[] = {"libxkbcommon.so.0", "libxkbcommon.so"};
    linux_xkb *k = calloc(1, sizeof *k);
    if (!k || !(k->lib = fx__bind(names, FX_COUNT(names), xkb_fields, FX_COUNT(xkb_fields), k->x.procs))) return free(k), NULL;
    if (!(k->context = k->x.xkb_context_new(0))) {
        fx_dyn_close(k->lib), free(k);
        return NULL;
    }
    open_compose(k);
    return k;
}

void linux_xkb_close(linux_xkb *k) {
    if (!k) return;
    if (k->compose) k->x.xkb_compose_state_unref(k->compose), k->x.xkb_compose_table_unref(k->table);
    if (k->state) k->x.xkb_state_unref(k->state), k->x.xkb_keymap_unref(k->keymap);
    k->x.xkb_context_unref(k->context);
    fx_dyn_close(k->lib);
    free(k);
}

void linux_xkb_set_keymap(linux_xkb *k, const char *source) {
    xkb_keymap *keymap = k->x.xkb_keymap_new_from_string(k->context, source, KEYMAP_FORMAT_TEXT_V1, 0);
    xkb_state *state = keymap ? k->x.xkb_state_new(keymap) : NULL;
    if (!state) {
        if (keymap) k->x.xkb_keymap_unref(keymap);
        return;
    }
    if (k->state) k->x.xkb_state_unref(k->state), k->x.xkb_keymap_unref(k->keymap);
    k->keymap = keymap, k->state = state;
}

void linux_xkb_update_mods(linux_xkb *k, uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group) {
    if (k->state) k->x.xkb_state_update_mask(k->state, depressed, latched, locked, 0, 0, group);
}

static size_t ended(int n) {
    return n > 0 ? FX_MIN((size_t)n, 63) : 0;
}

size_t linux_xkb_key_text(linux_xkb *k, uint32_t code, char out[64]) {
    if (!k->state) return 0;
    uint32_t keycode = code + 8;
    if (k->compose && k->x.xkb_compose_state_feed(k->compose, k->x.xkb_state_key_get_one_sym(k->state, keycode)) == COMPOSE_ACCEPTED) {
        switch (k->x.xkb_compose_state_get_status(k->compose)) {
        case COMPOSE_COMPOSING: return 0;
        case COMPOSE_COMPOSED: {
            size_t n = ended(k->x.xkb_compose_state_get_utf8(k->compose, out, 64));
            k->x.xkb_compose_state_reset(k->compose);
            return n;
        }
        case COMPOSE_CANCELLED: k->x.xkb_compose_state_reset(k->compose); return 0;
        default: break;
        }
    }
    return ended(k->x.xkb_state_key_get_utf8(k->state, keycode, out, 64));
}

uint32_t linux_xkb_base_sym(linux_xkb *k, uint32_t code) {
    if (!k->state) return 0;
    uint32_t keycode = code + 8;
    if (!k->x.xkb_state_key_get_layout || !k->x.xkb_keymap_key_get_syms_by_level) return k->x.xkb_state_key_get_one_sym(k->state, keycode);
    uint32_t layout = k->x.xkb_state_key_get_layout(k->state, keycode);
    const uint32_t *syms = NULL;
    if (layout == UINT32_MAX || k->x.xkb_keymap_key_get_syms_by_level(k->keymap, keycode, layout, 0, &syms) <= 0 || !syms) return 0;
    return syms[0];
}
