// SPDX-License-Identifier: MIT OR Apache-2.0
<*
 Fluxion Platform for C3: windows, input and the event loop through the C
 core (../fluxion_platform.h), on Win32, X11 or Wayland, Android or a
 browser's canvas; and, with no context, the system's folders, fonts, trash,
 shell and the person's culture. Link fluxion_platform_static and
 fluxion_dyn_static (`zig build native`) and, on Windows, user32, gdi32,
 imm32, shell32 and advapi32; or the shared fluxion_platform.

 ```c3
 import fluxion::platform;

 platform::Context ctx = platform::create()!;
 platform::Window win = ctx.create_window(&&platform::window_desc("hello"))!;
 while (!ctx.should_close(win))
 {
 	ctx.pump()!;
 	platform::Event e;
 	while (ctx.poll(&e)) if (e.kind == platform::EventKind.CLOSE) ctx.set_should_close(win, true);
 }
 ctx.destroy();
 ```

 Events are pulled: a pump talks to the system, and what it heard is read
 afterwards. A context is used from the thread that made it; post is the
 one call that may come from anywhere. Text is UTF-8.
*>
module fluxion::platform;

const uint ABI_VERSION = 2;
const CInt KEY_LAST = 348;
const CInt MOUSE_LAST = 7;
const usz MAX_GAMEPADS = 16;
const usz MAX_TAG = 64;

constset Error : inline CInt
{
	OK = 0,
	UNSUPPORTED = 1,
	NO_DISPLAY = 2,
	CONNECTION_FAILED = 3,
	WINDOW_CREATION_FAILED = 4,
	UNAVAILABLE = 5,
	OUT_OF_MEMORY = 6,
	NOT_FOUND = 7,
	NO_HANDLER = 8,
	REFUSED = 9,
	CANCELLED = 10,
	OTHER_DRIVE = 11,
}

excuse UNSUPPORTED, NO_DISPLAY, CONNECTION_FAILED, WINDOW_CREATION_FAILED, UNAVAILABLE, OUT_OF_MEMORY, NOT_FOUND, NO_HANDLER, REFUSED, CANCELLED, OTHER_DRIVE;

<* The fault for an error that is not OK. *>
fn fault error_fault(Error error)
{
	switch (error)
	{
		case Error.UNSUPPORTED: return UNSUPPORTED;
		case Error.NO_DISPLAY: return NO_DISPLAY;
		case Error.CONNECTION_FAILED: return CONNECTION_FAILED;
		case Error.WINDOW_CREATION_FAILED: return WINDOW_CREATION_FAILED;
		case Error.OUT_OF_MEMORY: return OUT_OF_MEMORY;
		case Error.NOT_FOUND: return NOT_FOUND;
		case Error.NO_HANDLER: return NO_HANDLER;
		case Error.REFUSED: return REFUSED;
		case Error.CANCELLED: return CANCELLED;
		case Error.OTHER_DRIVE: return OTHER_DRIVE;
		default: return UNAVAILABLE;
	}
}

fn void? check(Error error)
{
	if (error != Error.OK) return error_fault(error)~;
}

constset Backend : inline CInt
{
	WIN32 = 0,
	X11 = 1,
	WAYLAND = 2,
	ANDROID = 3,
	WEB = 4,
	NONE = 5,
	AUTO = -1,
}

<* A key, named by where it is on a US keyboard, at GLFW's numbers. *>
constset Key : inline CInt
{
	UNKNOWN = -1, SPACE = 32, APOSTROPHE = 39, COMMA = 44, MINUS = 45, PERIOD = 46, SLASH = 47,
	N0 = 48, N1 = 49, N2 = 50, N3 = 51, N4 = 52, N5 = 53, N6 = 54, N7 = 55, N8 = 56, N9 = 57,
	SEMICOLON = 59, EQUAL = 61,
	A = 65, B = 66, C = 67, D = 68, E = 69, F = 70, G = 71, H = 72, I = 73, J = 74, K = 75, L = 76, M = 77,
	N = 78, O = 79, P = 80, Q = 81, R = 82, S = 83, T = 84, U = 85, V = 86, W = 87, X = 88, Y = 89, Z = 90,
	LEFT_BRACKET = 91, BACKSLASH = 92, RIGHT_BRACKET = 93, GRAVE_ACCENT = 96, WORLD_1 = 161, WORLD_2 = 162,
	ESCAPE = 256, ENTER = 257, TAB = 258, BACKSPACE = 259, INSERT = 260, DELETE = 261, RIGHT = 262, LEFT = 263,
	DOWN = 264, UP = 265, PAGE_UP = 266, PAGE_DOWN = 267, HOME = 268, END = 269,
	CAPS_LOCK = 280, SCROLL_LOCK = 281, NUM_LOCK = 282, PRINT_SCREEN = 283, PAUSE = 284,
	F1 = 290, F2 = 291, F3 = 292, F4 = 293, F5 = 294, F6 = 295, F7 = 296, F8 = 297, F9 = 298, F10 = 299,
	F11 = 300, F12 = 301, F13 = 302, F14 = 303, F15 = 304, F16 = 305, F17 = 306, F18 = 307, F19 = 308, F20 = 309,
	F21 = 310, F22 = 311, F23 = 312, F24 = 313, F25 = 314,
	KP_0 = 320, KP_1 = 321, KP_2 = 322, KP_3 = 323, KP_4 = 324, KP_5 = 325, KP_6 = 326, KP_7 = 327, KP_8 = 328, KP_9 = 329,
	KP_DECIMAL = 330, KP_DIVIDE = 331, KP_MULTIPLY = 332, KP_SUBTRACT = 333, KP_ADD = 334, KP_ENTER = 335, KP_EQUAL = 336,
	LEFT_SHIFT = 340, LEFT_CONTROL = 341, LEFT_ALT = 342, LEFT_SUPER = 343,
	RIGHT_SHIFT = 344, RIGHT_CONTROL = 345, RIGHT_ALT = 346, RIGHT_SUPER = 347, MENU = 348,
}

