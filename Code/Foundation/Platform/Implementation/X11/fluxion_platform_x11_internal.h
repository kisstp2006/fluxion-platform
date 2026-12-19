/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* What the files of the X11 backend share. Xlib, Xrandr, Xcursor and GLX are
 * opened when it starts, never linked: their types and calls are declared
 * here as the libraries lay them out. The files:
 *   fluxion_platform_x11.c            opening, the pump, waking it, the table
 *   fluxion_platform_x11_events.c     what an event from the server becomes
 *   fluxion_platform_x11_window.c     windows: title, size, place, state, frame
 *   fluxion_platform_x11_cursor.c     the pointer, grabs, cursor images and icons
 *   fluxion_platform_x11_monitor.c    RandR's monitors and modes, and fullscreen
 *   fluxion_platform_x11_text.c       the input method: what a key types
 *   fluxion_platform_x11_clipboard.c  the CLIPBOARD selection, both ways
 *   fluxion_platform_x11_drop.c       files dropped, by XDND
 *   fluxion_platform_x11_glx.c        OpenGL through GLX, and a Vulkan surface */
#ifndef FLUXION_PLATFORM_X11_INTERNAL_H
#define FLUXION_PLATFORM_X11_INTERNAL_H

#include "../Linux/fluxion_platform_linux_internal.h"

/* --- Xlib's types ------------------------------------------------------------ */

typedef unsigned long XID, Atom, Time, KeySym, VisualID;
typedef XID Window, Colormap, Cursor, Pixmap;
typedef int Bool, Status;
typedef struct _XDisplay Display;
typedef struct _XIM *XIM;
typedef struct _XIC *XIC;
typedef int (*XErrorHandler)(Display *, void *);

#define X_EVENT_HEAD                                                                                                                       \
    int type;                                                                                                                              \
    unsigned long serial;                                                                                                                  \
    Bool send_event;                                                                                                                       \
    Display *display

typedef struct { X_EVENT_HEAD; Window window; } XAnyEvent;
/* Keys, buttons and motion: one layout, the last word each's own. */
typedef struct {
    X_EVENT_HEAD;
    Window window, root, subwindow;
    Time time;
    int x, y, x_root, y_root;
    unsigned state, detail; /* keycode, button or is_hint */
    Bool same_screen;
} XInputEvent;
typedef struct { X_EVENT_HEAD; Window window; int mode, detail; } XFocusChangeEvent;
typedef struct { X_EVENT_HEAD; Window window; int x, y, width, height, count; } XExposeEvent;
typedef struct { X_EVENT_HEAD; Window event, window; int x, y, width, height, border_width; Window above; Bool override_redirect; } XConfigureEvent;
typedef struct { X_EVENT_HEAD; Window window; Atom message_type; int format; union { char b[20]; short s[10]; long l[5]; } data; } XClientMessageEvent;
typedef struct { X_EVENT_HEAD; Window window; Atom atom; Time time; int state; } XPropertyEvent;
typedef struct { X_EVENT_HEAD; Window window; Atom selection; Time time; } XSelectionClearEvent;
typedef struct { X_EVENT_HEAD; Window owner, requestor; Atom selection, target, property; Time time; } XSelectionRequestEvent;
typedef struct { X_EVENT_HEAD; Window requestor; Atom selection, target, property; Time time; } XSelectionEvent;

typedef union XEvent {
    int type;
    XAnyEvent xany;
    XInputEvent xinput;
    XFocusChangeEvent xfocus;
    XExposeEvent xexpose;
    XConfigureEvent xconfigure;
    XClientMessageEvent xclient;
    XPropertyEvent xproperty;
    XSelectionClearEvent xselectionclear;
    XSelectionRequestEvent xselectionrequest;
    XSelectionEvent xselection;
    long pad[24];
} XEvent;

/* XKeyEvent is XInputEvent with keycode where detail is. */
typedef XInputEvent XKeyEvent;

typedef struct { unsigned long pixel; unsigned short red, green, blue; char flags, pad; } XColor;
typedef struct { short x, y; } XPoint;

