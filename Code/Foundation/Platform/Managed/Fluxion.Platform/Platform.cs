// SPDX-License-Identifier: MIT OR Apache-2.0
// The library, what can go wrong, and the numbers the C core names: keys,
// buttons, modifiers and the rest, at the C ABI's values.
using System.Runtime.CompilerServices;

[assembly: DisableRuntimeMarshalling]

namespace Fluxion.Platform;

public static unsafe class Library
{
    /// <summary>The C core's ABI version: 1 for this layer.</summary>
    public static uint AbiVersion => Native.fx_platform_abi_version();

    /// <summary>This build's backends, in the order <see cref="Backend.Auto"/> tries them.</summary>
    public static Backend[] Supported
    {
        get
        {
            Backend* found = stackalloc Backend[4];
            return new ReadOnlySpan<Backend>(found, (int)Native.fx_platform_supported(found)).ToArray();
        }
    }

    public static string BackendName(Backend backend) => Native.Text(Native.fx_platform_backend_name(backend));
    public static string? KeyName(Key key) => Native.TextOrNull(Native.fx_platform_key_name(key));

    /// <summary>value past dead stretched to fill -1 to 1 again.</summary>
    public static float AxisDeadzone(float value, float dead) => Native.fx_platform_axis_deadzone(value, dead);
}

/// <summary>Why a call failed (fx_platform_error).</summary>
public enum PlatformError
{
    Ok, Unsupported, NoDisplay, ConnectionFailed, WindowCreationFailed, Unavailable, OutOfMemory, NotFound, NoHandler, Refused, Cancelled, OtherDrive,
}

public sealed unsafe class PlatformException(PlatformError error) : Exception("fluxion platform: " + Native.Text(Native.fx_platform_error_name(error)))
{
    public PlatformError Error { get; } = error;

    internal static void Check(PlatformError error)
    {
        if (error != PlatformError.Ok) throw new PlatformException(error);
    }
}

public enum Backend { Win32, X11, Wayland, Android, Web, None, Auto = -1 }

/// <summary>A key, named by where it is on a US keyboard, at GLFW's numbers.</summary>
public enum Key
{
    Unknown = -1, Space = 32, Apostrophe = 39, Comma = 44, Minus = 45, Period = 46, Slash = 47,
    D0 = 48, D1, D2, D3, D4, D5, D6, D7, D8, D9,
    Semicolon = 59, Equal = 61,
    A = 65, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    LeftBracket = 91, Backslash = 92, RightBracket = 93, GraveAccent = 96, World1 = 161, World2 = 162,
    Escape = 256, Enter, Tab, Backspace, Insert, Delete, Right, Left, Down, Up, PageUp, PageDown, Home, End,
    CapsLock = 280, ScrollLock, NumLock, PrintScreen, Pause,
    F1 = 290, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12, F13, F14, F15, F16, F17, F18, F19, F20, F21, F22, F23, F24, F25,
    Kp0 = 320, Kp1, Kp2, Kp3, Kp4, Kp5, Kp6, Kp7, Kp8, Kp9, KpDecimal, KpDivide, KpMultiply, KpSubtract, KpAdd, KpEnter, KpEqual,
    LeftShift = 340, LeftControl, LeftAlt, LeftSuper, RightShift, RightControl, RightAlt, RightSuper, Menu,
}

public enum MouseButton { Left, Right, Middle, Button4, Button5, Button6, Button7, Button8 }

public enum KeyAction { Release, Press, Repeat }

/// <summary>What was held down when it happened.</summary>
[Flags]
public enum Mods : uint { None = 0, Shift = 1, Control = 2, Alt = 4, Super = 8, CapsLock = 16, NumLock = 32, AltGraph = 64 }

public enum TouchPhase { Down, Move, Up, Cancel }

public enum CursorMode { Normal, Hidden, Captured, Disabled, ConfinedHidden }

public enum CursorShape
{
    Arrow, IBeam, Crosshair, PointingHand, ResizeEW, ResizeNS, ResizeNWSE, ResizeNESW, ResizeAll, NotAllowed, Wait, Busy, Help, Drag, CanDrop,
    VSplit, HSplit,
}

public enum FullscreenKind { Windowed, Borderless, Exclusive }

public enum GlApi { OpenGL, OpenGLES }
public enum GlProfile { Core, Compatibility, Any }

public enum GamepadButton { A, B, X, Y, LeftBumper, RightBumper, Back, Start, Guide, LeftThumb, RightThumb, DpadUp, DpadRight, DpadDown, DpadLeft }
public enum GamepadAxis { LeftX, LeftY, RightX, RightY, LeftTrigger, RightTrigger }

/// <summary>A hat's directions.</summary>
[Flags]
public enum Hat : byte { Centered = 0, Up = 1, Right = 2, Down = 4, Left = 8 }