constset MouseButton : inline CInt { LEFT = 0, RIGHT = 1, MIDDLE = 2, B4 = 3, B5 = 4, B6 = 5, B7 = 6, B8 = 7 }

constset Action : inline CInt { RELEASE = 0, PRESS = 1, REPEAT = 2 }

<* What was held down when it happened: a set of these bits. *>
constset Mod : inline uint { SHIFT = 1, CONTROL = 2, ALT = 4, SUPER = 8, CAPS_LOCK = 16, NUM_LOCK = 32, ALT_GRAPH = 64 }

constset EventKind : inline CInt
{
	NONE = 0, CLOSE = 1, REFRESH = 2, RESIZE = 3, FRAMEBUFFER_RESIZE = 4, MOVE = 5, SCALE = 6, FOCUS = 7, ICONIFY = 8,
	MAXIMIZE = 9, CURSOR_ENTER = 10, KEY = 11, CHAR = 12, MOUSE_BUTTON = 13, CURSOR = 14, SCROLL = 15, TOUCH = 16,
	DROP = 17, FILE_DIALOG = 18, SURFACE_LOST = 19, SURFACE_CREATED = 20, SAFE_AREA = 21, SUSPENDED = 22, RESUMED = 23,
	LOW_MEMORY = 24, PREEDIT = 25, TEXT_EDITED = 26, TEXT_DONE = 27, GAMEPAD_CONNECTED = 28, GAMEPAD_DISCONNECTED = 29,
}

constset TouchPhase : inline CInt { DOWN = 0, MOVE = 1, UP = 2, CANCEL = 3 }

<* A window is a number its context gave it: 0 is none. *>
alias Window = uint;
alias Dialog = uint;
typedef Context = void*;

<* The edges of a window a phone draws over: the notch, the gesture bar. *>
struct Insets { uint left, top, right, bottom; }

<* fx_platform_event: what kind says which part is filled. Paths are good until the next pump. *>
struct Event
{
	EventKind kind;
	Window window;
	union
	{
		struct size { uint width, height; }
		struct position { int x, y; }
		struct scale { float x, y; }
		struct state { bool value; }
		struct key { Key key; Key virtual_key; uint scancode; Action action; uint mods; }
		struct character { uint codepoint; uint mods; }
		struct button { MouseButton button; Action action; uint mods; double x, y; bool double_click, from_touch; }
		struct cursor { double x, y, dx, dy; bool from_touch; }
		struct touch { uint finger; TouchPhase phase; double x, y; float pressure; }
		struct scroll { double x, y; uint mods; }
		struct paths { ZString* paths; usz count; double x, y; Dialog dialog; }
		Insets insets;
		struct text_done { bool submitted; }
		struct gamepad { usz index; }
	}
}

// --- Windows ------------------------------------------------------------------

constset GlApi : inline CInt { OPENGL = 0, OPENGL_ES = 1 }
constset GlProfile : inline CInt { CORE = 0, COMPATIBILITY = 1, ANY = 2 }

<* gl_config(): OpenGL 3.3 core, RGBA8, 24-bit depth, 8-bit stencil, double-buffered. *>
struct GlConfig
{
	GlApi api;
	char major, minor;
	GlProfile profile;
	char red_bits, green_bits, blue_bits, alpha_bits, depth_bits, stencil_bits;
	char samples;
	bool srgb, double_buffer, debug, forward_compatible;
}

struct WindowDesc
{
	ZString title;
	uint width, height;
	bool resizable, decorated, visible, maximized;
	GlConfig* gl;
	Window share_gl_with;
}