typedef struct {
    long flags;
    int x, y, width, height, min_width, min_height, max_width, max_height, width_inc, height_inc;
    struct { int x, y; } min_aspect, max_aspect;
    int base_width, base_height, win_gravity;
} XSizeHints;

typedef struct {
    Pixmap background_pixmap;
    unsigned long background_pixel;
    Pixmap border_pixmap;
    unsigned long border_pixel;
    int bit_gravity, win_gravity, backing_store;
    unsigned long backing_planes, backing_pixel;
    Bool save_under;
    long event_mask, do_not_propagate_mask;
    Bool override_redirect;
    Colormap colormap;
    Cursor cursor;
} XSetWindowAttributes;

typedef struct {
    void *visual;
    VisualID visualid;
    int screen, depth, class;
    unsigned long red_mask, green_mask, blue_mask;
    int colormap_size, bits_per_rgb;
} XVisualInfo;

enum {
    KeyPress = 2, KeyRelease, ButtonPress, ButtonRelease, MotionNotify, EnterNotify, LeaveNotify, FocusIn, FocusOut,
    Expose = 12, ConfigureNotify = 22, PropertyNotify = 28, SelectionClear, SelectionRequest, SelectionNotify, ClientMessage = 33,
};
#define KeyPressMask (1L << 0)
#define KeyReleaseMask (1L << 1)
#define ButtonPressMask (1L << 2)
#define ButtonReleaseMask (1L << 3)
#define EnterWindowMask (1L << 4)
#define LeaveWindowMask (1L << 5)
#define PointerMotionMask (1L << 6)
#define ExposureMask (1L << 15)
#define StructureNotifyMask (1L << 17)
#define SubstructureNotifyMask (1L << 19)
#define SubstructureRedirectMask (1L << 20)
#define FocusChangeMask (1L << 21)
#define PropertyChangeMask (1L << 22)
#define ShiftMask (1u << 0)
#define LockMask (1u << 1)
#define ControlMask (1u << 2)
#define Mod1Mask (1u << 3) /* alt */
#define Mod2Mask (1u << 4) /* num lock */
#define Mod4Mask (1u << 6) /* super */
#define Mod5Mask (1u << 7) /* AltGr, in every xkeyboard-config layout */
#define PMinSize (1L << 4)
#define PMaxSize (1L << 5)
#define PPosition (1L << 2)
#define CWBorderPixel (1UL << 3)
#define CWEventMask (1UL << 11)
#define CWColormap (1UL << 13)
#define XA_ATOM ((Atom)4)
#define XA_STRING ((Atom)31)
enum { NotifyGrab = 1, NotifyUngrab = 2, NormalState = 1, IconicState = 3, PropModeReplace = 0, PropertyNewValue = 0, InputOutput = 1, InputOnly = 2 };
enum { GrabModeAsync = 1, GrabSuccess = 0, RevertToParent = 2, XLookupChars = 2, XLookupBoth = 4 };

