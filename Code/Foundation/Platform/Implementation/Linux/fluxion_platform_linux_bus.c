/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The session bus, spoken to over its socket with no library: the address
 * from DBUS_SESSION_BUS_ADDRESS or $XDG_RUNTIME_DIR/bus, the EXTERNAL login
 * with the user's id, Hello for a name, then calls matched to their replies
 * by serial. Messages that come between are skipped by a call and kept by
 * next, which a dialog waits on for its Response signal. */
#include "fluxion_platform_linux_internal.h"

#include <poll.h>
#include <stddef.h>
#include <stdio.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

/* Long enough for the bus to start a portal or a file manager that was not running. */
#define PROBE_TIMEOUT_MS 1000
#define ASK_TIMEOUT_MS 5000

static int connect_session(void) {
    char decoded[256];
    size_t len = 0;
    bool abstract = false;
    const char *list = getenv("DBUS_SESSION_BUS_ADDRESS");
    if (list) {
        if (!dbus_parse_address(list, decoded, sizeof decoded, &len, &abstract)) return -1;
    } else {
        const char *runtime = getenv("XDG_RUNTIME_DIR");
        if (!runtime) return -1;
        int n = snprintf(decoded, sizeof decoded, "%s/bus", runtime);
        if (n < 0 || (size_t)n >= sizeof decoded) return -1;
        len = (size_t)n;
    }
    struct sockaddr_un where = {.sun_family = AF_UNIX};
    size_t offset = abstract;
    if (offset + len >= sizeof where.sun_path) return -1;
    memcpy(where.sun_path + offset, decoded, len);
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    if (connect(fd, (struct sockaddr *)&where, (socklen_t)(offsetof(struct sockaddr_un, sun_path) + offset + len + !abstract))) {
        close(fd);
        return -1;
    }
    return fd;
}

static bool send_all(linux_bus *bus, const char *bytes, size_t len) {
    for (size_t sent = 0; sent < len;) {
        ssize_t n = send(bus->fd, bytes + sent, len - sent, MSG_NOSIGNAL);
        if (n <= 0) return false;
        sent += (size_t)n;
    }
    return true;
}

bool linux_bus_send(linux_bus *bus, dbus_writer *w) {
    size_t len;
    const char *message = dbus_finish(w, &len);
    return message && send_all(bus, message, len);
}

static bus_failure wait_readable(linux_bus *bus, int cancel, int timeout_ms) {
    struct pollfd fds[2] = {{bus->fd, POLLIN, 0}, {cancel, POLLIN, 0}};
    for (;;) {
        int ready = poll(fds, cancel >= 0 ? 2 : 1, timeout_ms);
        if (!ready) return BUS_TIMED_OUT;
        if (ready < 0) continue;
        return cancel >= 0 && fds[1].revents ? BUS_CANCELLED : BUS_OK;
    }
}

uint32_t linux_bus_serial(linux_bus *bus) {
    if (!++bus->serial) bus->serial = 1;
    return bus->serial;
}

bus_failure linux_bus_next(linux_bus *bus, int cancel, int timeout_ms, dbus_header *out) {
    if (bus->handed_out) {
        memmove(bus->buffer.items, bus->buffer.items + bus->handed_out, bus->buffer.len - bus->handed_out);
        bus->buffer.len -= bus->handed_out, bus->handed_out = 0;
    }
    for (;;) {
        ptrdiff_t len = dbus_message_length(bus->buffer.items, bus->buffer.len);
        if (len < 0) return BUS_FAILED;
        if (len && bus->buffer.len >= (size_t)len) {
            bus->handed_out = (size_t)len;
            return dbus_parse(bus->buffer.items, (size_t)len, out) ? BUS_OK : BUS_FAILED;
        }
        bus_failure f = wait_readable(bus, cancel, timeout_ms);
        if (f) return f;
        if (!fx__bytes_reserve(&bus->buffer, 16 * 1024)) return BUS_FAILED;
        ssize_t got = recv(bus->fd, bus->buffer.items + bus->buffer.len, bus->buffer.cap - bus->buffer.len - 1, 0);
        if (got <= 0) return BUS_CLOSED;
        bus->buffer.len += (size_t)got;
    }
}

