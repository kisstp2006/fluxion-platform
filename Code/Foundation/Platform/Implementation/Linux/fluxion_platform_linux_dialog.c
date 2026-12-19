/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The open dialog on a Linux desktop, on a thread of its own: the desktop
 * portal's where the session has one, zenity's or kdialog's where it does
 * not. The request is copied before the thread starts; the thread writes
 * only the chosen paths and done, read once done is set, and ends by writing
 * to the backend's wake pipe. A cancel pipe ends what it waits on. */
#include "fluxion_platform_linux_internal.h"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

struct linux_dialog {
    fx__dialog_request request; /* its strings in copies, below */
    fx_platform_file_filter *filters;
    char *strings;
    char parent[96];
    linux_bus bus;
    bool has_bus, answered;
    linux_tool tool;
    char tool_path[512];
    int cancel[2], wake;
    pthread_t thread;
    atomic_bool done;
    char **chosen;
    size_t chosen_len;
};

static void close_request(linux_dialog *d, const char *request_path) {
    dbus_writer w = {0};
    dbus_call call = {.destination = PORTAL_SERVICE, .path = request_path, .interface = PORTAL_REQUEST, .member = "Close", .no_reply = true};
    dbus_begin(&w, linux_bus_serial(&d->bus), &call);
    linux_bus_send(&d->bus, &w);
    dbus_writer_free(&w);
}

static bus_failure listen_for(linux_dialog *d, const char *request_path) {
    char rule[512];
    if (!portal_match_rule(rule, sizeof rule, request_path)) return BUS_FAILED;
    dbus_writer w = {0};
    dbus_call call = {.destination = PORTAL_BUS, .path = PORTAL_BUS_PATH, .interface = PORTAL_BUS, .member = "AddMatch", .signature = "s"};
    dbus_begin(&w, linux_bus_serial(&d->bus), &call);
    dbus_string(&w, rule);
    dbus_header reply;
    bus_failure f = linux_bus_call(&d->bus, &w, d->cancel[0], -1, &reply);
    dbus_writer_free(&w);
    return f ? f : reply.kind == DBUS_METHOD_RETURN ? BUS_OK : BUS_FAILED;
}

static uint32_t chooser_version(linux_dialog *d) {
    dbus_writer w = {0};
    dbus_call call = {.destination = PORTAL_SERVICE, .path = PORTAL_PATH, .interface = PORTAL_PROPERTIES, .member = "Get", .signature = "ss"};
    dbus_begin(&w, linux_bus_serial(&d->bus), &call);
    dbus_string(&w, PORTAL_FILE_CHOOSER);
    dbus_string(&w, "version");
    dbus_header reply;
    uint32_t version = 0;
    if (!linux_bus_call(&d->bus, &w, d->cancel[0], -1, &reply) && reply.kind == DBUS_METHOD_RETURN && dbus_is(dbus_read_signature(&reply.body), "u"))
        version = dbus_read_uint32(&reply.body);
    dbus_writer_free(&w);
    return version;
}

static bus_failure ask_portal(linux_dialog *d) {
    char token[48], expected[256], handle[256];
    snprintf(token, sizeof token, "fluxion%d_%u", (int)getpid(), d->request.id);
    if (!portal_request_path(expected, sizeof expected, d->bus.name, token)) return BUS_FAILED;
    bus_failure f = listen_for(d, expected);
    if (f) return f;
    if (d->request.folder && chooser_version(d) < PORTAL_FOLDER_VERSION) return BUS_FAILED;
    dbus_writer w = {0};
    portal_write_open_file(&w, linux_bus_serial(&d->bus), &d->request, d->parent, token);
    dbus_header reply;
    f = linux_bus_call(&d->bus, &w, d->cancel[0], -1, &reply);
    dbus_writer_free(&w);
    if (f == BUS_CANCELLED) close_request(d, expected);
    if (f) return f;
    if (reply.kind != DBUS_METHOD_RETURN) return BUS_FAILED;
    dbus_string_view on = dbus_read_string(&reply.body);
    if (reply.body.bad || on.len >= sizeof handle) return BUS_FAILED;
    memcpy(handle, on.text, on.len), handle[on.len] = 0;
    /* An older portal answers on a path of its own choosing. */
    if (strcmp(handle, expected) && (f = listen_for(d, handle))) return f;
    d->answered = true;
    for (;;) {
        dbus_header message;
        if ((f = linux_bus_next(&d->bus, d->cancel[0], -1, &message))) {
            if (f == BUS_CANCELLED) close_request(d, handle);
            return f;
        }
        if (message.kind == DBUS_SIGNAL && dbus_is(message.member, "Response") && dbus_is(message.path, handle))
            return portal_read_response(&message.body, &d->chosen, &d->chosen_len) ? BUS_OK : BUS_FAILED;
    }
}