/* Xlib: the calls this backend makes; the input method's may be missing. */
#define X11_XLIB(X, O)                                                                                                                     \
    X(Display *, XOpenDisplay, (const char *))                                                                                             \
    X(int, XCloseDisplay, (Display *))                                                                                                     \
    X(int, XDefaultScreen, (Display *))                                                                                                    \
    X(Window, XRootWindow, (Display *, int))                                                                                               \
    X(unsigned long, XBlackPixel, (Display *, int))                                                                                        \
    X(Window, XCreateSimpleWindow, (Display *, Window, int, int, unsigned, unsigned, unsigned, unsigned long, unsigned long))              \
    X(Window, XCreateWindow, (Display *, Window, int, int, unsigned, unsigned, unsigned, int, unsigned, void *, unsigned long, XSetWindowAttributes *)) \
    X(int, XDestroyWindow, (Display *, Window))                                                                                            \
    X(int, XMapWindow, (Display *, Window))                                                                                                \
    X(int, XUnmapWindow, (Display *, Window))                                                                                              \
    X(int, XSelectInput, (Display *, Window, long))                                                                                        \
    X(int, XPending, (Display *))                                                                                                          \
    X(int, XNextEvent, (Display *, XEvent *))                                                                                              \
    X(Atom, XInternAtom, (Display *, const char *, Bool))                                                                                  \
    X(Status, XSetWMProtocols, (Display *, Window, Atom *, int))                                                                           \
    X(int, XChangeProperty, (Display *, Window, Atom, Atom, int, int, const void *, int))                                                  \
    X(int, XDeleteProperty, (Display *, Window, Atom))                                                                                     \
    X(int, XGetWindowProperty, (Display *, Window, Atom, long, long, Bool, Atom, Atom *, int *, unsigned long *, unsigned long *, unsigned char **)) \
    X(int, XStoreName, (Display *, Window, const char *))                                                                                  \
    X(void, XSetWMNormalHints, (Display *, Window, XSizeHints *))                                                                          \
    X(int, XFlush, (Display *))                                                                                                            \
    X(int, XSync, (Display *, Bool))                                                                                                       \
    X(int, XResetScreenSaver, (Display *))                                                                                                 \
    X(int, XConnectionNumber, (Display *))                                                                                                 \
    X(int, XLookupString, (XKeyEvent *, char *, int, KeySym *, void *))                                                                    \
    X(char *, XResourceManagerString, (Display *))                                                                                         \
    X(Status, XGetGeometry, (Display *, XID, Window *, int *, int *, unsigned *, unsigned *, unsigned *, unsigned *))                       \
    X(Status, XSendEvent, (Display *, Window, Bool, long, XEvent *))                                                                       \
    X(int, XMoveWindow, (Display *, Window, int, int))                                                                                     \
    X(int, XResizeWindow, (Display *, Window, unsigned, unsigned))                                                                         \
    X(int, XMoveResizeWindow, (Display *, Window, int, int, unsigned, unsigned))                                                           \
    X(Status, XIconifyWindow, (Display *, Window, int))                                                                                    \
    X(int, XRaiseWindow, (Display *, Window))                                                                                              \
    X(int, XSetInputFocus, (Display *, Window, int, Time))                                                                                 \
    X(int, XGetInputFocus, (Display *, Window *, int *))                                                                                   \
    X(Bool, XTranslateCoordinates, (Display *, Window, Window, int, int, int *, int *, Window *))                                          \
    X(int, XDefineCursor, (Display *, Window, Cursor))                                                                                     \
    X(int, XUndefineCursor, (Display *, Window))                                                                                           \
    X(int, XFreeCursor, (Display *, Cursor))                                                                                               \
    X(Cursor, XCreateFontCursor, (Display *, unsigned))                                                                                   \
    X(Cursor, XCreatePixmapCursor, (Display *, Pixmap, Pixmap, XColor *, XColor *, unsigned, unsigned))                                    \
    X(Pixmap, XCreateBitmapFromData, (Display *, XID, const char *, unsigned, unsigned))                                                   \
    X(int, XFreePixmap, (Display *, Pixmap))                                                                                               \
    X(int, XWarpPointer, (Display *, Window, Window, int, int, unsigned, unsigned, int, int))                                              \
    X(int, XGrabPointer, (Display *, Window, Bool, unsigned, int, int, Window, Cursor, Time))                                              \
    X(int, XUngrabPointer, (Display *, Time))                                                                                              \
    X(int, XFree, (void *))                                                                                                                \
    X(Colormap, XCreateColormap, (Display *, Window, void *, int))                                                                         \
    X(int, XFreeColormap, (Display *, Colormap))                                                                                           \
    X(int, XSetSelectionOwner, (Display *, Atom, Window, Time))                                                                            \
    X(Window, XGetSelectionOwner, (Display *, Atom))                                                                                       \
    X(int, XConvertSelection, (Display *, Atom, Atom, Atom, Window, Time))                                                                 \
    X(Bool, XCheckTypedWindowEvent, (Display *, Window, int, XEvent *))                                                                    \
    X(XErrorHandler, XSetErrorHandler, (XErrorHandler))                                                                                    \
    X(long, XMaxRequestSize, (Display *))                                                                                                  \
    X(long, XExtendedMaxRequestSize, (Display *))                                                                                          \
    O(XIM, XOpenIM, (Display *, void *, char *, char *))                                                                                   \
    O(Status, XCloseIM, (XIM))                                                                                                             \
    O(XIC, XCreateIC, (XIM, ...))                                                                                                          \
    O(void, XDestroyIC, (XIC))                                                                                                             \
    O(void, XSetICFocus, (XIC))                                                                                                            \
    O(void, XUnsetICFocus, (XIC))                                                                                                          \
    O(char *, XSetICValues, (XIC, ...))                                                                                                    \
    O(void *, XVaCreateNestedList, (int, ...))                                                                                             \
    O(int, Xutf8LookupString, (XIC, XKeyEvent *, char *, int, KeySym *, Status *))                                                         \
    O(Bool, XFilterEvent, (XEvent *, Window))                                                                                              \
    O(char *, XSetLocaleModifiers, (const char *))