<* RGBA8, rows top first, at most 256 a side. *>
struct Image
{
	char* pixels;
	uint width, height;
	uint hot_x, hot_y;
}

constset CursorMode : inline CInt { NORMAL = 0, HIDDEN = 1, CAPTURED = 2, DISABLED = 3, CONFINED_HIDDEN = 4 }

constset CursorShape : inline CInt
{
	ARROW = 0, IBEAM = 1, CROSSHAIR = 2, POINTING_HAND = 3, RESIZE_EW = 4, RESIZE_NS = 5, RESIZE_NWSE = 6,
	RESIZE_NESW = 7, RESIZE_ALL = 8, NOT_ALLOWED = 9, WAIT = 10, BUSY = 11, HELP = 12, DRAG = 13, CAN_DROP = 14,
	VSPLIT = 15, HSPLIT = 16,
}

struct VideoMode { uint width, height, bits, refresh_hz; }
struct Rect { int x, y; uint width, height; }

struct Monitor
{
	char[64] name;
	Rect bounds, work_area;
	uint physical_width_mm, physical_height_mm;
	float scale_x, scale_y;
	VideoMode current;
	bool primary;
}

constset FullscreenKind : inline CInt { WINDOWED = 0, BORDERLESS = 1, EXCLUSIVE = 2 }

struct Fullscreen
{
	FullscreenKind kind;
	usz monitor;
	VideoMode mode;
}

<* Where the picture of a window is seen that another program shows: in pixels, with the content scale there, 0 for 1. *>
struct Elsewhere
{
	uint width, height;
	float scale;
	bool focused;
}

alias GlProc = fn void();
alias VkGetInstanceProcAddr = fn GlProc(uptr instance, ZString name);

// --- Text, dialogs, input -------------------------------------------------------

struct Preedit
{
	char[256] text;
	usz len;
	int cursor_begin, cursor_end;
}

struct TextBox
{
	uint background, border;
	float border_width, corner_radius, padding_x, padding_y;
	uint text;
}

struct TextLook
{
	uint bar;
	TextBox field, button;
	uint hint_color;
	float font_size;
	ZString font;
}

struct TextField
{
	ZString text;
	usz selection_start, selection_end;
	bool password, multiline;
	usz max_length;
	ZString hint;
	TextLook* look;
}

struct EditedText
{
	char* text;
	usz len, selection_start, selection_end;
}

struct FileFilter
{
	ZString name;
	ZString* extensions;
	usz count;
}

struct DialogOptions
{
	Window window;
	ZString title;
	bool folder, multiple;
	FileFilter* filters;
	usz filter_count;
	ZString initial_folder;
}

struct ScrollLines
{
	float x, y;
	bool page;
}

constset GamepadButton : inline CInt
{
	A = 0, B = 1, X = 2, Y = 3, LEFT_BUMPER = 4, RIGHT_BUMPER = 5, BACK = 6, START = 7, GUIDE = 8,
	LEFT_THUMB = 9, RIGHT_THUMB = 10, DPAD_UP = 11, DPAD_RIGHT = 12, DPAD_DOWN = 13, DPAD_LEFT = 14,
}
const usz PAD_BUTTON_COUNT = 15;

constset GamepadAxis : inline CInt { LEFT_X = 0, LEFT_Y = 1, RIGHT_X = 2, RIGHT_Y = 3, LEFT_TRIGGER = 4, RIGHT_TRIGGER = 5 }
const usz PAD_AXIS_COUNT = 6;

constset Hat : inline char { UP = 1, RIGHT = 2, DOWN = 4, LEFT = 8 }

struct Gamepad
{
	bool connected, mapped;
	char[64] name;
	char[33] guid;
	char axis_count, button_count, hat_count;
	float[8] raw_axes;
	bool[32] raw_buttons;
	char[4] raw_hats;
	float[PAD_AXIS_COUNT] axes;
	bool[PAD_BUTTON_COUNT] buttons;
}

// --- The C ABI ----------------------------------------------------------------

extern fn uint abi_version() @cname("fx_platform_abi_version");
extern fn ZString error_name(Error error) @cname("fx_platform_error_name");
extern fn ZString backend_name(Backend backend) @cname("fx_platform_backend_name");
extern fn usz fx_platform_supported(Backend* out);
extern fn Context fx_platform_create(Backend which, Error* error);
extern fn void Context.destroy(self) @cname("fx_platform_destroy");
extern fn Backend Context.backend(self) @cname("fx_platform_backend_of");
extern fn ZString key_name(Key key) @cname("fx_platform_key_name");

extern fn Error fx_platform_pump(Context ctx);
extern fn Error fx_platform_pump_wait(Context ctx, int timeout_ms);
extern fn void Context.post(self) @cname("fx_platform_post");
extern fn bool Context.poll(self, Event* out) @cname("fx_platform_poll");

