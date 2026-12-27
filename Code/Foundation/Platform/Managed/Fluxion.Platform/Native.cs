// SPDX-License-Identifier: MIT OR Apache-2.0
// The C ABI, one import a function, and the structs that hold strings as the
// C core lays them out. Strings go over as UTF-8 that lives for the one call.
// Plain DllImport: with runtime marshalling off every signature is blittable
// and bool is the C core's one byte.
using System.Runtime.InteropServices;
using System.Text;

namespace Fluxion.Platform;

/// <summary>UTF-8 copies of strings, freed together when the call is done.</summary>
internal unsafe ref struct Utf8Arena
{
    private List<nint>? owned;

    private T* Alloc<T>(int count) where T : unmanaged
    {
        var p = (T*)NativeMemory.Alloc((nuint)count, (nuint)sizeof(T));
        (owned ??= []).Add((nint)p);
        return p;
    }

    /// <summary>null for null; ended with a 0.</summary>
    public byte* Add(string? s) => s is null ? null : Add(s, out _);

    public byte* Add(string s, out int len)
    {
        len = Encoding.UTF8.GetByteCount(s);
        byte* p = Alloc<byte>(len + 1);
        Encoding.UTF8.GetBytes(s, new Span<byte>(p, len));
        p[len] = 0;
        return p;
    }

    public byte** AddAll(string[] all)
    {
        var p = (byte**)Alloc<nint>(all.Length);
        for (int i = 0; i < all.Length; i++) p[i] = Add(all[i]);
        return p;
    }

    public readonly void Dispose()
    {
        if (owned is null) return;
        foreach (var p in owned) NativeMemory.Free((void*)p);
    }
}

/// <summary>A C function that writes text into out and says how much.</summary>
internal unsafe delegate nuint TextSink(byte* out_, nuint cap);

internal static unsafe class Native
{
    private const string Lib = "fluxion_platform";

    internal static string Text(byte* p) => p == null ? "" : Marshal.PtrToStringUTF8((nint)p)!;
    internal static string? TextOrNull(byte* p) => p == null ? null : Marshal.PtrToStringUTF8((nint)p);
    internal static string Text(byte* p, int len) => p == null || len == 0 ? "" : Encoding.UTF8.GetString(p, len);

    /// <summary>Text a writer cuts at its room: asked again with more while it fills it.</summary>
    internal static string Written(TextSink write)
    {
        Span<byte> first = stackalloc byte[512];
        fixed (byte* p = first)
        {
            nuint n = write(p, (nuint)first.Length);
            if (n + 8 < (nuint)first.Length) return Text(p, (int)n);
        }
        for (int cap = 4096; ; cap *= 4)
        {
            var buffer = new byte[cap];
            fixed (byte* p = buffer)
            {
                nuint n = write(p, (nuint)cap);
                if (n + 8 < (nuint)cap) return Text(p, (int)n);
            }
        }
    }

    // --- Structs that hold strings -------------------------------------------------

    [StructLayout(LayoutKind.Sequential)]
    internal struct WindowDesc
    {
        public byte* Title;
        public uint Width, Height;
        public bool Resizable, Decorated, Visible, Maximized;
        public GlConfig* Gl;
        public uint ShareGlWith;
    }

    [StructLayout(LayoutKind.Sequential)]
    internal struct Image
    {
        public byte* Pixels;
        public uint Width, Height, HotX, HotY;

        public static Image Of(PixelImage image, byte* pixels)
        {
            if ((ulong)image.Pixels.Length < (ulong)image.Width * image.Height * 4) throw new ArgumentException("fewer pixels than width * height * 4", nameof(image));
            return new() { Pixels = pixels, Width = image.Width, Height = image.Height, HotX = image.HotX, HotY = image.HotY };
        }
    }

    [StructLayout(LayoutKind.Sequential)]
    internal struct Preedit
    {
        public fixed byte Text[256];
        public nuint Len;
        public int CursorBegin, CursorEnd;
    }

    [StructLayout(LayoutKind.Sequential)]
    internal struct EditedText
    {
        public byte* Text;
        public nuint Len, SelectionStart, SelectionEnd;
    }

    [StructLayout(LayoutKind.Sequential)]
    internal struct TextLook
    {
        public uint Bar;
        public TextBox Field, Button;
        public uint HintColor;
        public float FontSize;
        public byte* Font;
    }

    [StructLayout(LayoutKind.Sequential)]
    internal struct TextField
    {
        public byte* Text;
        public nuint SelectionStart, SelectionEnd;
        public bool Password, Multiline;
        public nuint MaxLength;
        public byte* Hint;
        public TextLook* Look;
    }

    [StructLayout(LayoutKind.Sequential)]
    internal struct FileFilter
    {
        public byte* Name;
        public byte** Extensions;
        public nuint Count;
    }