static void ask_tool(linux_dialog *d) {
    char **argv = portal_tool_args(d->tool, &d->request);
    int out[2];
    if (!argv || pipe2(out, O_CLOEXEC)) return free(argv);
    pid_t pid = fork();
    if (!pid) {
        dup2(out[1], 1);
        execve(d->tool_path, argv, environ);
        _exit(127);
    }
    free(argv);
    close(out[1]);
    if (pid < 0) return (void)close(out[0]);
    fx__bytes output = {0};
    bool cancelled = false;
    struct pollfd fds[2] = {{out[0], POLLIN, 0}, {d->cancel[0], POLLIN, 0}};
    for (int interrupted = 0; interrupted < 1000;) {
        if (poll(fds, 2, -1) < 0) {
            interrupted++;
            continue;
        }
        if (fds[1].revents || !fx__bytes_reserve(&output, 4096)) {
            kill(pid, SIGTERM);
            cancelled = true;
            break;
        }
        ssize_t got = read(out[0], output.items + output.len, output.cap - output.len - 1);
        if (got <= 0) break;
        output.len += (size_t)got;
    }
    close(out[0]);
    int status = -1;
    for (int i = 0; i < 1000 && waitpid(pid, &status, 0) != pid; i++) {}
    if (!cancelled && !status && output.items) {
        while (output.len && output.items[output.len - 1] == '\n') output.len--;
        output.items[output.len] = 0;
        for (char *line = output.items; line < output.items + output.len;) {
            size_t n = strcspn(line, "\n");
            char **grown = n ? realloc(d->chosen, (d->chosen_len + 1) * sizeof *grown) : NULL;
            if (grown && (grown[d->chosen_len] = strndup(line, n))) d->chosen = grown, d->chosen_len++;
            else if (grown) d->chosen = grown;
            line += n + 1;
        }
    }
    free(output.items);
}

static void *run(void *arg) {
    linux_dialog *d = arg;
    bus_failure f = d->has_bus ? ask_portal(d) : BUS_FAILED;
    if (d->has_bus) linux_bus_close(&d->bus);
    if (f != BUS_CANCELLED && !d->chosen_len && !d->answered && d->tool) ask_tool(d);
    atomic_store_explicit(&d->done, true, memory_order_release);
    ssize_t ignored = write(d->wake, "", 1);
    (void)ignored;
    return NULL;
}

/* The request's strings, copied into one block the dialog owns. */
static bool copy_request(linux_dialog *d, const fx__dialog_request *r) {
    size_t size = (r->title ? strlen(r->title) + 1 : 0) + (r->initial_folder ? strlen(r->initial_folder) + 1 : 0), slots = 0;
    for (size_t i = 0; i < r->filter_count; i++) {
        size += strlen(r->filters[i].name) + 1, slots += r->filters[i].count;
        for (size_t j = 0; j < r->filters[i].count; j++) size += strlen(r->filters[i].extensions[j]) + 1;
    }
    d->filters = calloc(r->filter_count + 1, sizeof *d->filters);
    const char **extensions = calloc(slots + 1, sizeof *extensions);
    d->strings = malloc(size + 1);
    if (!d->filters || !extensions || !d->strings) return free(extensions), false;
    d->request = *r, d->request.owner = NULL, d->request.filters = d->filters;
    char *at = d->strings;
#define COPY(dst, src) (dst = memcpy(at, src, strlen(src) + 1), at += strlen(src) + 1)
    if (r->title) COPY(d->request.title, r->title);
    if (r->initial_folder) COPY(d->request.initial_folder, r->initial_folder);
    for (size_t i = 0, k = 0; i < r->filter_count; i++) {
        COPY(d->filters[i].name, r->filters[i].name);
        d->filters[i].extensions = extensions + k, d->filters[i].count = r->filters[i].count;
        for (size_t j = 0; j < r->filters[i].count; j++) COPY(extensions[k++], r->filters[i].extensions[j]);
    }
#undef COPY
    if (!r->filter_count) free(extensions);
    return true;
}

