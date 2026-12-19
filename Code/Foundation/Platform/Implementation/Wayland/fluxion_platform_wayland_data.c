/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The seat's data device. The clipboard: a selection offered as text is
 * read through a pipe, a second at most; text set is offered from a data
 * source of the program's, written to whoever asks. Drops: a drag offering
 * text/uri-list is accepted as a copy over every window, and what it drops
 * read and pushed as paths with the next pump. */
#include "fluxion_platform_wayland_internal.h"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <unistd.h>

/* How long the other program has to answer, in ms. */
#define ANSWER_MS 1000
#define URI_LIST "text/uri-list"

/* The text types read, best first, and those offered. */
static const char *const text_types[] = {"text/plain;charset=utf-8", "UTF8_STRING", "text/plain"};
static const char *const offered_types[] = {"text/plain;charset=utf-8", "text/plain", "UTF8_STRING"};

/* --- Offers ------------------------------------------------------------------------------- */

static void offer_type(void *data, wl_proxy *proxy, const char *mime) {
    (void)proxy;
    wl_offer *offer = data;
    offer->files |= !strcmp(mime, URI_LIST);
    for (int rank = 0; rank < (int)FX_COUNT(text_types); rank++)
        if (!strcmp(mime, text_types[rank]) && (offer->text < 0 || rank < offer->text)) offer->text = rank;
}

static void ignore(void) {}

static const struct {
    void (*offer)(void *, wl_proxy *, const char *);
    void (*source_actions)(void);
    void (*action)(void);
} offer_listener = {offer_type, ignore, ignore};

static void destroy_offer(wl_impl *self, wl_offer *offer) {
    if (!offer) return;
    wl_destroy_request(self, offer->proxy, DATA_OFFER_DESTROY);
    free(offer);
}

/* The offer a selection or a drag names, made by data_offer just before. */
static wl_offer *offer_of(wl_impl *self, wl_proxy *proxy) {
    wl_offer *offer = proxy ? self->w.wl_proxy_get_user_data(proxy) : NULL;
    if (offer == self->new_offer) self->new_offer = NULL;
    return offer;
}

/* What the offer holds as mime onto out: false when it was not all read in time. */
static bool receive(wl_impl *self, wl_proxy *offer, const char *mime, fx__bytes *out) {
    int fds[2];
    if (pipe2(fds, O_CLOEXEC)) return false;
    wl_request(self, offer, DATA_OFFER_RECEIVE, (wl_argument[]){{.s = mime}, {.h = fds[1]}});
    wl_flush(self);
    close(fds[1]);
    size_t start = out->len;
    uint64_t until = fx__now_ms() + ANSWER_MS;
    bool whole = false;
    for (char chunk[4096];;) {
        uint64_t now = fx__now_ms();
        struct pollfd p = {fds[0], POLLIN, 0};
        if (now >= until || poll(&p, 1, (int)(until - now)) <= 0) break;
        ssize_t n = read(fds[0], chunk, sizeof chunk);
        if (n == 0) whole = true;
        if (n <= 0 || !fx__bytes_append(out, chunk, (size_t)n)) break;
    }
    close(fds[0]);
    if (!whole) out->len = start;
    return whole;
}

/* --- The device ---------------------------------------------------------------------------- */

static void data_offer(void *data, wl_proxy *device, wl_proxy *proxy) {
    (void)device;
    wl_impl *self = data;
    destroy_offer(self, self->new_offer); /* one never named by a selection or a drag */
    if (!(self->new_offer = malloc(sizeof *self->new_offer))) {
        wl_destroy_request(self, proxy, DATA_OFFER_DESTROY);
        return;
    }
    *self->new_offer = (wl_offer){proxy, -1, false};
    self->w.wl_proxy_add_listener(proxy, &offer_listener, self->new_offer);
}

static void selection(void *data, wl_proxy *device, wl_proxy *proxy) {
    (void)device;
    wl_impl *self = data;
    destroy_offer(self, self->selection_offer);
    self->selection_offer = offer_of(self, proxy);
}

static void forget_drag(wl_impl *self) {
    destroy_offer(self, self->drag_offer);
    self->drag_offer = NULL, self->drag_window = NULL;
}