extern fn GlConfig gl_config() @cname("fx_platform_gl_config_default");
extern fn WindowDesc fx_platform_window_desc_default();
extern fn Error fx_platform_window_create(Context ctx, WindowDesc* desc, Window* out);
extern fn void Context.destroy_window(self, Window w) @cname("fx_platform_window_destroy");
extern fn bool Context.alive(self, Window w) @cname("fx_platform_window_alive");
extern fn usz Context.window_count(self) @cname("fx_platform_window_count");
extern fn bool Context.should_close(self, Window w) @cname("fx_platform_window_should_close");
extern fn void Context.set_should_close(self, Window w, bool value) @cname("fx_platform_window_set_should_close");
extern fn Error fx_platform_window_set_title(Context ctx, Window w, ZString title);
extern fn void Context.show(self, Window w) @cname("fx_platform_window_show");
extern fn void Context.hide(self, Window w) @cname("fx_platform_window_hide");
extern fn void fx_platform_window_size(Context ctx, Window w, uint* width, uint* height);
extern fn void fx_platform_window_framebuffer_size(Context ctx, Window w, uint* width, uint* height);
extern fn void fx_platform_window_content_scale(Context ctx, Window w, float* x, float* y);
extern fn void fx_platform_window_position(Context ctx, Window w, int* x, int* y);
extern fn Error fx_platform_window_set_position(Context ctx, Window w, int x, int y);
extern fn Error fx_platform_window_set_size(Context ctx, Window w, uint width, uint height);
extern fn Error fx_platform_window_iconify(Context ctx, Window w);
extern fn Error fx_platform_window_maximize(Context ctx, Window w);
extern fn Error fx_platform_window_restore(Context ctx, Window w);
extern fn Error fx_platform_window_focus(Context ctx, Window w);
extern fn Error fx_platform_window_request_attention(Context ctx, Window w);
extern fn bool Context.is_iconified(self, Window w) @cname("fx_platform_window_is_iconified");
extern fn bool Context.is_maximized(self, Window w) @cname("fx_platform_window_is_maximized");
extern fn bool Context.is_focused(self, Window w) @cname("fx_platform_window_is_focused");
extern fn Error fx_platform_window_set_size_limits(Context ctx, Window w, uint min_width, uint min_height, uint max_width, uint max_height);
extern fn Error fx_platform_window_set_opacity(Context ctx, Window w, float opacity);
extern fn Error fx_platform_window_set_decorated(Context ctx, Window w, bool on);
extern fn bool Context.decorated(self, Window w) @cname("fx_platform_window_decorated");
extern fn Error fx_platform_window_set_resizable(Context ctx, Window w, bool on);
extern fn bool Context.resizable(self, Window w) @cname("fx_platform_window_resizable");
extern fn Error fx_platform_window_set_topmost(Context ctx, Window w, bool on);
extern fn bool Context.topmost(self, Window w) @cname("fx_platform_window_topmost");
extern fn Insets Context.safe_area(self, Window w) @cname("fx_platform_window_safe_area");
extern fn uptr Context.native(self, Window w) @cname("fx_platform_window_native");
extern fn Error fx_platform_window_set_icon(Context ctx, Window w, Image* images, usz count);
extern fn bool Context.program_icon(self) @cname("fx_platform_program_icon");

extern fn Error fx_platform_window_set_cursor_mode(Context ctx, Window w, CursorMode mode);
extern fn CursorMode Context.cursor_mode(self, Window w) @cname("fx_platform_window_cursor_mode");
extern fn bool Context.set_raw_mouse_motion(self, Window w, bool on) @cname("fx_platform_window_set_raw_mouse_motion");
extern fn bool Context.raw_mouse_motion(self, Window w) @cname("fx_platform_window_raw_mouse_motion");
extern fn Error fx_platform_window_set_cursor_pos(Context ctx, Window w, double x, double y);
extern fn Error fx_platform_window_set_cursor_shape(Context ctx, Window w, CursorShape shape);
extern fn CursorShape Context.cursor_shape(self, Window w) @cname("fx_platform_window_cursor_shape");
extern fn Error fx_platform_window_set_cursor_image(Context ctx, Window w, Image* image);

extern fn Monitor* fx_platform_monitors(Context ctx, usz* count);
extern fn Error fx_platform_refresh_monitors(Context ctx);
extern fn VideoMode* fx_platform_monitor_modes(Context ctx, usz monitor, usz* count);
extern fn iptr Context.primary_monitor(self) @cname("fx_platform_primary_monitor");
extern fn iptr Context.monitor_at(self, int x, int y) @cname("fx_platform_monitor_at");
extern fn Error fx_platform_window_set_fullscreen(Context ctx, Window w, Fullscreen* wanted);
extern fn Fullscreen Context.fullscreen(self, Window w) @cname("fx_platform_window_fullscreen");
extern fn iptr Context.window_monitor(self, Window w) @cname("fx_platform_window_monitor");

