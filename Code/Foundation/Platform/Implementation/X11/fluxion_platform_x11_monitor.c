/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Monitors: each connected RandR output with a CRTC, its work area what
 * _NET_WORKAREA leaves of it; without RandR the root window, whole.
 * Fullscreen is _NET_WM_STATE_FULLSCREEN over the monitor's rectangle, and
 * EXCLUSIVE changes its CRTC's mode first, put back when the window leaves. */
#include "fluxion_platform_x11_internal.h"

static const XRRModeInfo *find_mode(const XRRScreenResources *res, RRMode id) {
    for (int i = 0; i < res->nmode; i++)
        if (res->modes[i].id == id) return &res->modes[i];
    return NULL;
}

static fx_platform_video_mode video_mode(const XRRModeInfo *m) {
    double total = (double)m->h_total * m->v_total;
    return (fx_platform_video_mode){m->width, m->height, 0, total > 0 ? (uint32_t)((double)m->dot_clock / total + 0.5) : 0};
}

static fx_platform_rect intersect(fx_platform_rect a, fx_platform_rect b) {
    int32_t left = FX_MAX(a.x, b.x), top = FX_MAX(a.y, b.y);
    int32_t right = FX_MIN(a.x + (int32_t)a.width, b.x + (int32_t)b.width), bottom = FX_MIN(a.y + (int32_t)a.height, b.y + (int32_t)b.height);
    return right <= left || bottom <= top ? a : (fx_platform_rect){left, top, (uint32_t)(right - left), (uint32_t)(bottom - top)};
}

static bool work_area(x11_impl *self, fx_platform_rect *out) {
    long v[4];
    if (x11_read_longs(self, self->root, self->atom.net_workarea, self->atom.cardinal, v, 4) < 4) return false;
    *out = (fx_platform_rect){(int32_t)v[0], (int32_t)v[1], (uint32_t)v[2], (uint32_t)v[3]};
    return true;
}

/* Each connected output with a CRTC, as each(self, res, output, info, crtc, context) is handed it, until that says stop. */
typedef bool (*output_fn)(x11_impl *self, XRRScreenResources *res, RROutput output, XRROutputInfo *info, XRRCrtcInfo *crtc, void *context);

static bool each_output(x11_impl *self, output_fn each, void *context) {
    XRRScreenResources *res = self->has_randr ? self->xr.XRRGetScreenResourcesCurrent(self->display, self->root) : NULL;
    if (!res) return false;
    bool stopped = false;
    for (int i = 0; i < res->noutput && !stopped; i++) {
        XRROutputInfo *info = self->xr.XRRGetOutputInfo(self->display, res, res->outputs[i]);
        if (!info) continue;
        XRRCrtcInfo *crtc = info->connection == 0 && info->crtc ? self->xr.XRRGetCrtcInfo(self->display, res, info->crtc) : NULL;
        if (crtc) stopped = each(self, res, res->outputs[i], info, crtc, context), self->xr.XRRFreeCrtcInfo(crtc);
        self->xr.XRRFreeOutputInfo(info);
    }
    self->xr.XRRFreeScreenResources(res);
    return true;
}

typedef struct listing {
    fx__monitor_list *out;
    fx_platform_rect work;
    bool has_work, failed;
    RROutput primary;
} listing;

static bool add_monitor(x11_impl *self, XRRScreenResources *res, RROutput output, XRROutputInfo *info, XRRCrtcInfo *crtc, void *context) {
    listing *l = context;
    fx_platform_monitor m = {.bounds = {crtc->x, crtc->y, crtc->width, crtc->height}};
    m.work_area = l->has_work ? intersect(m.bounds, l->work) : m.bounds;
    m.physical_width_mm = (uint32_t)info->mm_width, m.physical_height_mm = (uint32_t)info->mm_height;
    m.scale_x = m.scale_y = self->scale;
    m.primary = output == l->primary;
    const XRRModeInfo *now = find_mode(res, crtc->mode);
    if (now) m.current = video_mode(now);
    fx__set_name(m.name, sizeof m.name, info->name ? info->name : "", info->name ? (size_t)info->name_len : 0);
    return l->failed = !fx__monitor_push(l->out, &m);
}