static void drag_enter(void *data, wl_proxy *device, uint32_t serial, wl_proxy *surface, wl_fixed x, wl_fixed y, wl_proxy *proxy) {
    (void)device;
    wl_impl *self = data;
    forget_drag(self);
    self->drag_offer = offer_of(self, proxy);
    self->drag_window = surface ? wl_window_of(self, surface) : NULL;
    self->drag_x = wl_fixed_to_double(x), self->drag_y = wl_fixed_to_double(y);
    wl_offer *offer = self->drag_offer;
    if (!offer) return;
    const char *taken = offer->files && self->drag_window ? URI_LIST : NULL;
    wl_request(self, offer->proxy, DATA_OFFER_ACCEPT, (wl_argument[]){{.u = serial}, {.s = taken}});
    if (taken && self->w.wl_proxy_get_version(offer->proxy) >= 3)
        wl_request(self, offer->proxy, DATA_OFFER_SET_ACTIONS, (wl_argument[]){{.u = DND_ACTION_COPY}, {.u = DND_ACTION_COPY}});
}

static void drag_leave(void *data, wl_proxy *device) {
    (void)device;
    forget_drag(data);
}

static void drag_motion(void *data, wl_proxy *device, uint32_t time, wl_fixed x, wl_fixed y) {
    (void)device, (void)time;
    wl_impl *self = data;
    self->drag_x = wl_fixed_to_double(x), self->drag_y = wl_fixed_to_double(y);
}

static void drop(void *data, wl_proxy *device) {
    (void)device;
    wl_impl *self = data;
    wl_offer *offer = self->drag_offer;
    if (offer && offer->files && self->drag_window) {
        self->dropped.len = 0;
        self->has_dropped = receive(self, offer->proxy, URI_LIST, &self->dropped);
        self->dropped_window = self->drag_window->id, self->dropped_x = self->drag_x, self->dropped_y = self->drag_y;
        if (self->w.wl_proxy_get_version(offer->proxy) >= 3) wl_request(self, offer->proxy, DATA_OFFER_FINISH, NULL);
    }
    forget_drag(self);
}

static const struct {
    void (*data_offer)(void *, wl_proxy *, wl_proxy *);
    void (*enter)(void *, wl_proxy *, uint32_t, wl_proxy *, wl_fixed, wl_fixed, wl_proxy *);
    void (*leave)(void *, wl_proxy *);
    void (*motion)(void *, wl_proxy *, uint32_t, wl_fixed, wl_fixed);
    void (*drop)(void *, wl_proxy *);
    void (*selection)(void *, wl_proxy *, wl_proxy *);
} device_listener = {data_offer, drag_enter, drag_leave, drag_motion, drop, selection};

void wl_data_device_open(wl_impl *self) {
    if (!self->data_manager || !self->seat) return;
    wl_argument args[] = {{.n = 0}, {.o = self->seat}};
    uint32_t version = self->w.wl_proxy_get_version(self->data_manager);
    if ((self->data_device = wl_construct(self, self->data_manager, DATA_MANAGER_GET_DEVICE, self->core.wl_data_device, version, args)))
        self->w.wl_proxy_add_listener(self->data_device, &device_listener, self);
}

void wl_hand_drop(wl_impl *self) {
    if (!self->has_dropped) return;
    self->has_dropped = false;
    linux_push_drop(self->ctx, self->dropped_window, self->dropped.items ? self->dropped.items : "", self->dropped.len, self->dropped_x, self->dropped_y);
}

void wl_window_data_gone(wl_impl *self, wl_window *win) {
    if (self->drag_window == win) self->drag_window = NULL;
    if (self->dropped_window == win->id) self->has_dropped = false;
}

void wl_data_close(wl_impl *self) {
    destroy_offer(self, self->new_offer);
    destroy_offer(self, self->selection_offer);
    destroy_offer(self, self->drag_offer);
    if (self->source) wl_destroy_request(self, self->source, DATA_SOURCE_DESTROY);
    if (self->data_device && self->w.wl_proxy_get_version(self->data_device) >= 2) wl_destroy_request(self, self->data_device, DATA_DEVICE_RELEASE);
    else if (self->data_device) self->w.wl_proxy_destroy(self->data_device);
    if (self->data_manager) self->w.wl_proxy_destroy(self->data_manager);
    free(self->clipboard.items);
    free(self->dropped.items);
}