extern fn Error fx_platform_window_show_elsewhere(Context ctx, Window w, Elsewhere* where);
extern fn bool Context.is_elsewhere(self, Window w, Elsewhere* where = null) @cname("fx_platform_window_is_elsewhere");
extern fn Error fx_platform_window_send(Context ctx, Window w, Event* e);

extern fn Error fx_platform_window_make_current(Context ctx, Window w);
extern fn void Context.clear_current(self) @cname("fx_platform_clear_current");
extern fn Error fx_platform_window_swap_buffers(Context ctx, Window w);
extern fn Error fx_platform_window_set_swap_interval(Context ctx, Window w, int interval);
extern fn GlProc Context.get_proc_address(self, Window w, ZString name) @cname("fx_platform_window_get_proc_address");
extern fn bool Context.gl_config_of(self, Window w, GlConfig* out) @cname("fx_platform_window_gl_config");
extern fn ZString* fx_platform_vulkan_extensions(Context ctx, usz* count);
extern fn Error fx_platform_window_create_vulkan_surface(Context ctx, Window w, uptr instance, VkGetInstanceProcAddr get_proc, void* allocator, ulong* surface);

extern fn Error fx_platform_window_set_text_input(Context ctx, Window w, bool on);
extern fn bool Context.text_input(self, Window w) @cname("fx_platform_window_text_input");
extern fn Error fx_platform_window_set_text_input_area(Context ctx, Window w, int x, int y, uint width, uint height);
extern fn Rect Context.text_input_area(self, Window w) @cname("fx_platform_window_text_input_area");
extern fn void Context.preedit(self, Preedit* out) @cname("fx_platform_preedit_get");
extern fn Error fx_platform_window_set_text_input_field(Context ctx, Window w, TextField* field);
extern fn EditedText Context.edited_text(self) @cname("fx_platform_edited_text_get");

extern fn Error fx_platform_set_clipboard_text(Context ctx, char* text, usz len);
extern fn Error fx_platform_clipboard_text(Context ctx, char** text, usz* len);
extern fn bool Context.has_clipboard_text(self) @cname("fx_platform_has_clipboard_text");

extern fn Error fx_platform_open_dialog(Context ctx, DialogOptions* options, Dialog* out);
extern fn Error fx_platform_chosen_file(Context ctx, usz index, char** data, usz* len);
extern fn Error fx_platform_dropped_file(Context ctx, usz index, char** data, usz* len);
extern fn void release(void* memory) @cname("fx_platform_free");

extern fn bool Context.key_down(self, Key key) @cname("fx_platform_key_down");
extern fn bool Context.mouse_down(self, MouseButton button) @cname("fx_platform_mouse_down");
extern fn void fx_platform_cursor_pos(Context ctx, double* x, double* y);
extern fn uint Context.mods(self) @cname("fx_platform_mods");
extern fn void Context.set_sticky_keys(self, bool on) @cname("fx_platform_set_sticky_keys");
extern fn ScrollLines Context.scroll_lines(self) @cname("fx_platform_scroll_lines_get");
extern fn uint Context.double_click_time(self) @cname("fx_platform_double_click_time");
extern fn uint Context.caret_blink_time(self) @cname("fx_platform_caret_blink_time");
extern fn Error fx_platform_set_keep_awake(Context ctx, bool on);
extern fn bool Context.keep_awake(self) @cname("fx_platform_keep_awake");

extern fn Gamepad* fx_platform_gamepads(Context ctx);
extern fn usz fx_platform_update_gamepad_mappings(Context ctx, char* text, usz len);
extern fn float axis_deadzone(float value, float dead) @cname("fx_platform_axis_deadzone");

// --- The C3 API ---------------------------------------------------------------

<* This build's backends in the order AUTO tries them. *>
fn Backend[] supported(Backend[4]* out) => (*out)[:fx_platform_supported(out)];

fn Context? create(Backend which = Backend.AUTO)
{
	Error error;
	Context ctx = fx_platform_create(which, &error);
	if (!ctx) return error_fault(error == Error.OK ? Error.OUT_OF_MEMORY : error)~;
	return ctx;
}

<* Takes what the system has said and returns: never waits. *>
fn void? Context.pump(self) => check(fx_platform_pump(self));
<* Sleeps until something comes or timeout_ms passes (-1: no limit), then pumps. *>
fn void? Context.pump_wait(self, int timeout_ms) => check(fx_platform_pump_wait(self, timeout_ms));

<* The defaults, with a title: 1280 x 720, resizable, decorated, visible. *>
fn WindowDesc window_desc(ZString title = "fluxion")
{
	WindowDesc desc = fx_platform_window_desc_default();
	desc.title = title;
	return desc;
}