static void destroy(linux_dialog *d);

static fx_platform_error start(const fx__dialog_request *request, const char *parent, int wake, linux_dialog **out) {
    linux_dialog *d = calloc(1, sizeof *d);
    if (!d) return FX_PLATFORM_OUT_OF_MEMORY;
    d->cancel[0] = d->cancel[1] = -1, d->wake = wake, d->bus.fd = -1;
    snprintf(d->parent, sizeof d->parent, "%s", parent);
    if (!copy_request(d, request)) return destroy(d), FX_PLATFORM_OUT_OF_MEMORY;
    const char *desktop = getenv("XDG_CURRENT_DESKTOP");
    bool kde = desktop && strstr(desktop, "KDE");
    linux_tool order[2] = {kde ? TOOL_KDIALOG : TOOL_ZENITY, kde ? TOOL_ZENITY : TOOL_KDIALOG};
    for (int i = 0; i < 2 && !d->tool; i++)
        if (linux_on_path(d->tool_path, order[i] == TOOL_ZENITY ? "zenity" : "kdialog")) d->tool = order[i];
    if (linux_bus_open(&d->bus)) {
        d->has_bus = linux_bus_has_portal(&d->bus);
        if (!d->has_bus) linux_bus_close(&d->bus);
    }
    if ((!d->has_bus && !d->tool) || pipe2(d->cancel, O_CLOEXEC) || pthread_create(&d->thread, NULL, run, d)) {
        if (d->has_bus) linux_bus_close(&d->bus);
        d->thread = 0;
        return destroy(d), FX_PLATFORM_UNAVAILABLE;
    }
    *out = d;
    return FX_PLATFORM_OK;
}

static void cancel(linux_dialog *d) {
    ssize_t ignored = write(d->cancel[1], "", 1);
    (void)ignored;
}

static void destroy(linux_dialog *d) {
    if (d->thread) pthread_join(d->thread, NULL);
    for (size_t i = 0; i < d->chosen_len; i++) free(d->chosen[i]);
    free(d->chosen);
    if (d->cancel[0] >= 0) close(d->cancel[0]), close(d->cancel[1]);
    if (d->filters && d->request.filter_count) free((void *)d->filters[0].extensions);
    free(d->filters), free(d->strings), free(d);
}

fx_platform_error linux_dialog_show(linux_dialog **slot, const fx__dialog_request *request, const char *parent, int wake) {
    return *slot ? FX_PLATFORM_UNAVAILABLE : start(request, parent, wake, slot);
}

void linux_dialog_window_gone(linux_dialog *d, fx_platform_window window) {
    if (d && d->request.window == window) cancel(d);
}

void linux_dialog_end(linux_dialog **slot) {
    if (*slot) cancel(*slot), destroy(*slot), *slot = NULL;
}

void linux_dialog_pump(fx_platform_context *ctx, linux_dialog **slot) {
    linux_dialog *d = *slot;
    if (!d || !atomic_load_explicit(&d->done, memory_order_acquire)) return;
    *slot = NULL;
    fx_platform_event e = {.kind = FX_PLATFORM_EVENT_FILE_DIALOG, .window = d->request.window};
    e.paths.dialog = d->request.id;
    const char **paths = d->chosen_len ? fx__arena_alloc(ctx, d->chosen_len * sizeof *paths) : NULL;
    for (size_t i = 0; paths && i < d->chosen_len; i++)
        if ((paths[i] = fx__arena_strdup(ctx, d->chosen[i], strlen(d->chosen[i])))) e.paths.count++;
    e.paths.paths = paths;
    fx__push(ctx, &e);
    destroy(d);
}

fx_platform_error linux_read_file(const char *path, fx__bytes *out) {
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return FX_PLATFORM_UNAVAILABLE;
    for (;;) {
        if (!fx__bytes_reserve(out, 64 * 1024)) return close(fd), FX_PLATFORM_OUT_OF_MEMORY;
        ssize_t got = read(fd, out->items + out->len, out->cap - out->len - 1);
        if (got < 0) return close(fd), FX_PLATFORM_UNAVAILABLE;
        if (!got) return close(fd), FX_PLATFORM_OK;
        out->len += (size_t)got;
    }
}

fx_platform_error linux_chosen_file(void *impl, size_t index, const char *path, fx__bytes *out) {
    (void)impl, (void)index;
    return linux_read_file(path, out);
}