    [StructLayout(LayoutKind.Sequential)]
    internal struct DialogOptions
    {
        public uint Window;
        public byte* Title;
        public bool Folder, Multiple;
        public FileFilter* Filters;
        public nuint FilterCount;
        public byte* InitialFolder;
    }

    // --- The library ---------------------------------------------------------------

    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern uint fx_platform_abi_version();
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern byte* fx_platform_error_name(PlatformError error);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern byte* fx_platform_backend_name(Backend backend);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern nuint fx_platform_supported(Backend* out_);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern void* fx_platform_create(Backend which, PlatformError* error);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern void fx_platform_destroy(void* ctx);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern Backend fx_platform_backend_of(void* ctx);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern byte* fx_platform_key_name(Key key);

    // --- The event loop --------------------------------------------------------------

    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_pump(void* ctx);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_pump_wait(void* ctx, int timeoutMs);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern void fx_platform_post(void* ctx);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern bool fx_platform_poll(void* ctx, Event* out_);

    // --- Windows -----------------------------------------------------------------------

    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern GlConfig fx_platform_gl_config_default();
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_create(void* ctx, WindowDesc* desc, uint* out_);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern void fx_platform_window_destroy(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern bool fx_platform_window_alive(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern nuint fx_platform_window_count(void* ctx);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern bool fx_platform_window_should_close(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern void fx_platform_window_set_should_close(void* ctx, uint w, bool value);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_set_title(void* ctx, uint w, byte* title);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern void fx_platform_window_show(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern void fx_platform_window_hide(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern void fx_platform_window_size(void* ctx, uint w, uint* width, uint* height);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern void fx_platform_window_framebuffer_size(void* ctx, uint w, uint* width, uint* height);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern void fx_platform_window_content_scale(void* ctx, uint w, float* x, float* y);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern void fx_platform_window_position(void* ctx, uint w, int* x, int* y);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_set_position(void* ctx, uint w, int x, int y);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_set_size(void* ctx, uint w, uint width, uint height);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_iconify(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_maximize(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_restore(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_focus(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_request_attention(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern bool fx_platform_window_is_iconified(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern bool fx_platform_window_is_maximized(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern bool fx_platform_window_is_focused(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_set_size_limits(void* ctx, uint w, uint minWidth, uint minHeight, uint maxWidth, uint maxHeight);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_set_opacity(void* ctx, uint w, float opacity);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_set_decorated(void* ctx, uint w, bool on);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern bool fx_platform_window_decorated(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_set_resizable(void* ctx, uint w, bool on);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern bool fx_platform_window_resizable(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_set_topmost(void* ctx, uint w, bool on);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern bool fx_platform_window_topmost(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern Insets fx_platform_window_safe_area(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern nuint fx_platform_window_native(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_set_icon(void* ctx, uint w, Image* images, nuint count);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern bool fx_platform_program_icon(void* ctx);

    // --- The cursor --------------------------------------------------------------------

    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_set_cursor_mode(void* ctx, uint w, CursorMode mode);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern CursorMode fx_platform_window_cursor_mode(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern bool fx_platform_window_set_raw_mouse_motion(void* ctx, uint w, bool on);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern bool fx_platform_window_raw_mouse_motion(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_set_cursor_pos(void* ctx, uint w, double x, double y);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_set_cursor_shape(void* ctx, uint w, CursorShape shape);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern CursorShape fx_platform_window_cursor_shape(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_set_cursor_image(void* ctx, uint w, Image* image);

    // --- Monitors and fullscreen ---------------------------------------------------------

    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern Monitor* fx_platform_monitors(void* ctx, nuint* count);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_refresh_monitors(void* ctx);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern VideoMode* fx_platform_monitor_modes(void* ctx, nuint monitor, nuint* count);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern nint fx_platform_primary_monitor(void* ctx);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern nint fx_platform_monitor_at(void* ctx, int x, int y);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_set_fullscreen(void* ctx, uint w, Fullscreen* wanted);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern Fullscreen fx_platform_window_fullscreen(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern nint fx_platform_window_monitor(void* ctx, uint w);

    // --- A window shown by another program ------------------------------------------------

    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_show_elsewhere(void* ctx, uint w, Elsewhere* where);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern bool fx_platform_window_is_elsewhere(void* ctx, uint w, Elsewhere* where);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_send(void* ctx, uint w, Event* e);

    // --- OpenGL and Vulkan -----------------------------------------------------------------

    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_make_current(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern void fx_platform_clear_current(void* ctx);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_swap_buffers(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_set_swap_interval(void* ctx, uint w, int interval);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern nint fx_platform_window_get_proc_address(void* ctx, uint w, byte* name);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern bool fx_platform_window_gl_config(void* ctx, uint w, GlConfig* out_);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern byte** fx_platform_vulkan_extensions(void* ctx, nuint* count);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern PlatformError fx_platform_window_create_vulkan_surface(void* ctx, uint w, nuint instance, delegate* unmanaged[Cdecl]<nuint, byte*, nint> getProc, void* allocator, ulong* surface);

    // --- Text ------------------------------------------------------------------------------

    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_set_text_input(void* ctx, uint w, bool on);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern bool fx_platform_window_text_input(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_set_text_input_area(void* ctx, uint w, int x, int y, uint width, uint height);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern TextArea fx_platform_window_text_input_area(void* ctx, uint w);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern void fx_platform_preedit_get(void* ctx, Preedit* out_);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_window_set_text_input_field(void* ctx, uint w, TextField* field);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern EditedText fx_platform_edited_text_get(void* ctx);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_set_clipboard_text(void* ctx, byte* text, nuint len);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_clipboard_text(void* ctx, byte** text, nuint* len);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern bool fx_platform_has_clipboard_text(void* ctx);

    // --- Dialogs ---------------------------------------------------------------------------

    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_open_dialog(void* ctx, DialogOptions* options, uint* out_);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_chosen_file(void* ctx, nuint index, byte** data, nuint* len);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_dropped_file(void* ctx, nuint index, byte** data, nuint* len);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern void fx_platform_free(void* memory);

    // --- Polled input and controllers ---------------------------------------------------------

    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern bool fx_platform_key_down(void* ctx, Key key);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern bool fx_platform_mouse_down(void* ctx, MouseButton button);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern void fx_platform_cursor_pos(void* ctx, double* x, double* y);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern Mods fx_platform_mods(void* ctx);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern void fx_platform_set_sticky_keys(void* ctx, bool on);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern ScrollLines fx_platform_scroll_lines_get(void* ctx);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern uint fx_platform_double_click_time(void* ctx);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern uint fx_platform_caret_blink_time(void* ctx);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_set_keep_awake(void* ctx, bool on);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern bool fx_platform_keep_awake(void* ctx);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern Gamepad* fx_platform_gamepads(void* ctx);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern nuint fx_platform_update_gamepad_mappings(void* ctx, byte* text, nuint len);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern float fx_platform_axis_deadzone(float value, float dead);

    // --- The system's places --------------------------------------------------------------------

    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_folder_path(Folder which, byte* out_, nuint cap, nuint* len);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_font_path(Font which, byte* out_, nuint cap, nuint* len, uint* index);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_trash(byte* path);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_open_path(byte* path);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_show_in_folder(byte* path);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern PlatformError fx_platform_open_url(byte* url);

    // --- The person's culture ----------------------------------------------------------------------

    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern nuint fx_platform_user_locale(byte* out_);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern int fx_platform_utc_offset(long unixMs);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern nuint fx_platform_time_zone_name(byte* out_, nuint cap);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern void* fx_platform_culture_open(byte* tag);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern void* fx_platform_culture_open_english();
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern void fx_platform_culture_close(void* culture);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern byte* fx_platform_culture_tag(void* culture);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern bool fx_platform_culture_from_system(void* culture);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern byte* fx_platform_culture_month(void* culture, uint month, Width width, NameContext context);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern byte* fx_platform_culture_weekday(void* culture, uint day, Width width, NameContext context);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern byte* fx_platform_culture_day_period(void* culture, uint which);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern byte* fx_platform_culture_era(void* culture, uint which, Width width);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern byte* fx_platform_culture_quarter(void* culture, uint quarter, Width width);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern byte* fx_platform_culture_date_pattern(void* culture, Style style);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern byte* fx_platform_culture_time_pattern(void* culture, Style style);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern byte* fx_platform_culture_date_time_pattern(void* culture, Style date, Style time);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern uint fx_platform_culture_first_weekday(void* culture);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern uint fx_platform_culture_minimal_days(void* culture);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern bool fx_platform_culture_twelve_hours(void* culture);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern nuint fx_platform_culture_best_pattern(void* culture, byte* skeleton, byte* out_, nuint cap);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern nuint fx_platform_culture_relative(void* culture, double value, TimeUnit unit, Width width, bool numeric, byte* out_, nuint cap);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern Plural fx_platform_culture_plural(void* culture, double n);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern nuint fx_platform_culture_amount(void* culture, double value, TimeUnit unit, Width width, byte* out_, nuint cap);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern nuint fx_platform_culture_list(void* culture, byte** items, nuint count, Width width, byte* out_, nuint cap);
    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)] internal static extern nuint fx_platform_culture_zone_name(void* culture, long unixMs, bool longName, byte* out_, nuint cap);
}