fx_platform_error fx__x11_monitors(void *impl, fx__monitor_list *out) {
    x11_impl *self = impl;
    listing l = {.out = out};
    l.has_work = work_area(self, &l.work);
    if (self->has_randr) l.primary = self->xr.XRRGetOutputPrimary(self->display, self->root);
    if (each_output(self, add_monitor, &l)) return l.failed ? FX_PLATFORM_OUT_OF_MEMORY : FX_PLATFORM_OK;
    /* No RandR: the screen as one. */
    Window root;
    int x, y;
    unsigned width = 0, height = 0, border, depth = 0;
    self->x.XGetGeometry(self->display, self->root, &root, &x, &y, &width, &height, &border, &depth);
    fx_platform_monitor m = {.name = "screen", .bounds = {0, 0, width, height}, .current = {width, height, depth, 0}, .primary = true};
    m.work_area = l.has_work ? intersect(m.bounds, l.work) : m.bounds;
    m.scale_x = m.scale_y = self->scale;
    return fx__monitor_push(out, &m) ? FX_PLATFORM_OK : FX_PLATFORM_OUT_OF_MEMORY;
}

typedef struct modes_of {
    const fx_platform_monitor *monitor;
    fx__mode_list *out;
    bool failed;
} modes_of;

static bool add_modes(x11_impl *self, XRRScreenResources *res, RROutput output, XRROutputInfo *info, XRRCrtcInfo *crtc, void *context) {
    (void)self, (void)output;
    modes_of *m = context;
    if (crtc->x != m->monitor->bounds.x || crtc->y != m->monitor->bounds.y) return false;
    for (int i = 0; i < info->nmode && !m->failed; i++) {
        const XRRModeInfo *mode = find_mode(res, info->modes[i]);
        if (mode) m->failed = !fx__mode_push(m->out, video_mode(mode));
    }
    return true;
}

fx_platform_error fx__x11_monitor_modes(void *impl, const fx_platform_monitor *monitor, fx__mode_list *out) {
    modes_of m = {monitor, out, false};
    if (!each_output(impl, add_modes, &m)) return fx__mode_push(out, monitor->current) ? FX_PLATFORM_OK : FX_PLATFORM_OUT_OF_MEMORY;
    return m.failed ? FX_PLATFORM_OUT_OF_MEMORY : FX_PLATFORM_OK;
}

ptrdiff_t fx__x11_window_monitor(void *impl, void *native, const fx_platform_monitor *list, size_t count) {
    x11_window *win = native;
    int at[2];
    x11_position(impl, win, at);
    int64_t right = at[0] + (int64_t)FX_MAX(win->width, 1u), bottom = at[1] + (int64_t)FX_MAX(win->height, 1u);
    ptrdiff_t best = -1;
    int64_t most = 0;
    for (size_t i = 0; i < count; i++) {
        const fx_platform_rect *b = &list[i].bounds;
        int64_t w = FX_MIN(right, b->x + (int64_t)b->width) - FX_MAX((int64_t)at[0], (int64_t)b->x);
        int64_t h = FX_MIN(bottom, b->y + (int64_t)b->height) - FX_MAX((int64_t)at[1], (int64_t)b->y);
        if (w > 0 && h > 0 && w * h > most) most = w * h, best = (ptrdiff_t)i;
    }
    return best;
}

typedef struct switching {
    x11_window *win;
    const fx_platform_monitor *monitor;
    fx_platform_video_mode wanted;
    fx_platform_rect area;
    fx_platform_error err;
} switching;

