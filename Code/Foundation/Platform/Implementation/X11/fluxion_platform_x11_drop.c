/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Files dropped, by XDND 5: a drag that offers text/uri-list is accepted as
 * a copy over every window, and its drop converted from XdndSelection into
 * the window, then pushed as the local paths the list names. */
#include "fluxion_platform_x11_internal.h"

static void send(x11_impl *self, Window to, Atom kind, const long data[5]) {
    XEvent message = {0};
    message.xclient = (XClientMessageEvent){.type = ClientMessage, .send_event = 1, .display = self->display, .window = to, .message_type = kind, .format = 32};
    memcpy(message.xclient.data.l, data, 5 * sizeof *data);
    self->x.XSendEvent(self->display, to, 0, 0, &message);
    self->x.XFlush(self->display);
}

static void finish(x11_impl *self, bool taken) {
    long data[5] = {(long)self->drag.target, taken, taken ? (long)self->atom.xdnd_action_copy : 0, 0, 0};
    send(self, self->drag.source, self->atom.xdnd_finished, data);
    self->drag = (x11_drag){0};
}

/* Whether the drag offers a list of files: in the message, or past three types in XdndTypeList. */
static bool offers_files(x11_impl *self, Window source, const XClientMessageEvent *m) {
    long types[64];
    const long *list = m->data.l + 2;
    size_t n = 3;
    if (m->data.l[1] & 1) list = types, n = x11_read_longs(self, source, self->atom.xdnd_type_list, XA_ATOM, types, FX_COUNT(types));
    for (size_t i = 0; i < n; i++)
        if ((Atom)list[i] == self->atom.uri_list) return true;
    return false;
}

void x11_drag_message(x11_impl *self, x11_window *win, const XClientMessageEvent *m) {
    x11_drag *drag = &self->drag;
    x11_atoms *a = &self->atom;
    Window source = (Window)m->data.l[0];
    if (m->message_type == a->xdnd_enter) {
        *drag = (x11_drag){.source = source, .target = win->window, .version = (m->data.l[1] >> 24) & 0xFF};
        drag->has_files = offers_files(self, source, m);
        return;
    }
    if (source != drag->source || win->window != drag->target) return;
    if (m->message_type == a->xdnd_position) {
        unsigned long at = (unsigned long)m->data.l[2];
        int x = 0, y = 0;
        Window child;
        self->x.XTranslateCoordinates(self->display, self->root, win->window, (int)(at >> 16 & 0xFFFF), (int)(at & 0xFFFF), &x, &y, &child);
        drag->x = x, drag->y = y;
        long status[5] = {(long)win->window, drag->has_files | 2, 0, 0, drag->has_files ? (long)a->xdnd_action_copy : 0};
        send(self, source, a->xdnd_status, status);
    } else if (m->message_type == a->xdnd_leave) *drag = (x11_drag){0};
    else if (m->message_type == a->xdnd_drop) {
        if (!drag->has_files) return finish(self, false);
        self->x.XDeleteProperty(self->display, win->window, a->xdnd_selection);
        self->x.XConvertSelection(self->display, a->xdnd_selection, a->uri_list, a->xdnd_selection, win->window, drag->version >= 1 ? (Time)m->data.l[2] : 0);
        self->x.XFlush(self->display);
    }
}

void x11_drop_arrived(x11_impl *self, x11_window *win, const XSelectionEvent *notice) {
    x11_drag *drag = &self->drag;
    if (notice->selection != self->atom.xdnd_selection || !drag->source || win->window != drag->target) return;
    fx__bytes text = {0};
    bool read = notice->property && x11_read_property(self, win->window, notice->property, &text);
    finish(self, read && linux_push_drop(self->ctx, win->id, text.items ? text.items : "", text.len, drag->x, drag->y));
    free(text.items);
}