FX_CALLS(x11_xlib, X11_XLIB);

/* --- Xrandr ------------------------------------------------------------------- */

typedef XID RROutput, RRCrtc, RRMode;
typedef struct {
    RRMode id;
    unsigned width, height;
    unsigned long dot_clock;
    unsigned h_sync_start, h_sync_end, h_total, h_skew, v_sync_start, v_sync_end, v_total;
    char *name;
    unsigned name_length;
    unsigned long mode_flags;
} XRRModeInfo;
typedef struct {
    Time timestamp, config_timestamp;
    int ncrtc;
    RRCrtc *crtcs;
    int noutput;
    RROutput *outputs;
    int nmode;
    XRRModeInfo *modes;
} XRRScreenResources;
typedef struct {
    Time timestamp;
    RRCrtc crtc;
    char *name;
    int name_len;
    unsigned long mm_width, mm_height;
    unsigned short connection, subpixel_order;
    int ncrtc;
    RRCrtc *crtcs;
    int nclone;
    RROutput *clones;
    int nmode, npreferred;
    RRMode *modes;
} XRROutputInfo;
typedef struct {
    Time timestamp;
    int x, y;
    unsigned width, height;
    RRMode mode;
    unsigned short rotation;
    int noutput;
    RROutput *outputs;
    unsigned short rotations;
    int npossible;
    RROutput *possible;
} XRRCrtcInfo;

#define X11_XRANDR(X, O)                                                                                                                   \
    X(Bool, XRRQueryExtension, (Display *, int *, int *))                                                                                  \
    X(XRRScreenResources *, XRRGetScreenResourcesCurrent, (Display *, Window))                                                             \
    X(void, XRRFreeScreenResources, (XRRScreenResources *))                                                                                \
    X(XRROutputInfo *, XRRGetOutputInfo, (Display *, XRRScreenResources *, RROutput))                                                      \
    X(void, XRRFreeOutputInfo, (XRROutputInfo *))                                                                                          \
    X(XRRCrtcInfo *, XRRGetCrtcInfo, (Display *, XRRScreenResources *, RRCrtc))                                                            \
    X(void, XRRFreeCrtcInfo, (XRRCrtcInfo *))                                                                                              \
    X(RROutput, XRRGetOutputPrimary, (Display *, Window))                                                                                  \
    X(int, XRRSetCrtcConfig, (Display *, XRRScreenResources *, RRCrtc, Time, int, int, RRMode, unsigned short, RROutput *, int))
FX_CALLS(x11_xrandr, X11_XRANDR);

/* --- Xcursor ------------------------------------------------------------------ */

typedef struct {
    uint32_t version, size, width, height, xhot, yhot, delay;
    uint32_t *pixels;
} XcursorImage;

#define X11_XCURSOR(X, O)                                                                                                                  \
    X(XcursorImage *, XcursorImageCreate, (int, int))                                                                                      \
    X(void, XcursorImageDestroy, (XcursorImage *))                                                                                         \
    X(Cursor, XcursorImageLoadCursor, (Display *, const XcursorImage *))
FX_CALLS(x11_xcursor, X11_XCURSOR);

/* --- GLX ---------------------------------------------------------------------- */

typedef struct __GLXFBConfigRec *GLXFBConfig;
typedef struct __GLXcontextRec *GLXContext;

