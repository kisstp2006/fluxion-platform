// SPDX-License-Identifier: MIT OR Apache-2.0
// A connection to the windowing system: the event loop, and what is the
// context's rather than one window's - monitors, the clipboard, dialogs,
// polled input and controllers. Used from the thread that made it; Post is
// the one call that may come from anywhere.
namespace Fluxion.Platform;

public sealed unsafe class Context : IDisposable
{
    internal void* Handle;

    private Context(void* handle) => Handle = handle;

    /// <summary>The first of this build's backends that opens, or the one asked for.</summary>
    public static Context Create(Backend which = Backend.Auto)
    {
        PlatformError error;
        void* handle = Native.fx_platform_create(which, &error);
        if (handle == null) throw new PlatformException(error == PlatformError.Ok ? PlatformError.OutOfMemory : error);
        return new Context(handle);
    }

    /// <summary>Destroys what windows are left.</summary>
    public void Dispose()
    {
        if (Handle != null) Native.fx_platform_destroy(Handle);
        Handle = null;
    }

    internal void* Live => Handle != null ? Handle : throw new ObjectDisposedException(nameof(Context));

    public Backend Backend => Native.fx_platform_backend_of(Live);

    // --- The event loop ------------------------------------------------------

    /// <summary>Takes what the system has said and returns: never waits.</summary>
    public void Pump() => PlatformException.Check(Native.fx_platform_pump(Live));
    /// <summary>Sleeps until something comes or timeoutMs passes (-1: no limit), then pumps.</summary>
    public void PumpWait(int timeoutMs) => PlatformException.Check(Native.fx_platform_pump_wait(Live, timeoutMs));
    /// <summary>Wakes a PumpWait, from any thread.</summary>
    public void Post() => Native.fx_platform_post(Live);

    /// <summary>The next event of the last pump: false when all have been read.</summary>
    public bool Poll(out Event e)
    {
        fixed (Event* p = &e) return Native.fx_platform_poll(Live, p);
    }

    // --- Windows -------------------------------------------------------------

    public Window CreateWindow(WindowOptions? options = null)
    {
        options ??= new WindowOptions();
        using var strings = new Utf8Arena();
        GlConfig gl = options.Gl ?? default;
        var desc = new Native.WindowDesc
        {
            Title = strings.Add(options.Title), Width = options.Width, Height = options.Height,
            Resizable = options.Resizable, Decorated = options.Decorated, Visible = options.Visible, Maximized = options.Maximized,
            Gl = options.Gl.HasValue ? &gl : null, ShareGlWith = options.ShareGlWith?.Id ?? 0,
        };
        uint id;
        PlatformException.Check(Native.fx_platform_window_create(Live, &desc, &id));
        return new Window(this, id);
    }

    public int WindowCount => (int)Native.fx_platform_window_count(Live);

    // --- Monitors ------------------------------------------------------------

    /// <summary>Asked once and kept until refreshed; good until then.</summary>
    public ReadOnlySpan<Monitor> Monitors
    {
        get
        {
            nuint n;
            Monitor* m = Native.fx_platform_monitors(Live, &n);
            return new(m, (int)n);
        }
    }

    public void RefreshMonitors() => PlatformException.Check(Native.fx_platform_refresh_monitors(Live));

    /// <summary>A monitor's modes, asked only when first wanted.</summary>
    public ReadOnlySpan<VideoMode> MonitorModes(int monitor)
    {
        nuint n;
        VideoMode* m = Native.fx_platform_monitor_modes(Live, (nuint)monitor, &n);
        return new(m, (int)n);
    }

    /// <summary>-1 when there are none.</summary>
    public int PrimaryMonitor => (int)Native.fx_platform_primary_monitor(Live);
    public int MonitorAt(int x, int y) => (int)Native.fx_platform_monitor_at(Live, x, y);

    // --- OpenGL and Vulkan -------------------------------------------------------

    public void ClearCurrent() => Native.fx_platform_clear_current(Live);

    /// <summary>The instance extensions a surface on this context's windows needs.</summary>
    public string[] VulkanExtensions
    {
        get
        {
            nuint n;
            byte** names = Native.fx_platform_vulkan_extensions(Live, &n);
            var all = new string[n];
            for (int i = 0; i < all.Length; i++) all[i] = Native.Text(names[i]);
            return all;
        }
    }

    // --- Text ------------------------------------------------------------------

    public Preedit Preedit
    {
        get
        {
            Native.Preedit p;
            Native.fx_platform_preedit_get(Live, &p);
            return new(Native.Text(p.Text, (int)p.Len), p.CursorBegin, p.CursorEnd);
        }
    }