fn Window? Context.create_window(self, WindowDesc* desc)
{
	Window w;
	check(fx_platform_window_create(self, desc, &w))!;
	return w;
}

fn void? Context.set_title(self, Window w, ZString title) => check(fx_platform_window_set_title(self, w, title));
fn uint[2] Context.size(self, Window w) { uint[2] s; fx_platform_window_size(self, w, &s[0], &s[1]); return s; }
fn uint[2] Context.framebuffer_size(self, Window w) { uint[2] s; fx_platform_window_framebuffer_size(self, w, &s[0], &s[1]); return s; }
fn float[2] Context.content_scale(self, Window w) { float[2] s; fx_platform_window_content_scale(self, w, &s[0], &s[1]); return s; }
fn int[2] Context.position(self, Window w) { int[2] p; fx_platform_window_position(self, w, &p[0], &p[1]); return p; }
fn void? Context.set_position(self, Window w, int x, int y) => check(fx_platform_window_set_position(self, w, x, y));
fn void? Context.set_size(self, Window w, uint width, uint height) => check(fx_platform_window_set_size(self, w, width, height));
fn void? Context.iconify(self, Window w) => check(fx_platform_window_iconify(self, w));
fn void? Context.maximize(self, Window w) => check(fx_platform_window_maximize(self, w));
fn void? Context.restore(self, Window w) => check(fx_platform_window_restore(self, w));
fn void? Context.focus(self, Window w) => check(fx_platform_window_focus(self, w));
fn void? Context.request_attention(self, Window w) => check(fx_platform_window_request_attention(self, w));
<* 0 is no limit. *>
fn void? Context.set_size_limits(self, Window w, uint min_width, uint min_height, uint max_width = 0, uint max_height = 0)
	=> check(fx_platform_window_set_size_limits(self, w, min_width, min_height, max_width, max_height));
fn void? Context.set_opacity(self, Window w, float opacity) => check(fx_platform_window_set_opacity(self, w, opacity));
fn void? Context.set_decorated(self, Window w, bool on) => check(fx_platform_window_set_decorated(self, w, on));
fn void? Context.set_resizable(self, Window w, bool on) => check(fx_platform_window_set_resizable(self, w, on));
fn void? Context.set_topmost(self, Window w, bool on) => check(fx_platform_window_set_topmost(self, w, on));
<* None: the program's own icon again. *>
fn void? Context.set_icon(self, Window w, Image[] images) => check(fx_platform_window_set_icon(self, w, images.ptr, images.len));

fn void? Context.set_cursor_mode(self, Window w, CursorMode mode) => check(fx_platform_window_set_cursor_mode(self, w, mode));
fn void? Context.set_cursor_pos(self, Window w, double x, double y) => check(fx_platform_window_set_cursor_pos(self, w, x, y));
fn void? Context.set_cursor_shape(self, Window w, CursorShape shape) => check(fx_platform_window_set_cursor_shape(self, w, shape));
<* null: back to the shape. *>
fn void? Context.set_cursor_image(self, Window w, Image* image) => check(fx_platform_window_set_cursor_image(self, w, image));

<* Asked once and kept until refreshed. *>
fn Monitor[] Context.monitors(self) { usz n; Monitor* m = fx_platform_monitors(self, &n); return m[:n]; }
fn void? Context.refresh_monitors(self) => check(fx_platform_refresh_monitors(self));
fn VideoMode[] Context.monitor_modes(self, usz monitor) { usz n; VideoMode* m = fx_platform_monitor_modes(self, monitor, &n); return m[:n]; }
fn void? Context.set_fullscreen(self, Window w, Fullscreen wanted) => check(fx_platform_window_set_fullscreen(self, w, &wanted));

<* Takes a window off the screen, for as long as another program shows it: it answers as one of that size and scale, and what the program asks of it
   is kept and not done. *>
fn void? Context.show_elsewhere(self, Window w, Elsewhere where) => check(fx_platform_window_show_elsewhere(self, w, &where));
<* It stands by itself again, as the program last asked. *>
fn void? Context.show_itself(self, Window w) => check(fx_platform_window_show_elsewhere(self, w, null));
<* What the person did to its picture elsewhere, to come with the next pump. *>
fn void? Context.send(self, Window w, Event* e) => check(fx_platform_window_send(self, w, e));