#define X11_GLX(X, O)                                                                                                                      \
    X(Bool, glXQueryExtension, (Display *, int *, int *))                                                                                  \
    X(GLXFBConfig *, glXChooseFBConfig, (Display *, int, const int *, int *))                                                              \
    X(XVisualInfo *, glXGetVisualFromFBConfig, (Display *, GLXFBConfig))                                                                   \
    X(GLXContext, glXCreateNewContext, (Display *, GLXFBConfig, int, GLXContext, Bool))                                                    \
    X(void, glXDestroyContext, (Display *, GLXContext))                                                                                    \
    X(Bool, glXMakeCurrent, (Display *, XID, GLXContext))                                                                                  \
    X(void, glXSwapBuffers, (Display *, XID))                                                                                              \
    X(const char *, glXQueryExtensionsString, (Display *, int))                                                                            \
    X(fx_platform_gl_proc, glXGetProcAddressARB, (const char *))
FX_CALLS(x11_glx, X11_GLX);

typedef struct x11_gl {
    fx_dyn_handle lib; /* libGL, opened for the first window that wants it */
    x11_glx glx;
    GLXContext (*create_attribs)(Display *, GLXFBConfig, GLXContext, Bool, const int *);
    void (*swap_ext)(Display *, XID, int);
    int (*swap_mesa)(unsigned);
    int (*swap_sgi)(int);
    bool tried, probed, has_adaptive, has_srgb, has_es;
} x11_gl;

/* --- The backend -------------------------------------------------------------- */

typedef struct x11_window x11_window;

typedef struct x11_atoms {
    Atom wm_protocols, wm_delete_window, wm_state, net_wm_name, utf8_string, cardinal, net_wm_icon, net_workarea, net_wm_window_opacity;
    Atom net_wm_state, net_wm_state_hidden, net_wm_state_maximized_vert, net_wm_state_maximized_horz, net_wm_state_demands_attention;
    Atom net_wm_state_fullscreen, net_wm_state_above, motif_wm_hints;
    /* XDND. */
    Atom xdnd_aware, xdnd_enter, xdnd_position, xdnd_status, xdnd_leave, xdnd_drop, xdnd_finished, xdnd_selection, xdnd_type_list;
    Atom xdnd_action_copy, uri_list;
    /* The clipboard. */
    Atom clipboard, targets, multiple, atom_pair, incr, utf8_mime, clipboard_manager, save_targets, our_property;
} x11_atoms;

/* A drag over one of the windows, from where XdndEnter said to where it ends. */
typedef struct x11_drag {
    Window source, target;
    long version;
    bool has_files;
    double x, y;
} x11_drag;

typedef struct x11_impl {
    fx_platform_context *ctx;
    fx_dyn_handle lib, randr_lib, cursor_lib;
    x11_xlib x;
    x11_xrandr xr;
    x11_xcursor xc;
    bool has_randr, cursor_tried;
    Display *display;
    int screen;
    Window root;
    x11_atoms atom;
    float scale;
    bool keep_awake;
    uint32_t pumps_awake, double_click_ms;
    fx__clicks clicks;
    x11_window **windows;
    size_t window_len, window_cap;
    int wake[2];
    XIM im;
    linux_gamepads *pads;
    x11_gl gl;
    linux_dialog *dialog;
    x11_drag drag;
    /* What this program put on the clipboard, while it owns it. */
    Window selection; /* 0 until the clipboard is first used */
    fx__bytes clipboard;
    bool owns_clipboard;
} x11_impl;

typedef struct x11_context {
    GLXContext handle;
    fx_platform_gl_config config;
} x11_context;

struct x11_window {
    Window window;
    fx_platform_window id;
    x11_impl *impl;
    uint32_t width, height;
    Colormap colormap;
    XIC ic;
    x11_context *context;
    fx__size_limits limits;
    bool resizable, iconified, maximized, focused, is_fullscreen;
    /* The pointer. */
    double last_x, last_y;
    bool has_position, held, regrab, warping;
    fx_platform_cursor_mode mode;
    Cursor shape, blank, image;
    int saved_x, saved_y;
    /* Fullscreen: where it was, and a CRTC's mode it changed. */
    int saved_win_x, saved_win_y;
    uint32_t saved_width, saved_height;
    RRCrtc changed_crtc;
    RRMode previous_mode;
    int previous_crtc_x, previous_crtc_y;
    unsigned short previous_rotation;
};

