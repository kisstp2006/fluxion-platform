# Fluxion Platform

Windows, input and the event loop, on whatever this machine has: a C core with
a C3 module and a C# layer over it.

Win32, X11 or Wayland (chosen when the program starts, not when it is built),
Android, and a browser's canvas. Events are pulled, not pushed: a pump talks to
the system, and the events it heard are read afterwards, at one point of the
frame. The shape is GLFW's - window hints, key tokens at GLFW's own numbers,
and "should close" as a flag the program owns rather than something the system
does to it.

## Use

```c
fx_platform_context *ctx = fx_platform_create(FX_PLATFORM_BACKEND_AUTO, NULL);
fx_platform_window_desc desc = fx_platform_window_desc_default();
desc.title = "hello";
fx_platform_window win;
fx_platform_window_create(ctx, &desc, &win);

while (!fx_platform_window_should_close(ctx, win)) {
    fx_platform_pump(ctx);
    fx_platform_event e;
    while (fx_platform_poll(ctx, &e)) switch (e.kind) {
        case FX_PLATFORM_EVENT_CLOSE: fx_platform_window_set_should_close(ctx, e.window, true); break;
        case FX_PLATFORM_EVENT_FRAMEBUFFER_RESIZE: resize(e.size.width, e.size.height); break;
        default: break;
    }
    draw();
}
fx_platform_destroy(ctx);
```

```csharp
using var ctx = Context.Create();
var win = ctx.CreateWindow(new WindowOptions { Title = "hello" });
while (!win.ShouldClose)
{
    ctx.Pump();
    while (ctx.Poll(out var e))
        if (e.Kind == EventKind.Close) win.ShouldClose = true;
    Draw();
}
```

A context is used from the thread that made it; `fx_platform_post` is the one
call that may be made from anywhere, and wakes a `fx_platform_pump_wait`. A
window is a number its context gave it: one destroyed is never named again, and
a call naming it does nothing. Text is UTF-8.

## Pieces

| | What it is |
| --- | --- |
| Context | `fx_platform_create`, `pump`, `pump_wait`, `post`, `poll`; the backend this run got (`fx_platform_backend_of`) and which ones this build has (`fx_platform_supported`). |
| Windows | Create and destroy, title, size and position, framebuffer size and content scale, iconify, maximize, focus, size limits, opacity, decorations, topmost, icons, a phone's safe area, the native handle. A window that another program shows, as an editor shows the game it plays: hidden, while it answers as one that stands there, and hears what is done to it there (`show_elsewhere`, `send`). |
| Input | Key, character, mouse, scroll, touch and drop events; what is held right now (`key_down`, `mouse_down`, `cursor_pos`), sticky keys, the cursor's mode, shape and image, raw mouse motion. |
| Monitors | Geometry, work area, scale and current mode; every mode only when asked (`fx_platform_monitor_modes`); fullscreen, borderless or with a mode of its own. |
| Gamepads | Up to 16, in the standard layout, with SDL-style mapping files (`update_gamepad_mappings`) and a deadzone. |
| OpenGL and Vulkan | A context asked for with the window (WGL, GLX, EGL, WebGL), made current, swapped; the instance extensions this session needs and a surface for a window. |
| Text | Text input on and off, the input method's preedit and where to put it, a phone's text field and its look (`set_text_input_field`). |
| Clipboard and dialogs | Text in and out; the system's file and folder dialog, answered as an event, and a chosen or dropped file read whole where there is no path (`chosen_file`, `dropped_file`). |
| Places | Home, documents, config, data and cache folders; the system's UI, monospace and emoji fonts as files; the trash; a path, a folder or an address opened; a file inside the program's own package (`bundle_open`, an APK's asset). |
| Culture | The person's language, region and time zone, and through the system's ICU how dates, times, amounts, lists and spans of time are written there. |

## Systems

| | |
| --- | --- |
| Windows | Win32: message pump, keyboard, mouse, DPI, monitors and mode switching, XInput, WGL, Vulkan, IMM32 text, clipboard, dialogs, drops, trash, ICU culture. Tested. |
| Linux | Wayland where there is a compositor, X11 where there is not, each loaded when the program starts (nothing linked): xdg-shell and xdg-decoration, xkbcommon and its compose, XIM, EGL / GLX, Vulkan, evdev controllers, the desktop portal's dialogs (over the library's own D-Bus), fontconfig. Tested (Ubuntu 24.04 under WSLg). |
| Android | `NativeActivity`: surface lost and given back (the EGL context kept, so GL objects survive), multi-touch, keys, the soft keyboard and a text bar, controllers, clipboard, dialogs through `FluxionActivity`, assets. Built with the NDK (aarch64, armv7); not yet run on a device. |
| Browser (`wasm32-wasi`) | A canvas through `Web/web.js`, below. |
| Anything else | `FX_PLATFORM_BACKEND_NONE`: compiles and runs, makes no windows, and every call says so. |