fn void? Context.make_current(self, Window w) => check(fx_platform_window_make_current(self, w));
fn void? Context.swap_buffers(self, Window w) => check(fx_platform_window_swap_buffers(self, w));
<* 0 at once, 1 at each refresh, -1 at the refresh unless late. *>
fn void? Context.set_swap_interval(self, Window w, int interval) => check(fx_platform_window_set_swap_interval(self, w, interval));
fn ZString[] Context.vulkan_extensions(self) { usz n; ZString* e = fx_platform_vulkan_extensions(self, &n); return e[:n]; }
<* A VkSurfaceKHR, from vkGetInstanceProcAddr. *>
fn ulong? Context.create_vulkan_surface(self, Window w, uptr instance, VkGetInstanceProcAddr get_proc, void* allocator = null)
{
	ulong surface;
	check(fx_platform_window_create_vulkan_surface(self, w, instance, get_proc, allocator, &surface))!;
	return surface;
}

fn void? Context.set_text_input(self, Window w, bool on) => check(fx_platform_window_set_text_input(self, w, on));
fn void? Context.set_text_input_area(self, Window w, int x, int y, uint width, uint height)
	=> check(fx_platform_window_set_text_input_area(self, w, x, y, width, height));
fn void? Context.set_text_input_field(self, Window w, TextField* field) => check(fx_platform_window_set_text_input_field(self, w, field));

fn void? Context.set_clipboard_text(self, String text) => check(fx_platform_set_clipboard_text(self, text.ptr, text.len));
<* Good until the next clipboard call; "" when it holds no text. *>
fn String? Context.clipboard_text(self)
{
	char* text;
	usz len;
	check(fx_platform_clipboard_text(self, &text, &len))!;
	return (String)text[:len];
}

<* Shows the system's dialog and returns at once; its answer is a FILE_DIALOG event naming it. *>
fn Dialog? Context.open_dialog(self, DialogOptions* options)
{
	Dialog d;
	check(fx_platform_open_dialog(self, options, &d))!;
	return d;
}

<* A file of the last answer, read whole; the caller frees it with platform::release. *>
fn char[]? Context.chosen_file(self, usz index)
{
	char* data;
	usz len;
	check(fx_platform_chosen_file(self, index, &data, &len))!;
	return data[:len];
}

<* A file of the last drop, read whole (the web gives names, not paths); freed with platform::release. *>
fn char[]? Context.dropped_file(self, usz index)
{
	char* data;
	usz len;
	check(fx_platform_dropped_file(self, index, &data, &len))!;
	return data[:len];
}

fn double[2] Context.cursor_pos(self) { double[2] p; fx_platform_cursor_pos(self, &p[0], &p[1]); return p; }
fn void? Context.set_keep_awake(self, bool on) => check(fx_platform_set_keep_awake(self, on));

<* All MAX_GAMEPADS slots, as of the last pump. *>
fn Gamepad[] Context.gamepads(self) => fx_platform_gamepads(self)[:MAX_GAMEPADS];
<* Lines of SDL's gamecontrollerdb.txt: how many were for this system and taken. *>
fn usz Context.update_gamepad_mappings(self, String text) => fx_platform_update_gamepad_mappings(self, text.ptr, text.len);

// --- The system's places ------------------------------------------------------

constset Folder : inline CInt { HOME = 0, DOCUMENTS = 1, CONFIG = 2, DATA = 3, CACHE = 4 }
constset Font : inline CInt { UI = 0, MONO = 1, EMOJI = 2, EMOJI_FLAGS = 3 }

extern fn Error fx_platform_folder_path(Folder which, char* out, usz cap, usz* len);
extern fn Error fx_platform_trash(ZString path);
extern fn Error fx_platform_open_path(ZString path);
extern fn Error fx_platform_show_in_folder(ZString path);
extern fn Error fx_platform_open_url(ZString url);
extern fn Error fx_platform_font_path(Font which, char* out, usz cap, usz* len, uint* index);

<* The folder, into out. *>
fn String? folder_path(Folder which, char[] out)
{
	usz len;
	check(fx_platform_folder_path(which, out.ptr, out.len, &len))!;
	return (String)out[:len];
}

<* A font's file, into out, and which face of it. *>
fn String? font_path(Font which, char[] out, uint* index = null)
{
	usz len;
	check(fx_platform_font_path(which, out.ptr, out.len, &len, index))!;
	return (String)out[:len];
}

fn void? trash(ZString path) => check(fx_platform_trash(path));
fn void? open_path(ZString path) => check(fx_platform_open_path(path));
fn void? show_in_folder(ZString path) => check(fx_platform_show_in_folder(path));
fn void? open_url(ZString url) => check(fx_platform_open_url(url));

// --- The person's culture -----------------------------------------------------

constset Width : inline CInt { WIDE = 0, ABBREVIATED = 1, NARROW = 2 }
constset NameContext : inline CInt { IN_FORMAT = 0, STANDALONE = 1 }
constset Style : inline CInt { FULL = 0, LONG = 1, MEDIUM = 2, SHORT = 3 }
constset TimeUnit : inline CInt { SECONDS = 0, MINUTES = 1, HOURS = 2, DAYS = 3, WEEKS = 4, MONTHS = 5, QUARTERS = 6, YEARS = 7 }
constset Plural : inline CInt { ZERO = 0, ONE = 1, TWO = 2, FEW = 3, MANY = 4, OTHER = 5 }