bus_failure linux_bus_call(linux_bus *bus, dbus_writer *w, int cancel, int timeout_ms, dbus_header *reply) {
    size_t len;
    const char *message = dbus_finish(w, &len);
    if (!message) return BUS_FAILED;
    uint32_t serial = (uint32_t)(unsigned char)message[8] | (uint32_t)(unsigned char)message[9] << 8 | (uint32_t)(unsigned char)message[10] << 16 |
                      (uint32_t)(unsigned char)message[11] << 24;
    if (!send_all(bus, message, len)) return BUS_CLOSED;
    for (;;) {
        bus_failure f = linux_bus_next(bus, cancel, timeout_ms, reply);
        if (f) return f;
        if ((reply->kind == DBUS_METHOD_RETURN || reply->kind == DBUS_ERROR) && reply->reply_serial == serial) return BUS_OK;
    }
}

static bool login(linux_bus *bus) {
    char line[64];
    size_t n = dbus_auth_line(line, sizeof line, (uint32_t)getuid());
    if (!send_all(bus, "", 1) || !send_all(bus, line, n)) return false;
    char answer[256];
    size_t len = 0;
    while (len < sizeof answer) {
        if (wait_readable(bus, -1, PROBE_TIMEOUT_MS) || recv(bus->fd, answer + len, 1, 0) != 1) return false;
        if (++len >= 2 && answer[len - 2] == '\r' && answer[len - 1] == '\n') break;
    }
    return len >= 3 && !memcmp(answer, "OK ", 3) && send_all(bus, "BEGIN\r\n", 7);
}

/* A method of the bus itself. */
static void bus_method(linux_bus *bus, dbus_writer *w, const char *member, const char *signature) {
    dbus_call call = {.destination = PORTAL_BUS, .path = PORTAL_BUS_PATH, .interface = PORTAL_BUS, .member = member, .signature = signature};
    dbus_begin(w, linux_bus_serial(bus), &call);
}

static bool hello(linux_bus *bus) {
    dbus_writer w = {0};
    bus_method(bus, &w, "Hello", NULL);
    dbus_header reply;
    bool ok = !linux_bus_call(bus, &w, -1, PROBE_TIMEOUT_MS, &reply) && reply.kind == DBUS_METHOD_RETURN;
    dbus_string_view unique = ok ? dbus_read_string(&reply.body) : (dbus_string_view){0};
    ok = ok && !reply.body.bad && unique.len < sizeof bus->name;
    if (ok) memcpy(bus->name, unique.text, unique.len), bus->name[unique.len] = 0;
    dbus_writer_free(&w);
    return ok;
}

bool linux_bus_open(linux_bus *bus) {
    *bus = (linux_bus){.fd = connect_session()};
    if (bus->fd < 0) return false;
    if (login(bus) && hello(bus)) return true;
    linux_bus_close(bus);
    return false;
}

void linux_bus_close(linux_bus *bus) {
    if (bus->fd >= 0) close(bus->fd);
    free(bus->buffer.items);
    *bus = (linux_bus){.fd = -1};
}

/* Whether a portal is running, or would be started when asked. */
bool linux_bus_has_portal(linux_bus *bus) {
    dbus_writer w = {0};
    dbus_header reply;
    bus_method(bus, &w, "NameHasOwner", "s");
    dbus_string(&w, PORTAL_SERVICE);
    bool found = !linux_bus_call(bus, &w, -1, PROBE_TIMEOUT_MS, &reply) && reply.kind == DBUS_METHOD_RETURN && dbus_read_uint32(&reply.body);
    if (!found) {
        bus_method(bus, &w, "ListActivatableNames", NULL);
        if (!linux_bus_call(bus, &w, -1, PROBE_TIMEOUT_MS, &reply) && reply.kind == DBUS_METHOD_RETURN) {
            size_t end = dbus_read_array(&reply.body, "s");
            while (!found && reply.body.pos < end && !reply.body.bad) found = dbus_is(dbus_read_string(&reply.body), PORTAL_SERVICE);
        }
    }
    dbus_writer_free(&w);
    return found;
}

bool linux_bus_ask(void (*write)(dbus_writer *w, uint32_t serial, const char *what), const char *what) {
    linux_bus bus;
    if (!linux_bus_open(&bus)) return false;
    dbus_writer w = {0};
    write(&w, linux_bus_serial(&bus), what);
    dbus_header reply;
    bool taken = !linux_bus_call(&bus, &w, -1, ASK_TIMEOUT_MS, &reply) && reply.kind == DBUS_METHOD_RETURN;
    dbus_writer_free(&w);
    linux_bus_close(&bus);
    return taken;
}