/* fluxion_platform_x11.c */
x11_window *x11_window_of(x11_impl *self, Window window);
/* Waits on the connection for at most until_ms on fx__now_ms's clock: false once that has passed. */
bool x11_wait_until(x11_impl *self, uint64_t until_ms);

/* fluxion_platform_x11_events.c */
void x11_translate(x11_impl *self, XEvent *ev);

/* fluxion_platform_x11_window.c */
void x11_set_normal_hints(x11_impl *self, x11_window *win);
void x11_send_state(x11_impl *self, Window window, long action, Atom first, Atom second);
/* A property of 32-bit items into into: how many there were, at most cap. */
size_t x11_read_longs(x11_impl *self, Window window, Atom property, Atom kind, long *into, size_t cap);
void x11_position(x11_impl *self, x11_window *win, int out[2]);

/* fluxion_platform_x11_cursor.c */
bool x11_hold(x11_impl *self, x11_window *win);
void x11_let_go(x11_impl *self, x11_window *win);
void x11_warp_to_centre(x11_impl *self, x11_window *win);
void x11_free_cursors(x11_impl *self, x11_window *win);

/* fluxion_platform_x11_monitor.c */
void x11_restore_crtc(x11_impl *self, x11_window *win);

/* fluxion_platform_x11_text.c */
void x11_open_im(x11_impl *self);
XIC x11_create_ic(x11_impl *self, Window window);
void x11_push_chars(x11_impl *self, x11_window *win, XKeyEvent *key, uint32_t mods);
/* What the key is on this layout, as XLookupString reads it without modifiers. */
uint32_t x11_base_keysym(x11_impl *self, const XKeyEvent *key);
/* Latin-1 as UTF-8 into out, which has room for twice len: its length. */
size_t x11_latin1_to_utf8(const char *text, size_t len, char *out);

/* fluxion_platform_x11_clipboard.c */
/* A property, whole, onto out and deleted: its type, 0 when it was not read. */
Atom x11_read_property(x11_impl *self, Window window, Atom property, fx__bytes *out);
void x11_selection_event(x11_impl *self, XEvent *ev);
/* The program ending: what it owns handed to a clipboard manager, and the window gone. */
void x11_clipboard_close(x11_impl *self);

/* fluxion_platform_x11_drop.c */
void x11_drag_message(x11_impl *self, x11_window *win, const XClientMessageEvent *message);
void x11_drop_arrived(x11_impl *self, x11_window *win, const XSelectionEvent *notice);

/* fluxion_platform_x11_glx.c */
fx_platform_error x11_choose_visual(x11_impl *self, const fx_platform_gl_config *config, GLXFBConfig *fb, XVisualInfo **visual);
fx_platform_error x11_create_context(x11_impl *self, x11_window *win, GLXFBConfig fb, const fx_platform_gl_config *config, x11_window *share);
void x11_destroy_context(x11_impl *self, x11_window *win);
void x11_gl_close(x11_gl *gl);

