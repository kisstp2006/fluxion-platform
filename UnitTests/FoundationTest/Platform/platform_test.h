/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* What the platform's C tests share: a context with one hidden window, and
 * the parts of the context a test looks inside. */
#ifndef FLUXION_PLATFORM_TEST_H
#define FLUXION_PLATFORM_TEST_H

#include "fluxion_platform_internal.h"
#include "fluxion_test.h"

#include <math.h>
#include <string.h>

/* An answer that is either done or refused by name. */
#define ALLOWED(call)                                     \
    do {                                                  \
        fx_platform_error allowed_err_ = (call);          \
        FX_CHECK(allowed_err_ == FX_PLATFORM_OK || allowed_err_ == FX_PLATFORM_UNAVAILABLE); \
    } while (0)

typedef struct fixture {
    fx_platform_context *ctx;
    fx_platform_window win;
} fixture;

/* The machine's own backend and a 400x300 window: false where there is no desktop. */
bool fixture_open(fixture *f, bool visible, const fx_platform_gl_config *gl);
void fixture_close(fixture *f);
/* Every event of one pump, after the pump. */
size_t pump_all(fx_platform_context *ctx, fx_platform_event *out, size_t cap);

void test_context(void);
void test_text(void);
void test_input(void);
void test_gamepads(void);
void test_dialogs(void);
void test_windows(void);
void test_cursor(void);
void test_elsewhere(void);
void test_monitors(void);
void test_gl(void);
void test_text_input(void);
void test_clipboard(void);
void test_backend(void);
void test_places(void);

/* fx_test_failures is each file's own: the other files say theirs to main. */
#define FILE_FAILURES(name) int name##_failures(void) { return fx_test_failures; }
int window_failures(void);
int backend_failures(void);
int places_failures(void);

#endif
