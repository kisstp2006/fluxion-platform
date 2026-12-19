/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The event loop's costs, timed on this machine's windowing system: an idle
 * pump, a wake from the same thread and from another, a timed wait with
 * nothing to end it, a resize round trip, a title, a window made and
 * destroyed, the monitors enumerated and the clipboard asked about.
 *
 *   zig build bench                              timings, printed
 *   zig build bench -- --out platform.json       and written as fluxion-bench-v1
 *   zig build bench -- --only pump               the cases whose name has this in it
 *   zig build bench -- --rounds 15               more rounds (9 by default)
 *
 * Each round repeats the operation until it has taken at least 30 ms; the
 * median and the 95th percentile of the rounds are kept, per operation. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include "fluxion_platform.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
static uint64_t now_ns(void) {
    static LARGE_INTEGER f;
    LARGE_INTEGER t;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t);
    return (uint64_t)((double)t.QuadPart * 1e9 / (double)f.QuadPart);
}
typedef HANDLE thread;
static DWORD WINAPI poster_main(void *arg);
static thread spawn(void *arg) { return CreateThread(NULL, 0, poster_main, arg, 0, NULL); }
static void join(thread t) { WaitForSingleObject(t, INFINITE), CloseHandle(t); }
#else
#include <pthread.h>
#include <time.h>
static uint64_t now_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
}
typedef pthread_t thread;
static void *poster_main(void *arg);
static thread spawn(void *arg) {
    thread t;
    pthread_create(&t, NULL, poster_main, arg);
    return t;
}
static void join(thread t) { pthread_join(t, NULL); }
#endif

#define MS 1000000ull
#define WAKE_TIMEOUT_MS 20
static fx_platform_context *ctx;
static fx_platform_window win;
static volatile uint64_t sink;

static int drain(void) {
    if (fx_platform_pump(ctx)) return 0;
    fx_platform_event e;
    while (fx_platform_poll(ctx, &e)) sink += e.kind;
    return 1;
}

/* --- The operations ------------------------------------------------------------- */

static int pump_idle(void *arg) {
    (void)arg;
    return drain();
}

typedef struct wakes {
    uint64_t waits, woken;
    atomic_uint_fast64_t asked;
    atomic_bool stop;
} wakes;

static void note(wakes *w, uint64_t ns) {
    w->waits++;
    if (ns < WAKE_TIMEOUT_MS / 2 * MS) w->woken++;
}

static double woken_pct(const wakes *w) {
    return w->waits ? 100.0 * (double)w->woken / (double)w->waits : 0;
}

static int same_thread_wake(void *arg) {
    uint64_t s = now_ns();
    fx_platform_post(ctx);
    if (fx_platform_pump_wait(ctx, WAKE_TIMEOUT_MS)) return 0;
    note(arg, now_ns() - s);
    fx_platform_event e;
    while (fx_platform_poll(ctx, &e)) sink += e.kind;
    return 1;
}

