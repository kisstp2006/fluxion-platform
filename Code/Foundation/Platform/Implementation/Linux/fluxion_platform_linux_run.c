/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* A program found on PATH, run with fork and execve and waited for: xdg-open
 * returns once what it opens has started, and one still going after a while
 * is left to a thread that reaps it. */
#include "fluxion_platform_linux_internal.h"

#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

#define RUN_TIMEOUT_MS 5000

extern char **environ;

bool linux_on_path(char out[512], const char *program) {
    const char *dirs = getenv("PATH");
    if (!dirs) dirs = "/usr/bin:/bin";
    for (const char *dir = dirs; *dir; dir += strcspn(dir, ":"), dir += *dir == ':') {
        size_t n = strcspn(dir, ":");
        if (!n) continue;
        int len = snprintf(out, 512, "%.*s/%s", (int)n, dir, program);
        if (len > 0 && len < 512 && !access(out, X_OK)) return true;
    }
    return false;
}

static void *reap(void *pid) {
    int status;
    waitpid((pid_t)(intptr_t)pid, &status, 0);
    return NULL;
}

/* xdg-open's exit codes: 2 a file not there, 3 a tool it could not find. */
static linux_outcome outcome(int status) {
    if (!WIFEXITED(status)) return RUN_REFUSED;
    switch (WEXITSTATUS(status)) {
    case 0: return RUN_DONE;
    case 2: return RUN_NOT_FOUND;
    case 3: case 127: return RUN_NO_HANDLER;
    default: return RUN_REFUSED;
    }
}

linux_outcome linux_run(const char *program, const char *const *argv) {
    char path[512];
    if (!linux_on_path(path, program)) return RUN_NO_HANDLER;
    pid_t pid = fork();
    if (pid < 0) return RUN_REFUSED;
    if (!pid) {
        execve(path, (char *const *)argv, environ);
        _exit(127);
    }
    int status = 0;
    for (int waited = 0; waited < RUN_TIMEOUT_MS; waited += 10) {
        pid_t ended = waitpid(pid, &status, WNOHANG);
        if (ended == pid) return outcome(status);
        if (ended < 0) return RUN_REFUSED;
        usleep(10000);
    }
    pthread_t reaper;
    if (!pthread_create(&reaper, NULL, reap, (void *)(intptr_t)pid)) pthread_detach(reaper);
    return RUN_DONE;
}

fx_platform_error linux_outcome_error(linux_outcome o) {
    static const fx_platform_error errors[] = {FX_PLATFORM_OK, FX_PLATFORM_NOT_FOUND, FX_PLATFORM_NO_HANDLER, FX_PLATFORM_REFUSED};
    return errors[o];
}