typedef Culture = void*;

extern fn usz fx_platform_user_locale(char* out);
extern fn int utc_offset(long unix_ms) @cname("fx_platform_utc_offset");
extern fn usz fx_platform_time_zone_name(char* out, usz cap);
extern fn Culture fx_platform_culture_open(ZString tag);
extern fn Culture fx_platform_culture_open_english();
extern fn void Culture.close(self) @cname("fx_platform_culture_close");
extern fn ZString Culture.tag(self) @cname("fx_platform_culture_tag");
extern fn bool Culture.from_system(self) @cname("fx_platform_culture_from_system");
extern fn ZString Culture.month(self, uint month, Width width = Width.WIDE, NameContext context = NameContext.IN_FORMAT) @cname("fx_platform_culture_month");
extern fn ZString Culture.weekday(self, uint day, Width width = Width.WIDE, NameContext context = NameContext.IN_FORMAT) @cname("fx_platform_culture_weekday");
extern fn ZString Culture.day_period(self, uint which) @cname("fx_platform_culture_day_period");
extern fn ZString Culture.era(self, uint which, Width width = Width.WIDE) @cname("fx_platform_culture_era");
extern fn ZString Culture.quarter(self, uint quarter, Width width = Width.WIDE) @cname("fx_platform_culture_quarter");
extern fn ZString Culture.date_pattern(self, Style style) @cname("fx_platform_culture_date_pattern");
extern fn ZString Culture.time_pattern(self, Style style) @cname("fx_platform_culture_time_pattern");
extern fn ZString Culture.date_time_pattern(self, Style date, Style time) @cname("fx_platform_culture_date_time_pattern");
extern fn uint Culture.first_weekday(self) @cname("fx_platform_culture_first_weekday");
extern fn uint Culture.minimal_days(self) @cname("fx_platform_culture_minimal_days");
extern fn bool Culture.twelve_hours(self) @cname("fx_platform_culture_twelve_hours");
extern fn usz fx_platform_culture_best_pattern(Culture c, ZString skeleton, char* out, usz cap);
extern fn usz fx_platform_culture_relative(Culture c, double value, TimeUnit unit, Width width, bool numeric, char* out, usz cap);
extern fn Plural Culture.plural(self, double n) @cname("fx_platform_culture_plural");
extern fn usz fx_platform_culture_amount(Culture c, double value, TimeUnit unit, Width width, char* out, usz cap);
extern fn usz fx_platform_culture_list(Culture c, ZString* items, usz count, Width width, char* out, usz cap);
extern fn usz fx_platform_culture_zone_name(Culture c, long unix_ms, bool long_name, char* out, usz cap);

<* The person's language and region as a BCP 47 tag, into out: "hu-HU". *>
fn String user_locale(char[MAX_TAG]* out) => (String)(*out)[:fx_platform_user_locale(out)];
<* The system's time zone as an IANA name, into out; empty where it does not say. *>
fn String time_zone_name(char[] out) => (String)out[:fx_platform_time_zone_name(out.ptr, out.len)];

<* The culture for a tag, or the person's own for "": the nearest the system knows, or English. *>
fn Culture? culture(ZString tag = "")
{
	Culture c = fx_platform_culture_open(tag);
	if (!c) return OUT_OF_MEMORY~;
	return c;
}

<* English as the United States writes it, whatever the system has. *>
fn Culture? english()
{
	Culture c = fx_platform_culture_open_english();
	if (!c) return OUT_OF_MEMORY~;
	return c;
}

fn String Culture.best_pattern(self, ZString skeleton, char[] out) => (String)out[:fx_platform_culture_best_pattern(self, skeleton, out.ptr, out.len)];
fn String Culture.relative(self, double value, TimeUnit unit, char[] out, Width width = Width.WIDE, bool numeric = false)
	=> (String)out[:fx_platform_culture_relative(self, value, unit, width, numeric, out.ptr, out.len)];
fn String Culture.amount(self, double value, TimeUnit unit, char[] out, Width width = Width.WIDE)
	=> (String)out[:fx_platform_culture_amount(self, value, unit, width, out.ptr, out.len)];
fn String Culture.list(self, ZString[] items, char[] out, Width width = Width.WIDE)
	=> (String)out[:fx_platform_culture_list(self, items.ptr, items.len, width, out.ptr, out.len)];
fn String Culture.zone_name(self, long unix_ms, char[] out, bool long_name = true)
	=> (String)out[:fx_platform_culture_zone_name(self, unix_ms, long_name, out.ptr, out.len)];
