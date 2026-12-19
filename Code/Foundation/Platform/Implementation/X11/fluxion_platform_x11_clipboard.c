/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The CLIPBOARD selection, on a window of its own made when first wanted.
 * Read: converted to UTF8_STRING into a property of that window - in pieces
 * when the owner sends it INCR - or STRING, Latin-1, where UTF-8 is not
 * offered; a second at most. Owned: what was set is handed to whoever asks,
 * as UTF-8, a list of targets, or MULTIPLE of these; and as the program ends
 * it is given to a clipboard manager, if one runs, to keep. */
#include "fluxion_platform_x11_internal.h"

/* How long another program has to answer, in ms. */
#define ANSWER_MS 1000

static Window selection_window(x11_impl *self) {
    if (!self->selection) {
        XSetWindowAttributes attributes = {.event_mask = PropertyChangeMask};
        self->selection = self->x.XCreateWindow(self->display, self->root, 0, 0, 1, 1, 0, 0, InputOnly, NULL, CWEventMask, &attributes);
    }
    return self->selection;
}

static bool wait_for(x11_impl *self, int kind, XEvent *ev, uint64_t until) {
    while (!self->x.XCheckTypedWindowEvent(self->display, self->selection, kind, ev))
        if (!x11_wait_until(self, until)) return false;
    return true;
}

static bool wait_for_new_value(x11_impl *self, uint64_t until) {
    XEvent ev;
    while (wait_for(self, PropertyNotify, &ev, until))
        if (ev.xproperty.atom == self->atom.our_property && ev.xproperty.state == PropertyNewValue) return true;
    return false;
}

Atom x11_read_property(x11_impl *self, Window window, Atom property, fx__bytes *out) {
    Atom kind = 0;
    int format = 0;
    unsigned long count = 0, after = 0;
    unsigned char *data = NULL;
    if (self->x.XGetWindowProperty(self->display, window, property, 0, 0x7FFFFFFF, 1, 0, &kind, &format, &count, &after, &data)) return 0;
    size_t unit = format == 8 ? 1 : format == 16 ? 2 : format == 32 ? sizeof(long) : 0;
    if (!unit || (data && !fx__bytes_append(out, data, count * unit))) kind = 0;
    if (data) self->x.XFree(data);
    return kind;
}

/* The clipboard as target onto out: false when its owner would not, or took too long. */
static bool convert(x11_impl *self, Atom target, fx__bytes *out) {
    Window window = self->selection;
    XEvent ev;
    while (self->x.XCheckTypedWindowEvent(self->display, window, SelectionNotify, &ev)) {}
    self->x.XDeleteProperty(self->display, window, self->atom.our_property);
    self->x.XConvertSelection(self->display, self->atom.clipboard, target, self->atom.our_property, window, 0);
    uint64_t until = fx__now_ms() + ANSWER_MS;
    if (!wait_for(self, SelectionNotify, &ev, until) || !ev.xselection.property) return false;
    while (self->x.XCheckTypedWindowEvent(self->display, window, PropertyNotify, &ev))
        if (ev.xproperty.atom == self->atom.our_property && ev.xproperty.state == PropertyNewValue) break;
    size_t start = out->len;
    Atom kind = x11_read_property(self, window, self->atom.our_property, out);
    if (kind != self->atom.incr) return kind != 0;
    /* INCR: the owner sends pieces, each read as it comes; an empty one ends it. */
    out->len = start;
    for (;;) {
        size_t before = out->len;
        if (!wait_for_new_value(self, fx__now_ms() + ANSWER_MS) || !x11_read_property(self, window, self->atom.our_property, out)) {
            out->len = start;
            return false;
        }
        if (out->len == before) return true;
    }
}

fx_platform_error fx__x11_set_clipboard_text(void *impl, const char *text, size_t len) {
    x11_impl *self = impl;
    Window window = selection_window(self);
    if (!window) return FX_PLATFORM_UNAVAILABLE;
    self->clipboard.len = 0;
    if (!fx__bytes_append(&self->clipboard, text, len)) return FX_PLATFORM_OUT_OF_MEMORY;
    self->x.XSetSelectionOwner(self->display, self->atom.clipboard, window, 0);
    self->owns_clipboard = self->x.XGetSelectionOwner(self->display, self->atom.clipboard) == window;
    return self->owns_clipboard ? FX_PLATFORM_OK : FX_PLATFORM_UNAVAILABLE;
}

fx_platform_error fx__x11_clipboard_text(void *impl, fx__bytes *out) {
    x11_impl *self = impl;
    Window window = selection_window(self), owner = self->x.XGetSelectionOwner(self->display, self->atom.clipboard);
    if (!window) return FX_PLATFORM_UNAVAILABLE;
    if (owner == window) return fx__bytes_append(out, self->clipboard.items, self->clipboard.len) ? FX_PLATFORM_OK : FX_PLATFORM_OUT_OF_MEMORY;
    if (!owner || convert(self, self->atom.utf8_string, out)) return FX_PLATFORM_OK;
    fx__bytes latin1 = {0};
    if (convert(self, XA_STRING, &latin1) && fx__bytes_reserve(out, latin1.len * 2)) {
        out->len += x11_latin1_to_utf8(latin1.items, latin1.len, out->items + out->len);
        out->items[out->len] = 0;
    }
    free(latin1.items);
    return FX_PLATFORM_OK;
}

