// SPDX-License-Identifier: MIT OR Apache-2.0
// An event, as the C core lays it out: a kind, a window, and the part of it
// the kind fills.
using System.Runtime.InteropServices;

namespace Fluxion.Platform;

public enum EventKind
{
    None, Close, Refresh, Resize, FramebufferResize, Move, Scale, Focus, Iconify, Maximize, CursorEnter, Key, Char, MouseButton, Cursor, Scroll,
    Touch, Drop, FileDialog, SurfaceLost, SurfaceCreated, SafeArea, Suspended, Resumed, LowMemory, Preedit, TextEdited, TextDone,
    GamepadConnected, GamepadDisconnected,
}

[StructLayout(LayoutKind.Sequential)] public struct SizeData { public uint Width, Height; }
[StructLayout(LayoutKind.Sequential)] public struct PositionData { public int X, Y; }
[StructLayout(LayoutKind.Sequential)] public struct ScaleData { public float X, Y; }
[StructLayout(LayoutKind.Sequential)] public struct StateData { public bool Value; }

[StructLayout(LayoutKind.Sequential)]
public struct KeyData
{
    /// <summary>Where it is; VirtualKey is what the layout says it is: Key.A on AZERTY's Q.</summary>
    public Key Key, VirtualKey;
    public uint Scancode;
    public KeyAction Action;
    public Mods Mods;
}

[StructLayout(LayoutKind.Sequential)] public struct CharData { public uint Codepoint; public Mods Mods; }

[StructLayout(LayoutKind.Sequential)]
public struct ButtonData
{
    public MouseButton Button;
    public KeyAction Action;
    public Mods Mods;
    public double X, Y;
    public bool DoubleClick, FromTouch;
}

[StructLayout(LayoutKind.Sequential)] public struct CursorData { public double X, Y, Dx, Dy; public bool FromTouch; }
[StructLayout(LayoutKind.Sequential)] public struct TouchData { public uint Finger; public TouchPhase Phase; public double X, Y; public float Pressure; }
/// <summary>In notches, 1 a click of a wheel.</summary>
[StructLayout(LayoutKind.Sequential)] public struct ScrollData { public double X, Y; public Mods Mods; }

/// <summary>Files dropped, or what a dialog was answered with: good until the next pump.</summary>
[StructLayout(LayoutKind.Sequential)]
public unsafe struct PathsData
{
    private readonly byte** paths;
    private readonly nuint count;
    public double X, Y;
    /// <summary>The dialog a FileDialog event answers.</summary>
    public uint Dialog;

    public readonly int Count => (int)count;
    public readonly string this[int i] => (uint)i < count ? Native.Text(paths[i]) : throw new IndexOutOfRangeException();
    public readonly string[] ToArray()
    {
        var all = new string[count];
        for (int i = 0; i < all.Length; i++) all[i] = this[i];
        return all;
    }
}

/// <summary>The edges of a window a phone draws over: the notch, the gesture bar.</summary>
[StructLayout(LayoutKind.Sequential)] public struct Insets { public uint Left, Top, Right, Bottom; }

[StructLayout(LayoutKind.Sequential)] public struct TextDoneData { public bool Submitted; }
[StructLayout(LayoutKind.Sequential)] public struct GamepadData { public nuint Index; }

/// <summary>fx_platform_event: Kind says which of the rest is filled.</summary>
[StructLayout(LayoutKind.Explicit)]
public struct Event
{
    [FieldOffset(0)] public EventKind Kind;
    /// <summary>0 for the process's own: suspended, resumed, low memory, gamepads.</summary>
    [FieldOffset(4)] public uint Window;
    [FieldOffset(8)] public SizeData Size;
    [FieldOffset(8)] public PositionData Position;
    [FieldOffset(8)] public ScaleData Scale;
    [FieldOffset(8)] public StateData State;
    [FieldOffset(8)] public KeyData Key;
    [FieldOffset(8)] public CharData Character;
    [FieldOffset(8)] public ButtonData Button;
    [FieldOffset(8)] public CursorData Cursor;
    [FieldOffset(8)] public TouchData Touch;
    [FieldOffset(8)] public ScrollData Scroll;
    [FieldOffset(8)] public PathsData Paths;
    [FieldOffset(8)] public Insets Insets;
    [FieldOffset(8)] public TextDoneData TextDone;
    [FieldOffset(8)] public GamepadData Gamepad;
}