/* --- The clipboard owned ------------------------------------------------------------------- */

/* What was set, to whoever asked: a reader gone ends it rather than the program. */
static void send(void *data, wl_proxy *source, const char *mime, int32_t fd) {
    (void)mime;
    wl_impl *self = data;
    struct sigaction ignore_pipe = {.sa_handler = SIG_IGN}, previous;
    sigaction(SIGPIPE, &ignore_pipe, &previous);
    uint64_t until = fx__now_ms() + ANSWER_MS;
    for (size_t sent = 0; source == self->source && sent < self->clipboard.len;) {
        uint64_t now = fx__now_ms();
        struct pollfd p = {fd, POLLOUT, 0};
        if (now >= until || poll(&p, 1, (int)(until - now)) <= 0) break;
        ssize_t n = write(fd, self->clipboard.items + sent, FX_MIN(self->clipboard.len - sent, 4096));
        if (n <= 0) break;
        sent += (size_t)n;
    }
    sigaction(SIGPIPE, &previous, NULL);
    close(fd);
}

static void cancelled(void *data, wl_proxy *source) {
    wl_impl *self = data;
    wl_destroy_request(self, source, DATA_SOURCE_DESTROY);
    if (source != self->source) return;
    self->source = NULL;
    self->clipboard.len = 0;
}

static const struct {
    void (*target)(void);
    void (*send)(void *, wl_proxy *, const char *, int32_t);
    void (*cancelled)(void *, wl_proxy *);
    void (*rest[3])(void);
} source_listener = {ignore, send, cancelled, {ignore, ignore, ignore}};

/* Only a window with the keyboard may take the selection, by the serial of an input of its. */
fx_platform_error fx__wl_set_clipboard_text(void *impl, const char *text, size_t len) {
    wl_impl *self = impl;
    if (!self->data_manager || !self->data_device || !self->keyboard_focus || !self->input_serial) return FX_PLATFORM_UNAVAILABLE;
    self->clipboard.len = 0;
    if (!fx__bytes_append(&self->clipboard, text, len)) return FX_PLATFORM_OUT_OF_MEMORY;
    uint32_t version = self->w.wl_proxy_get_version(self->data_manager);
    wl_proxy *source = wl_construct(self, self->data_manager, DATA_MANAGER_CREATE_SOURCE, self->core.wl_data_source, version, &(wl_argument){.n = 0});
    if (!source) return FX_PLATFORM_UNAVAILABLE;
    self->w.wl_proxy_add_listener(source, &source_listener, self);
    for (size_t i = 0; i < FX_COUNT(offered_types); i++) wl_request(self, source, DATA_SOURCE_OFFER, &(wl_argument){.s = offered_types[i]});
    wl_request(self, self->data_device, DATA_DEVICE_SET_SELECTION, (wl_argument[]){{.o = source}, {.u = self->input_serial}});
    if (self->source) wl_destroy_request(self, self->source, DATA_SOURCE_DESTROY);
    self->source = source;
    wl_flush(self);
    return FX_PLATFORM_OK;
}

fx_platform_error fx__wl_clipboard_text(void *impl, fx__bytes *out) {
    wl_impl *self = impl;
    if (!self->data_device) return FX_PLATFORM_UNAVAILABLE;
    if (self->source) return fx__bytes_append(out, self->clipboard.items, self->clipboard.len) ? FX_PLATFORM_OK : FX_PLATFORM_OUT_OF_MEMORY;
    wl_offer *offer = self->selection_offer;
    if (offer && offer->text >= 0) receive(self, offer->proxy, text_types[offer->text], out);
    return FX_PLATFORM_OK;
}

bool fx__wl_has_clipboard_text(void *impl) {
    wl_impl *self = impl;
    return self->source ? self->clipboard.len > 0 : self->selection_offer && self->selection_offer->text >= 0;
}