bool fx__x11_has_clipboard_text(void *impl) {
    x11_impl *self = impl;
    Window window = selection_window(self), owner = self->x.XGetSelectionOwner(self->display, self->atom.clipboard);
    if (!window || !owner) return false;
    if (owner == window) return self->clipboard.len > 0;
    fx__bytes listed = {0};
    bool found = false;
    if (convert(self, self->atom.targets, &listed)) {
        const Atom *targets = (const Atom *)(void *)listed.items;
        for (size_t i = 0; i < listed.len / sizeof(Atom) && !found; i++)
            found = targets[i] == self->atom.utf8_string || targets[i] == self->atom.utf8_mime || targets[i] == XA_STRING;
    }
    free(listed.items);
    return found;
}

/* --- Owning it ---------------------------------------------------------------- */

static bool convert_for(x11_impl *self, Window requestor, Atom target, Atom property);

/* MULTIPLE: pairs of target and property, each converted, a failed one's property set to None. */
static bool convert_multiple(x11_impl *self, Window requestor, Atom property) {
    Atom kind = 0;
    int format = 0;
    unsigned long count = 0, after = 0;
    unsigned char *data = NULL;
    if (self->x.XGetWindowProperty(self->display, requestor, property, 0, 0x7FFFFFFF, 0, self->atom.atom_pair, &kind, &format, &count, &after, &data) ||
        !data)
        return false;
    bool ok = kind == self->atom.atom_pair && format == 32;
    Atom *pairs = (Atom *)(void *)data;
    for (unsigned long i = 0; ok && i + 1 < count; i += 2)
        if (pairs[i] == self->atom.multiple || !convert_for(self, requestor, pairs[i], pairs[i + 1])) pairs[i + 1] = 0;
    if (ok) self->x.XChangeProperty(self->display, requestor, property, self->atom.atom_pair, 32, PropModeReplace, data, (int)count);
    self->x.XFree(data);
    return ok;
}

static bool convert_for(x11_impl *self, Window requestor, Atom target, Atom property) {
    x11_atoms *a = &self->atom;
    if (target == a->targets) {
        Atom offered[4] = {a->targets, a->multiple, a->utf8_string, a->utf8_mime};
        self->x.XChangeProperty(self->display, requestor, property, XA_ATOM, 32, PropModeReplace, offered, 4);
        return true;
    }
    if (target == a->utf8_string || target == a->utf8_mime) {
        long words = self->x.XExtendedMaxRequestSize(self->display);
        if (words <= 0) words = self->x.XMaxRequestSize(self->display);
        if (self->clipboard.len > (size_t)FX_MAX(words - 64, 0) * 4) return false; /* more than one request carries */
        self->x.XChangeProperty(self->display, requestor, property, target, 8, PropModeReplace, self->clipboard.items, (int)self->clipboard.len);
        return true;
    }
    return target == a->multiple && convert_multiple(self, requestor, property);
}

static int ignore_error(Display *display, void *error) {
    (void)display, (void)error;
    return 0;
}

static void answer(x11_impl *self, const XSelectionRequestEvent *request) {
    XErrorHandler previous = self->x.XSetErrorHandler(ignore_error); /* the requestor may be gone */
    Atom property = request->property ? request->property : request->target;
    bool converted = self->owns_clipboard && request->selection == self->atom.clipboard && convert_for(self, request->requestor, request->target, property);
    XEvent reply = {0};
    reply.xselection = (XSelectionEvent){.type = SelectionNotify, .send_event = 1, .display = self->display, .requestor = request->requestor,
                                         .selection = request->selection, .target = request->target, .property = converted ? property : 0,
                                         .time = request->time};
    self->x.XSendEvent(self->display, request->requestor, 0, 0, &reply);
    self->x.XSync(self->display, 0);
    self->x.XSetErrorHandler(previous);
}

void x11_selection_event(x11_impl *self, XEvent *ev) {
    if (ev->type == SelectionRequest) answer(self, &ev->xselectionrequest);
    else if (ev->type == SelectionClear && ev->xselectionclear.selection == self->atom.clipboard) {
        self->owns_clipboard = false;
        free(self->clipboard.items);
        self->clipboard = (fx__bytes){0};
    }
}

void x11_clipboard_close(x11_impl *self) {
    if (!self->selection) return;
    Display *d = self->display;
    if (self->owns_clipboard && self->x.XGetSelectionOwner(d, self->atom.clipboard) == self->selection &&
        self->x.XGetSelectionOwner(d, self->atom.clipboard_manager)) {
        /* SAVE_TARGETS: the manager asks for the text, answered here, then says it is done. */
        self->x.XConvertSelection(d, self->atom.clipboard_manager, self->atom.save_targets, 0, self->selection, 0);
        uint64_t until = fx__now_ms() + ANSWER_MS;
        XEvent ev;
        for (bool done = false; !done;) {
            while (self->x.XCheckTypedWindowEvent(d, self->selection, SelectionRequest, &ev)) answer(self, &ev.xselectionrequest);
            if (self->x.XCheckTypedWindowEvent(d, self->selection, SelectionNotify, &ev)) done = ev.xselection.selection == self->atom.clipboard_manager;
            else done = !x11_wait_until(self, until);
        }
    }
    self->x.XDestroyWindow(d, self->selection);
    free(self->clipboard.items);
}