static bool switch_mode(x11_impl *self, XRRScreenResources *res, RROutput output, XRROutputInfo *info, XRRCrtcInfo *crtc, void *context) {
    switching *s = context;
    if (crtc->x != s->monitor->bounds.x || crtc->y != s->monitor->bounds.y) return false;
    /* The mode of the size wanted whose refresh is nearest. */
    RRMode best = 0;
    uint32_t best_gap = UINT32_MAX;
    for (int i = 0; i < info->nmode; i++) {
        const XRRModeInfo *m = find_mode(res, info->modes[i]);
        if (!m || m->width != s->wanted.width || m->height != s->wanted.height) continue;
        uint32_t hz = video_mode(m).refresh_hz, want = s->wanted.refresh_hz;
        uint32_t gap = !want ? 0 : hz > want ? hz - want : want - hz;
        if (gap < best_gap) best_gap = gap, best = info->modes[i];
    }
    if (!best) return s->err = FX_PLATFORM_UNAVAILABLE, true;
    x11_window *win = s->win;
    if (best != crtc->mode) {
        bool first = !win->changed_crtc;
        if (first) {
            win->changed_crtc = info->crtc, win->previous_mode = crtc->mode, win->previous_rotation = crtc->rotation;
            win->previous_crtc_x = crtc->x, win->previous_crtc_y = crtc->y;
        }
        if (self->xr.XRRSetCrtcConfig(self->display, res, info->crtc, res->config_timestamp, crtc->x, crtc->y, best, crtc->rotation, &output, 1)) {
            if (first) win->changed_crtc = 0;
            return s->err = FX_PLATFORM_UNAVAILABLE, true;
        }
    }
    const XRRModeInfo *chosen = find_mode(res, best);
    s->area = (fx_platform_rect){crtc->x, crtc->y, chosen->width, chosen->height};
    s->err = FX_PLATFORM_OK;
    return true;
}

void x11_restore_crtc(x11_impl *self, x11_window *win) {
    if (!win->changed_crtc) return;
    XRRScreenResources *res = self->xr.XRRGetScreenResourcesCurrent(self->display, self->root);
    XRRCrtcInfo *crtc = res ? self->xr.XRRGetCrtcInfo(self->display, res, win->changed_crtc) : NULL;
    if (crtc) {
        self->xr.XRRSetCrtcConfig(self->display, res, win->changed_crtc, res->config_timestamp, win->previous_crtc_x, win->previous_crtc_y,
                                  win->previous_mode, win->previous_rotation, crtc->outputs, crtc->noutput);
        self->xr.XRRFreeCrtcInfo(crtc);
    }
    if (res) self->xr.XRRFreeScreenResources(res);
    win->changed_crtc = 0;
}

fx_platform_error fx__x11_set_fullscreen(void *impl, void *native, const fx_platform_fullscreen *wanted, const fx_platform_monitor *target) {
    x11_impl *self = impl;
    x11_window *win = native;
    if (wanted->kind == FX_PLATFORM_WINDOWED) {
        if (!win->is_fullscreen) return FX_PLATFORM_OK;
        x11_restore_crtc(self, win);
        x11_send_state(self, win->window, 0, self->atom.net_wm_state_fullscreen, 0);
        self->x.XMoveResizeWindow(self->display, win->window, win->saved_win_x, win->saved_win_y, FX_MAX(win->saved_width, 1u),
                                  FX_MAX(win->saved_height, 1u));
        self->x.XFlush(self->display);
        win->is_fullscreen = false;
        return FX_PLATFORM_OK;
    }
    if (!target) return FX_PLATFORM_UNAVAILABLE;
    if (!win->is_fullscreen) {
        int at[2];
        x11_position(self, win, at);
        win->saved_win_x = at[0], win->saved_win_y = at[1], win->saved_width = win->width, win->saved_height = win->height;
    }
    fx_platform_rect area = target->bounds;
    if (wanted->kind == FX_PLATFORM_EXCLUSIVE) {
        switching s = {win, target, wanted->mode, area, FX_PLATFORM_UNAVAILABLE};
        if (!each_output(self, switch_mode, &s) || s.err) return FX_PLATFORM_UNAVAILABLE;
        area = s.area;
    }
    self->x.XMoveResizeWindow(self->display, win->window, area.x, area.y, FX_MAX(area.width, 1u), FX_MAX(area.height, 1u));
    x11_send_state(self, win->window, 1, self->atom.net_wm_state_fullscreen, 0);
    win->is_fullscreen = true;
    return FX_PLATFORM_OK;
}