**A window is not visible until something draws into it**, on Wayland and on
Android both: a surface with no buffer is not mapped. On Wayland
`fx_platform_window_create` waits for the compositor's first configure before it
returns. A Wayland window's frame is the compositor's, asked for through
xdg-decoration.

## In a browser

Built for `wasm32-wasi`, a window is a canvas and the page's half is
`Code/Foundation/Platform/Implementation/Web/web.js`. A dependant takes it from
the build as `dep.namedLazyPath("fluxion-platform.js")` and installs it beside
its module:

```js
import { Platform } from "./fluxion-platform.js";
await new Platform({ canvas: document.querySelector("canvas") }).run("./game.wasm");
```

It answers the module's WASI calls too - files under `/user` kept in IndexedDB,
`/tmp`, fonts the page put in `/fonts` - so a program's file code is the same in
a page as on a disc. A module that exports `frame` is called once per animation
frame; one whose `main` is a loop is suspended in `pump` through JavaScript
Promise Integration. A dropped file has a name but no path: read it with
`fx_platform_dropped_file`.

For Android, `FluxionActivity.java` is named the same way
(`dep.namedLazyPath("FluxionActivity.java")`), and `zig build android-dex`
compiles it to `zig-out/android/classes.dex` (`-Dandroid-platform`,
`-Dandroid-build-tools` for the SDK this machine has).

## Speed

Against the Zig library this replaced, on Windows, best of five runs each
(`zig build bench`, a 6-core laptop):

| Case | Zig | C | |
| --- | --- | --- | --- |
| a pump with nothing to do | 2.95 µs | 0.05 µs | 55× |
| a post, then a wait, on one thread | 7.44 µs | 0.14 µs | 54× |
| a post from another thread waking a wait | 31.9 ms | 10.3 µs | the Zig one never woke it |
| a wait of 0 ms | 5.59 µs | 2.77 µs | half |
| a wait of 1 ms | 15.8 ms | 1.71 ms | 9× |
| a wait of 4 ms | 15.6 ms | 4.70 ms | 3× |
| the monitor list refreshed | 29.6 ms | 0.48 ms | 62× |
| is there text on the clipboard | 13.5 µs | 11.8 µs | 13% less |
| a resize, round trip | 377 µs | 373 µs | the system's time |
| a title set | 43.9 µs | 43.6 µs | the system's time |
| a hidden window made and destroyed | 3.41 ms | 3.40 ms | the system's time |

A wake from another thread is a message to a window of the context's own
thread; a short wait sleeps on a high-resolution timer rather than the 15.6 ms
system tick; the monitor list asks for each display's current mode and the rest
only when they are asked for; and the pump never asks XInput about an empty
slot - a thread of its own does, when a device arrives. The last three cases
are the system's own calls, and take what they take.

## Layout

| Folder | What is in it |
| --- | --- |
| `Code/Foundation/Platform/` | The C header (`fluxion_platform.h`), the C3 module (`C3/`) and the C# layer (`Managed/Fluxion.Platform/`). |
| `Code/Foundation/Platform/Implementation/` | The core every backend shares (windows, input, monitors, gamepads, text, dialogs, culture), and each system's part: `Win/`, `Linux/` (what X11 and Wayland share), `X11/`, `Wayland/`, `Android/`, `Web/`, `Posix/` (files, EGL, culture and the sandboxed systems' answers) and `NoImpl/`. |
| `UnitTests/FoundationTest/Platform/` | The C, C3 and C# tests. |
| `Tools/Bench/` | The benchmark. |

## Build

```bash
zig build test                    # the C API, with this machine's backend and with none
zig build native                  # fluxion_platform (shared) and fluxion_platform_static
zig build native -Dtarget=wasm32-wasi
zig build test-c3 -Dc3c=<c3c>     # the C3 module
zig build test-managed            # the C# layer (.NET 10)
zig build bench [-- --out platform.json]
```

Nothing a system may not have is linked: X11, Wayland, xkbcommon, EGL, GLX,
fontconfig and ICU are opened when the program starts, through
[fluxion-dyn](https://github.com/kisstp2006/fluxion-dyn), and a missing one is a
backend or a feature that says it is unavailable. Vulkan is the caller's own
loader, handed in as `vkGetInstanceProcAddr`; the portal's D-Bus is spoken by
the library itself.

The Zig API (`src/`) was replaced by this C core on 2026-12-07; a Zig program
uses the C header (`@cImport` or `addTranslateC`). Versions up to 0.2 are the
Zig library.

On an x86-64 computer it is built for processors with AVX2 and FMA (x86-64-v3),
whichever computer that is. `-Dcpu=` names another, `-Dcpu=native` its own; with
`-Dtarget=` alone it is the plainest of that kind.

## Licence

MIT OR Apache-2.0, at your option. See [LICENSE-MIT](LICENSE-MIT) and [LICENSE-APACHE](LICENSE-APACHE).