#ifdef _WIN32
static DWORD WINAPI poster_main(void *arg) {
#else
static void *poster_main(void *arg) {
#endif
    wakes *w = arg;
    uint64_t answered = 0;
    while (!atomic_load(&w->stop)) {
        uint64_t asked = atomic_load(&w->asked);
        if (asked != answered) answered = asked, fx_platform_post(ctx);
    }
    return 0;
}

static int cross_thread_wake(void *arg) {
    wakes *w = arg;
    uint64_t s = now_ns();
    atomic_fetch_add(&w->asked, 1);
    if (fx_platform_pump_wait(ctx, WAKE_TIMEOUT_MS)) return 0;
    note(w, now_ns() - s);
    fx_platform_event e;
    while (fx_platform_poll(ctx, &e)) sink += e.kind;
    return 1;
}

static int timed_wait(void *arg) {
    if (fx_platform_pump_wait(ctx, *(int32_t *)arg)) return 0;
    fx_platform_event e;
    while (fx_platform_poll(ctx, &e)) sink += e.kind;
    return 1;
}

typedef struct resizing {
    bool flip;
    uint64_t resizes, pumps;
} resizing;

static int resize_roundtrip(void *arg) {
    resizing *r = arg;
    r->flip = !r->flip;
    if (fx_platform_window_set_size(ctx, win, r->flip ? 641 : 640, 360)) return 0;
    for (uint64_t pumps = 1; pumps <= 10000; pumps++) {
        if (fx_platform_pump(ctx)) return 0;
        bool seen = false;
        fx_platform_event e;
        while (fx_platform_poll(ctx, &e)) seen |= e.kind == FX_PLATFORM_EVENT_RESIZE;
        if (seen) return r->resizes++, r->pumps += pumps, 1;
    }
    return 0;
}

static int set_title(void *arg) {
    unsigned *n = arg;
    char title[64];
    snprintf(title, sizeof title, "fluxion-platform-bench %u", ++*n % 1000);
    return fx_platform_window_set_title(ctx, win, title) == FX_PLATFORM_OK;
}

static int create_destroy(void *arg) {
    (void)arg;
    fx_platform_window_desc desc = fx_platform_window_desc_default();
    desc.title = "fluxion-platform-bench-extra", desc.width = 320, desc.height = 200, desc.visible = false;
    fx_platform_window w;
    if (fx_platform_window_create(ctx, &desc, &w)) return 0;
    fx_platform_window_destroy(ctx, w);
    return drain();
}

static int monitors_refresh(void *arg) {
    (void)arg;
    size_t n;
    if (fx_platform_refresh_monitors(ctx)) return 0;
    fx_platform_monitors(ctx, &n);
    sink += n;
    return 1;
}

static int clipboard_has_text(void *arg) {
    (void)arg;
    sink += fx_platform_has_clipboard_text(ctx);
    return 1;
}

/* --- Timing, and fluxion-bench-v1 ----------------------------------------------- */

typedef int (*op_fn)(void *arg);
typedef struct timing {
    uint64_t median, p95, iters;
} timing;

static int compare(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return x < y ? -1 : x > y;
}

/* Once to warm up, then as many runs as make a round of 30 ms, rounds times. */
static int measure(int rounds, void *arg, op_fn op, timing *t) {
    if (!op(arg)) return 0;
    uint64_t batch = 1, per_op;
    for (;;) {
        uint64_t s = now_ns();
        for (uint64_t i = 0; i < batch; i++)
            if (!op(arg)) return 0;
        uint64_t took = now_ns() - s;
        if (took >= 3 * MS) {
            per_op = took / batch ? took / batch : 1;
            break;
        }
        batch *= took < 100000 ? 10 : 2;
    }
    uint64_t reps = (30 * MS + per_op - 1) / per_op, samples[64];
    for (int r = 0; r < rounds; r++) {
        uint64_t s = now_ns();
        for (uint64_t i = 0; i < reps; i++)
            if (!op(arg)) return 0;
        samples[r] = (now_ns() - s) / reps;
    }
    qsort(samples, (size_t)rounds, sizeof *samples, compare);
    size_t p95 = ((size_t)rounds * 95 + 99) / 100 - 1;
    if (p95 > (size_t)rounds - 1) p95 = (size_t)rounds - 1;
    t->median = samples[rounds / 2], t->p95 = samples[p95], t->iters = reps * (uint64_t)rounds;
    return 1;
}

typedef struct extra {
    const char *key;
    double value;
} extra;

typedef struct result {
    const char *name;
    timing t;
    extra extras[3];
    int extra_count;
} result;

static result results[16];
static int result_count, rounds = 9;
static const char *only;

static bool selected(const char *name) {
    return !only || strstr(name, only);
}

static result *run(const char *name, op_fn op, void *arg) {
    if (!selected(name)) return NULL;
    timing t;
    if (!measure(rounds, arg, op, &t)) {
        fprintf(stderr, "%s: the operation failed\n", name);
        exit(1);
    }
    result *r = &results[result_count++];
    r->name = name, r->t = t;
    return r;
}

static void report(result *r) {
    if (!r) return;
    double ns = (double)(r->t.median ? r->t.median : 1);
    printf("%-40s%9.3f us%9.3f us%7.1f%%", r->name, (double)r->t.median / 1000, (double)r->t.p95 / 1000, 100.0 * (double)(r->t.p95 - r->t.median) / ns);
    for (int i = 0; i < r->extra_count; i++) printf("  %s=%.2f", r->extras[i].key, r->extras[i].value);
    printf("\n");
    fflush(stdout);
}

#define EXTRA(r, k, v) ((r) ? (void)((r)->extras[(r)->extra_count++] = (extra){(k), (v)}) : (void)0)

static int write_json(const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
#if defined(__x86_64__) || defined(_M_X64)
    const char *arch = "x86_64";
#elif defined(__aarch64__)
    const char *arch = "aarch64";
#else
    const char *arch = "other";
#endif
#ifdef _WIN32
    const char *os = "windows";
#elif defined(__ANDROID__)
    const char *os = "android";
#else
    const char *os = "linux";
#endif
    fprintf(f, "{\"schema\": \"fluxion-bench-v1\", \"lib\": \"platform\", \"machine\": {\"cpu\": \"native\", \"arch\": \"%s\", \"os\": \"%s\", \"backend\": \"%s\"}, \"optimize\": \"ReleaseFast\", \"rounds\": %d,\n \"results\": [\n",
            arch, os, fx_platform_backend_name(fx_platform_backend_of(ctx)), rounds);
    for (int i = 0; i < result_count; i++) {
        result *r = &results[i];
        double ns = (double)(r->t.median ? r->t.median : 1);
        fprintf(f, "  {\"lib\": \"platform\", \"case\": \"%s\", \"better\": \"lower\", \"ns_median\": %llu, \"ns_p95\": %llu, \"bytes\": 0, \"iters\": %llu, \"extra\": {\"spread_pct\": %.3f",
                r->name, (unsigned long long)r->t.median, (unsigned long long)r->t.p95, (unsigned long long)r->t.iters, 100.0 * (double)(r->t.p95 - r->t.median) / ns);
        for (int k = 0; k < r->extra_count; k++) fprintf(f, ", \"%s\": %.3f", r->extras[k].key, r->extras[k].value);
        fprintf(f, "}}%s\n", i + 1 < result_count ? "," : "");
    }
    fprintf(f, " ]}\n");
    fclose(f);
    printf("wrote %s\n", path);
    return 1;
}

int main(int argc, char **argv) {
    const char *out_path = NULL;
    for (int i = 1; i < argc; i++) {
        const char *value = i + 1 < argc ? argv[i + 1] : "";
        if (!strcmp(argv[i], "--out")) out_path = value, i++;
        else if (!strcmp(argv[i], "--only")) only = value, i++;
        else if (!strcmp(argv[i], "--rounds")) rounds = atoi(value), i++;
        else if (!strcmp(argv[i], "--quick")) rounds = 5;
        else return fprintf(stderr, "unknown argument: %s\n", argv[i]), 1;
    }
    rounds = rounds < 1 ? 1 : rounds > 64 ? 64 : rounds;

    fx_platform_error err;
    if (!(ctx = fx_platform_create(FX_PLATFORM_BACKEND_AUTO, &err))) return printf("no windowing system here (%s): nothing to time\n", fx_platform_error_name(err)), 0;
    fx_platform_window_desc desc = fx_platform_window_desc_default();
    desc.title = "fluxion-platform-bench", desc.width = 640, desc.height = 360, desc.visible = false;
    if (fx_platform_window_create(ctx, &desc, &win)) return fprintf(stderr, "no window\n"), 1;
    for (int i = 0; i < 10; i++) drain();

    printf("backend: %s\n", fx_platform_backend_name(fx_platform_backend_of(ctx)));
    printf("%-40s%12s%12s%8s\n", "case", "median", "p95", "spread");
    result *r = run("platform-pump-idle-hidden-window", pump_idle, NULL);
    EXTRA(r, "pumps_per_s", r ? 1e9 / (double)(r->t.median ? r->t.median : 1) : 0), report(r);

    wakes same = {0};
    r = run("platform-post-then-wait-same-thread", same_thread_wake, &same);
    EXTRA(r, "latency_us", r ? (double)r->t.median / 1000 : 0), EXTRA(r, "woken_pct", woken_pct(&same)), report(r);

    if (selected("platform-post-from-thread-wake")) {
        static wakes cross;
        thread poster = spawn(&cross);
        r = run("platform-post-from-thread-wake", cross_thread_wake, &cross);
        atomic_store(&cross.stop, true);
        join(poster);
        EXTRA(r, "latency_us", (double)r->t.median / 1000), EXTRA(r, "woken_pct", woken_pct(&cross)), EXTRA(r, "timeout_ms", WAKE_TIMEOUT_MS), report(r);
    }

    static const char *const waits[] = {"platform-pumpwait-timeout-0ms", "platform-pumpwait-timeout-1ms", "platform-pumpwait-timeout-4ms"};
    static int32_t timeouts[] = {0, 1, 4};
    for (int i = 0; i < 3; i++) {
        r = run(waits[i], timed_wait, &timeouts[i]);
        EXTRA(r, "asked_us", timeouts[i] * 1000.0), EXTRA(r, "oversleep_us", r ? ((double)r->t.median - timeouts[i] * 1e6) / 1000 : 0), report(r);
    }

    resizing resize = {0};
    r = run("platform-resize-event-roundtrip", resize_roundtrip, &resize);
    EXTRA(r, "latency_us", r ? (double)r->t.median / 1000 : 0);
    EXTRA(r, "pumps_per_resize", resize.resizes ? (double)resize.pumps / (double)resize.resizes : 0), report(r);

    unsigned titles = 0;
    report(run("platform-window-set-title", set_title, &titles));
    r = run("platform-window-create-destroy-hidden", create_destroy, NULL);
    EXTRA(r, "windows_per_s", r ? 1e9 / (double)(r->t.median ? r->t.median : 1) : 0), report(r);
    r = run("platform-monitors-refresh", monitors_refresh, NULL);
    size_t monitors = 0;
    fx_platform_monitors(ctx, &monitors);
    EXTRA(r, "monitors", (double)monitors), report(r);
    report(run("platform-clipboard-has-text", clipboard_has_text, NULL));

    if (out_path && !write_json(out_path)) return fprintf(stderr, "%s could not be written\n", out_path), 1;
    fx_platform_destroy(ctx);
    return 0;
}
