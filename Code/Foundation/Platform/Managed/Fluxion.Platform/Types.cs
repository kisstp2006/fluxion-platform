// SPDX-License-Identifier: MIT OR Apache-2.0
// What a window, a monitor, a controller and the text input are described by.
// The structs the C core lays out are laid out the same here; what holds
// strings is a class, turned into the C struct for the one call.
using System.Runtime.InteropServices;

namespace Fluxion.Platform;

/// <summary>What OpenGL context a window is made with. Default: OpenGL 3.3 core, RGBA8, 24-bit depth, 8-bit stencil, double-buffered.</summary>
[StructLayout(LayoutKind.Sequential)]
public struct GlConfig
{
    public GlApi Api;
    public byte Major, Minor;
    public GlProfile Profile;
    public byte RedBits, GreenBits, BlueBits, AlphaBits, DepthBits, StencilBits;
    public byte Samples;
    public bool Srgb, DoubleBuffer, Debug, ForwardCompatible;

    public static GlConfig Default => Native.fx_platform_gl_config_default();
}

public sealed class WindowOptions
{
    public string Title { get; set; } = "fluxion";
    /// <summary>In the system's units.</summary>
    public uint Width { get; set; } = 1280;
    public uint Height { get; set; } = 720;
    public bool Resizable { get; set; } = true;
    public bool Decorated { get; set; } = true;
    public bool Visible { get; set; } = true;
    public bool Maximized { get; set; }
    /// <summary>null: no OpenGL context.</summary>
    public GlConfig? Gl { get; set; }
    /// <summary>A window whose context shares objects with this one's.</summary>
    public Window? ShareGlWith { get; set; }
}

/// <summary>RGBA8, rows top first, at most 256 a side. Hot is a cursor's point.</summary>
public readonly record struct PixelImage(byte[] Pixels, uint Width, uint Height, uint HotX = 0, uint HotY = 0);

[StructLayout(LayoutKind.Sequential)] public struct VideoMode { public uint Width, Height, Bits, RefreshHz; }
[StructLayout(LayoutKind.Sequential)] public struct Rect { public int X, Y; public uint Width, Height; }

[StructLayout(LayoutKind.Sequential)]
public unsafe struct Monitor
{
    private fixed byte name[64];
    /// <summary>On the desktop, in the system's units.</summary>
    public Rect Bounds, WorkArea;
    public uint PhysicalWidthMm, PhysicalHeightMm;
    public float ScaleX, ScaleY;
    public VideoMode Current;
    public bool Primary;

    public readonly string Name { get { fixed (byte* p = name) return Native.Text(p); } }
}

[StructLayout(LayoutKind.Sequential)]
public struct Fullscreen
{
    public FullscreenKind Kind;
    public nuint Monitor;
    /// <summary>Exclusive's.</summary>
    public VideoMode Mode;
}

/// <summary>Where the picture of a window is seen that another program shows, as an editor shows the game it plays.</summary>
[StructLayout(LayoutKind.Sequential)]
public struct Elsewhere
{
    /// <summary>The picture's, in pixels.</summary>
    public uint Width, Height;
    /// <summary>The content scale there; 0 is 1.</summary>
    public float Scale;
    /// <summary>Whether the person's keys go to it.</summary>
    public bool Focused;
}

/// <summary>Where a caret is, in the window.</summary>
[StructLayout(LayoutKind.Sequential)]
public struct TextArea
{
    public int X, Y;
    public uint Width, Height;
}

[StructLayout(LayoutKind.Sequential)]
public struct ScrollLines
{
    /// <summary>Lines or characters a notch: 3.</summary>
    public float X, Y;
    /// <summary>A notch is a page.</summary>
    public bool Page;
}

/// <summary>A controller's slot, as of the last pump.</summary>
[StructLayout(LayoutKind.Sequential)]
public unsafe struct Gamepad
{
    public bool Connected;
    /// <summary>Axes and buttons are a standard layout's; unmapped, only the raw ones say.</summary>
    public bool Mapped;
    private fixed byte name[64];
    private fixed byte guid[33];
    public byte AxisCount, ButtonCount, HatCount;
    public fixed float RawAxes[8];
    public fixed bool RawButtons[32];
    public fixed byte RawHats[4];
    private fixed float axes[6];
    private fixed bool buttons[15];

    public readonly string Name { get { fixed (byte* p = name) return Native.Text(p); } }
    /// <summary>SDL's form.</summary>
    public readonly string Guid { get { fixed (byte* p = guid) return Native.Text(p); } }
    /// <summary>Sticks -1 to 1, down positive; triggers 0 to 1.</summary>
    public readonly float Axis(GamepadAxis axis) => (uint)axis < 6 ? axes[(int)axis] : 0;
    public readonly bool Button(GamepadButton button) => (uint)button < 15 && buttons[(int)button];
}

/// <summary>What an input method is composing, not yet typed. Cursor offsets are bytes of the UTF-8; -1 with no caret.</summary>
public readonly record struct Preedit(string Text, int CursorBegin, int CursorEnd);

/// <summary>What the system's field holds now: offsets in bytes of the UTF-8.</summary>
public readonly record struct EditedText(string Text, nuint SelectionStart, nuint SelectionEnd);

/// <summary>A box drawn on a phone's text bar. Colours are 0xAARRGGBB.</summary>
[StructLayout(LayoutKind.Sequential)]
public struct TextBox
{
    public uint Background, Border;
    public float BorderWidth, CornerRadius, PaddingX, PaddingY;
    public uint Text;
}

public sealed class TextLook
{
    public uint Bar { get; set; }
    public TextBox Field { get; set; }
    public TextBox Button { get; set; }
    public uint HintColor { get; set; }
    public float FontSize { get; set; }
    public string? Font { get; set; }
}

/// <summary>The field a phone's keyboard edits, where the system edits text itself. Offsets in bytes of the UTF-8.</summary>
public sealed class TextField
{
    public string Text { get; set; } = "";
    public nuint SelectionStart { get; set; }
    public nuint SelectionEnd { get; set; }
    public bool Password { get; set; }
    public bool Multiline { get; set; }
    /// <summary>0: no limit.</summary>
    public nuint MaxLength { get; set; }
    public string? Hint { get; set; }
    /// <summary>null: the system's.</summary>
    public TextLook? Look { get; set; }
}

/// <summary>"Images" and "png", "jpg"; "*" for any.</summary>
public sealed record FileFilter(string Name, params string[] Extensions);

public sealed class DialogOptions
{
    /// <summary>The window it belongs to, or none.</summary>
    public Window? Window { get; set; }
    /// <summary>null: the system's.</summary>
    public string? Title { get; set; }
    public bool Folder { get; set; }
    public bool Multiple { get; set; }
    public FileFilter[] Filters { get; set; } = [];
    /// <summary>null: where it was last.</summary>
    public string? InitialFolder { get; set; }
}