    public EditedText EditedText
    {
        get
        {
            var t = Native.fx_platform_edited_text_get(Live);
            return new(Native.Text(t.Text, (int)t.Len), t.SelectionStart, t.SelectionEnd);
        }
    }

    /// <summary>Text, with lines ended by \n whatever the system keeps; "" when it holds none.</summary>
    public string ClipboardText
    {
        get
        {
            byte* text;
            nuint len;
            PlatformException.Check(Native.fx_platform_clipboard_text(Live, &text, &len));
            return Native.Text(text, (int)len);
        }
        set
        {
            using var strings = new Utf8Arena();
            byte* text = strings.Add(value, out int len);
            PlatformException.Check(Native.fx_platform_set_clipboard_text(Live, text, (nuint)len));
        }
    }

    public bool HasClipboardText => Native.fx_platform_has_clipboard_text(Live);

    // --- Dialogs ---------------------------------------------------------------

    /// <summary>Shows the system's dialog and returns at once: its answer is a FileDialog event naming the dialog. One at a time.</summary>
    public uint OpenDialog(DialogOptions options)
    {
        using var strings = new Utf8Arena();
        var filters = new Native.FileFilter[options.Filters.Length];
        for (int i = 0; i < filters.Length; i++)
            filters[i] = new() { Name = strings.Add(options.Filters[i].Name), Extensions = strings.AddAll(options.Filters[i].Extensions), Count = (nuint)options.Filters[i].Extensions.Length };
        fixed (Native.FileFilter* f = filters)
        {
            var o = new Native.DialogOptions
            {
                Window = options.Window?.Id ?? 0, Title = strings.Add(options.Title), Folder = options.Folder, Multiple = options.Multiple,
                Filters = f, FilterCount = (nuint)filters.Length, InitialFolder = strings.Add(options.InitialFolder),
            };
            uint id;
            PlatformException.Check(Native.fx_platform_open_dialog(Live, &o, &id));
            return id;
        }
    }

    /// <summary>A file of the last answer, read whole, where a path cannot be (a phone's content).</summary>
    public byte[] ChosenFile(int index)
    {
        byte* data;
        nuint len;
        PlatformException.Check(Native.fx_platform_chosen_file(Live, (nuint)index, &data, &len));
        return Taken(data, len);
    }

    /// <summary>A file of the last drop, read whole: a page gets names, not paths.</summary>
    public byte[] DroppedFile(int index)
    {
        byte* data;
        nuint len;
        PlatformException.Check(Native.fx_platform_dropped_file(Live, (nuint)index, &data, &len));
        return Taken(data, len);
    }

    static byte[] Taken(byte* data, nuint len)
    {
        try { return new ReadOnlySpan<byte>(data, checked((int)len)).ToArray(); }
        finally { Native.fx_platform_free(data); }
    }

    // --- Polled input ------------------------------------------------------------

    public bool KeyDown(Key key) => Native.fx_platform_key_down(Live, key);
    public bool MouseDown(MouseButton button) => Native.fx_platform_mouse_down(Live, button);
    public (double X, double Y) CursorPos { get { double x, y; Native.fx_platform_cursor_pos(Live, &x, &y); return (x, y); } }
    public Mods Mods => Native.fx_platform_mods(Live);
    /// <summary>A press released before it was asked about is still told once.</summary>
    public bool StickyKeys { set => Native.fx_platform_set_sticky_keys(Live, value); }
    public ScrollLines ScrollLines => Native.fx_platform_scroll_lines_get(Live);
    public uint DoubleClickTimeMs => Native.fx_platform_double_click_time(Live);
    /// <summary>0 when a caret never blinks.</summary>
    public uint CaretBlinkTimeMs => Native.fx_platform_caret_blink_time(Live);

    /// <summary>The screen kept on and the machine awake.</summary>
    public bool KeepAwake
    {
        get => Native.fx_platform_keep_awake(Live);
        set => PlatformException.Check(Native.fx_platform_set_keep_awake(Live, value));
    }

    // --- Controllers -------------------------------------------------------------

    public const int MaxGamepads = 16;

    /// <summary>Every slot, as of the last pump.</summary>
    public ReadOnlySpan<Gamepad> Gamepads => new(Native.fx_platform_gamepads(Live), MaxGamepads);

    /// <summary>Lines of SDL's gamecontrollerdb.txt: how many were for this system and taken.</summary>
    public int UpdateGamepadMappings(string text)
    {
        using var strings = new Utf8Arena();
        byte* p = strings.Add(text, out int len);
        return (int)Native.fx_platform_update_gamepad_mappings(Live, p, (nuint)len);
    }
}
