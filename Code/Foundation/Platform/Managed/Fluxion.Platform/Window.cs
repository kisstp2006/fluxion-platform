// SPDX-License-Identifier: MIT OR Apache-2.0
// A window: the number its context gave it. One destroyed is never named
// again, and a call naming it does nothing.
namespace Fluxion.Platform;

public readonly unsafe struct Window(Context context, uint id) : IEquatable<Window>
{
    public Context Context { get; } = context;
    public uint Id { get; } = id;

    private void* Ctx => Context.Live;

    public void Destroy() => Native.fx_platform_window_destroy(Ctx, Id);
    public bool Alive => Native.fx_platform_window_alive(Ctx, Id);

    /// <summary>A flag the program owns: a close event does not set it. True for a window not there.</summary>
    public bool ShouldClose
    {
        get => Native.fx_platform_window_should_close(Ctx, Id);
        set => Native.fx_platform_window_set_should_close(Ctx, Id, value);
    }

    public string Title
    {
        set
        {
            using var strings = new Utf8Arena();
            PlatformException.Check(Native.fx_platform_window_set_title(Ctx, Id, strings.Add(value)));
        }
    }

    public void Show() => Native.fx_platform_window_show(Ctx, Id);
    public void Hide() => Native.fx_platform_window_hide(Ctx, Id);

    /// <summary>In the system's units; a minimised window says the size it comes back at.</summary>
    public (uint Width, uint Height) Size { get { uint w = 0, h = 0; Native.fx_platform_window_size(Ctx, Id, &w, &h); return (w, h); } }
    public (uint Width, uint Height) FramebufferSize { get { uint w = 0, h = 0; Native.fx_platform_window_framebuffer_size(Ctx, Id, &w, &h); return (w, h); } }
    public (float X, float Y) ContentScale { get { float x = 0, y = 0; Native.fx_platform_window_content_scale(Ctx, Id, &x, &y); return (x, y); } }
    public (int X, int Y) Position { get { int x = 0, y = 0; Native.fx_platform_window_position(Ctx, Id, &x, &y); return (x, y); } }

    public void SetPosition(int x, int y) => PlatformException.Check(Native.fx_platform_window_set_position(Ctx, Id, x, y));
    public void SetSize(uint width, uint height) => PlatformException.Check(Native.fx_platform_window_set_size(Ctx, Id, width, height));
    public void Iconify() => PlatformException.Check(Native.fx_platform_window_iconify(Ctx, Id));
    public void Maximize() => PlatformException.Check(Native.fx_platform_window_maximize(Ctx, Id));
    public void Restore() => PlatformException.Check(Native.fx_platform_window_restore(Ctx, Id));
    public void Focus() => PlatformException.Check(Native.fx_platform_window_focus(Ctx, Id));
    public void RequestAttention() => PlatformException.Check(Native.fx_platform_window_request_attention(Ctx, Id));
    public bool IsIconified => Native.fx_platform_window_is_iconified(Ctx, Id);
    public bool IsMaximized => Native.fx_platform_window_is_maximized(Ctx, Id);
    public bool IsFocused => Native.fx_platform_window_is_focused(Ctx, Id);

    /// <summary>0 is no limit. A size already outside them is brought in.</summary>
    public void SetSizeLimits(uint minWidth, uint minHeight, uint maxWidth = 0, uint maxHeight = 0) =>
        PlatformException.Check(Native.fx_platform_window_set_size_limits(Ctx, Id, minWidth, minHeight, maxWidth, maxHeight));

    public float Opacity { set => PlatformException.Check(Native.fx_platform_window_set_opacity(Ctx, Id, value)); }
    public bool Decorated { get => Native.fx_platform_window_decorated(Ctx, Id); set => PlatformException.Check(Native.fx_platform_window_set_decorated(Ctx, Id, value)); }
    public bool Resizable { get => Native.fx_platform_window_resizable(Ctx, Id); set => PlatformException.Check(Native.fx_platform_window_set_resizable(Ctx, Id, value)); }
    public bool Topmost { get => Native.fx_platform_window_topmost(Ctx, Id); set => PlatformException.Check(Native.fx_platform_window_set_topmost(Ctx, Id, value)); }
    public Insets SafeArea => Native.fx_platform_window_safe_area(Ctx, Id);
    /// <summary>HWND, X11 Window, wl_surface*, ANativeWindow*, or the canvas's number.</summary>
    public nuint NativeHandle => Native.fx_platform_window_native(Ctx, Id);

    /// <summary>The best size each place is taken; none is the program's own icon again.</summary>
    public void SetIcon(params PixelImage[] images)
    {
        var handles = new System.Runtime.InteropServices.GCHandle[images.Length];
        var native = new Native.Image[images.Length];
        try
        {
            for (int i = 0; i < images.Length; i++)
            {
                handles[i] = System.Runtime.InteropServices.GCHandle.Alloc(images[i].Pixels, System.Runtime.InteropServices.GCHandleType.Pinned);
                native[i] = Native.Image.Of(images[i], (byte*)handles[i].AddrOfPinnedObject());
            }
            fixed (Native.Image* p = native) PlatformException.Check(Native.fx_platform_window_set_icon(Ctx, Id, p, (nuint)native.Length));
        }
        finally
        {
            foreach (var h in handles) if (h.IsAllocated) h.Free();
        }
    }

    // --- The cursor --------------------------------------------------------------

    public CursorMode CursorMode
    {
        get => Native.fx_platform_window_cursor_mode(Ctx, Id);
        set => PlatformException.Check(Native.fx_platform_window_set_cursor_mode(Ctx, Id, value));
    }

    /// <summary>Unaccelerated motion while Disabled, where the system has it; setting says nothing when it has not.</summary>
    public bool RawMouseMotion { get => Native.fx_platform_window_raw_mouse_motion(Ctx, Id); set => Native.fx_platform_window_set_raw_mouse_motion(Ctx, Id, value); }
    public void SetCursorPos(double x, double y) => PlatformException.Check(Native.fx_platform_window_set_cursor_pos(Ctx, Id, x, y));
    /// <summary>The last that was set, which a cursor image does not change.</summary>
    public CursorShape CursorShape { get => Native.fx_platform_window_cursor_shape(Ctx, Id); set => PlatformException.Check(Native.fx_platform_window_set_cursor_shape(Ctx, Id, value)); }

    /// <summary>null: back to the shape.</summary>
    public void SetCursorImage(PixelImage? image)
    {
        if (image is not { } img)
        {
            PlatformException.Check(Native.fx_platform_window_set_cursor_image(Ctx, Id, null));
            return;
        }
        fixed (byte* pixels = img.Pixels)
        {
            var native = Native.Image.Of(img, pixels);
            PlatformException.Check(Native.fx_platform_window_set_cursor_image(Ctx, Id, &native));
        }
    }

    // --- Fullscreen --------------------------------------------------------------

    public Fullscreen Fullscreen
    {
        get => Native.fx_platform_window_fullscreen(Ctx, Id);
        set => PlatformException.Check(Native.fx_platform_window_set_fullscreen(Ctx, Id, &value));
    }

    /// <summary>The monitor it is mostly on: -1 when there are none.</summary>
    public int Monitor => (int)Native.fx_platform_window_monitor(Ctx, Id);

    // --- Shown by another program --------------------------------------------------

    /// <summary>Takes the window off the screen, for as long as another program shows it: it answers as one of that size and scale, and says by its
    /// events when another call changes them. What the program asks of it, to be shown, to fill the screen, to hold the pointer, is kept and not done.</summary>
    public void ShowElsewhere(Elsewhere where) => PlatformException.Check(Native.fx_platform_window_show_elsewhere(Ctx, Id, &where));

    /// <summary>It stands by itself again, as the program last asked.</summary>
    public void ShowItself() => PlatformException.Check(Native.fx_platform_window_show_elsewhere(Ctx, Id, null));

    /// <summary>Where another program shows it; null for a window that stands by itself.</summary>
    public Elsewhere? Elsewhere { get { Elsewhere where; return Native.fx_platform_window_is_elsewhere(Ctx, Id, &where) ? where : null; } }

    /// <summary>What the person did to its picture elsewhere: a key, a character, the pointer's or a finger's doing, or a wish to close it. It comes with
    /// the next pump, as though the system had said it.</summary>
    public void Send(in Event happened)
    {
        fixed (Event* e = &happened) PlatformException.Check(Native.fx_platform_window_send(Ctx, Id, e));
    }

    // --- OpenGL and Vulkan -------------------------------------------------------

    public void MakeCurrent() => PlatformException.Check(Native.fx_platform_window_make_current(Ctx, Id));
    public void SwapBuffers() => PlatformException.Check(Native.fx_platform_window_swap_buffers(Ctx, Id));
    /// <summary>0 at once, 1 at each refresh, -1 at the refresh unless late.</summary>
    public int SwapInterval { set => PlatformException.Check(Native.fx_platform_window_set_swap_interval(Ctx, Id, value)); }

    public nint GetProcAddress(string name)
    {
        using var strings = new Utf8Arena();
        return Native.fx_platform_window_get_proc_address(Ctx, Id, strings.Add(name));
    }

    /// <summary>The context the window got: null with none.</summary>
    public GlConfig? GlConfig { get { GlConfig c; return Native.fx_platform_window_gl_config(Ctx, Id, &c) ? c : null; } }

    /// <summary>A VkSurfaceKHR, from vkGetInstanceProcAddr; allocator is a VkAllocationCallbacks* or 0.</summary>
    public ulong CreateVulkanSurface(nuint instance, delegate* unmanaged[Cdecl]<nuint, byte*, nint> getInstanceProcAddr, nint allocator = 0)
    {
        ulong surface;
        PlatformException.Check(Native.fx_platform_window_create_vulkan_surface(Ctx, Id, instance, getInstanceProcAddr, (void*)allocator, &surface));
        return surface;
    }

    // --- Text --------------------------------------------------------------------

    /// <summary>Whether keys make text and an input method may show itself.</summary>
    public bool TextInput { get => Native.fx_platform_window_text_input(Ctx, Id); set => PlatformException.Check(Native.fx_platform_window_set_text_input(Ctx, Id, value)); }

    /// <summary>Where the caret is, in the window: where an input method puts its window.</summary>
    public void SetTextInputArea(int x, int y, uint width, uint height) => PlatformException.Check(Native.fx_platform_window_set_text_input_area(Ctx, Id, x, y, width, height));
    public TextArea TextInputArea => Native.fx_platform_window_text_input_area(Ctx, Id);

    public void SetTextInputField(TextField field)
    {
        using var strings = new Utf8Arena();
        Native.TextLook look = default;
        if (field.Look is { } l)
            look = new() { Bar = l.Bar, Field = l.Field, Button = l.Button, HintColor = l.HintColor, FontSize = l.FontSize, Font = strings.Add(l.Font) };
        var native = new Native.TextField
        {
            Text = strings.Add(field.Text), SelectionStart = field.SelectionStart, SelectionEnd = field.SelectionEnd, Password = field.Password,
            Multiline = field.Multiline, MaxLength = field.MaxLength, Hint = strings.Add(field.Hint), Look = field.Look is null ? null : &look,
        };
        PlatformException.Check(Native.fx_platform_window_set_text_input_field(Ctx, Id, &native));
    }

    public bool Equals(Window other) => Context == other.Context && Id == other.Id;
    public override bool Equals(object? o) => o is Window w && Equals(w);
    public override int GetHashCode() => HashCode.Combine(Context, Id);
    public static bool operator ==(Window a, Window b) => a.Equals(b);
    public static bool operator !=(Window a, Window b) => !a.Equals(b);
}