/* The table's calls, each in the file of its part. */
#define X11_CALLS(X)                                                                                                                       \
    X(fx_platform_error, open, fx_platform_context *ctx, void **out)                                                                       \
    X(void, close, void *impl)                                                                                                             \
    X(fx_platform_error, pump, void *impl)                                                                                                 \
    X(void, wait, void *impl, int32_t timeout_ms)                                                                                          \
    X(void, post, void *impl)                                                                                                              \
    X(fx_platform_error, set_keep_awake, void *impl, bool on)                                                                              \
    X(void, poll_gamepads, void *impl, fx_platform_gamepad pads[FX_PLATFORM_MAX_GAMEPADS])                                                 \
    X(fx_platform_error, show_dialog, void *impl, const fx__dialog_request *request)                                                       \
    X(uintptr_t, native_handle, void *impl, void *native)                                                                                  \
    X(fx_platform_error, create_window, void *impl, fx_platform_window id, const fx__window_desc *desc, void **out)                        \
    X(void, destroy_window, void *impl, void *native)                                                                                      \
    X(fx_platform_error, set_title, void *impl, void *native, const char *title)                                                           \
    X(void, set_visible, void *impl, void *native, bool visible)                                                                           \
    X(void, size, void *impl, void *native, uint32_t out[2])                                                                               \
    X(void, framebuffer_size, void *impl, void *native, uint32_t out[2])                                                                   \
    X(void, content_scale, void *impl, void *native, float out[2])                                                                         \
    X(void, position, void *impl, void *native, int32_t out[2])                                                                            \
    X(fx_platform_error, set_position, void *impl, void *native, int32_t x, int32_t y)                                                     \
    X(fx_platform_error, set_size, void *impl, void *native, uint32_t width, uint32_t height)                                              \
    X(fx_platform_error, set_state, void *impl, void *native, fx__window_state wanted)                                                      \
    X(bool, get_state, void *impl, void *native, fx__window_state which)                                                                   \
    X(fx_platform_error, set_size_limits, void *impl, void *native, fx__size_limits limits)                                                \
    X(fx_platform_error, set_opacity, void *impl, void *native, float opacity)                                                             \
    X(fx_platform_error, set_decorated, void *impl, void *native, bool on)                                                                 \
    X(fx_platform_error, set_resizable, void *impl, void *native, bool on)                                                                 \
    X(fx_platform_error, set_topmost, void *impl, void *native, bool on)                                                                   \
    X(fx_platform_error, set_cursor_mode, void *impl, void *native, fx_platform_cursor_mode mode)                                          \
    X(fx_platform_error, set_cursor_pos, void *impl, void *native, double x, double y)                                                     \
    X(fx_platform_error, set_cursor_shape, void *impl, void *native, fx_platform_cursor_shape shape)                                       \
    X(fx_platform_error, set_cursor_image, void *impl, void *native, const fx_platform_image *image)                                       \
    X(fx_platform_error, set_icon, void *impl, void *native, const fx_platform_image *images, size_t count)                                \
    X(fx_platform_error, monitors, void *impl, fx__monitor_list *out)                                                                      \
    X(fx_platform_error, monitor_modes, void *impl, const fx_platform_monitor *monitor, fx__mode_list *out)                                \
    X(ptrdiff_t, window_monitor, void *impl, void *native, const fx_platform_monitor *list, size_t count)                                  \
    X(fx_platform_error, set_fullscreen, void *impl, void *native, const fx_platform_fullscreen *wanted, const fx_platform_monitor *target) \
    X(fx_platform_error, make_current, void *impl, void *native)                                                                           \
    X(void, clear_current, void *impl)                                                                                                     \
    X(fx_platform_error, swap_buffers, void *impl, void *native)                                                                           \
    X(fx_platform_error, set_swap_interval, void *impl, void *native, int32_t interval)                                                    \
    X(fx_platform_gl_proc, get_proc_address, void *impl, void *native, const char *name)                                                   \
    X(bool, gl_config, void *impl, void *native, fx_platform_gl_config *out)                                                               \
    X(fx_platform_error, create_vulkan_surface, void *impl, void *native, uintptr_t instance, fx_platform_vk_get_instance_proc_addr get_proc, \
      const void *allocator, uint64_t *surface)                                                                                            \
    X(fx_platform_error, set_text_input, void *impl, void *native, bool on)                                                                \
    X(fx_platform_error, set_text_input_area, void *impl, void *native, int32_t x, int32_t y, uint32_t width, uint32_t height)             \
    X(fx_platform_error, set_clipboard_text, void *impl, const char *text, size_t len)                                                     \
    X(fx_platform_error, clipboard_text, void *impl, fx__bytes *out)                                                                       \
    X(bool, has_clipboard_text, void *impl)

#define X11_DECLARE(ret, name, ...) ret fx__x11_##name(__VA_ARGS__);
X11_CALLS(X11_DECLARE)
#undef X11_DECLARE

#endif
