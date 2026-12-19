// SPDX-License-Identifier: MIT OR Apache-2.0
// The system's places: its folders and fonts, its trash, and what opens a
// file, a folder or a link. None needs a context.
namespace Fluxion.Platform;

public enum Folder
{
    Home, Documents,
    /// <summary>Settings: %APPDATA%, ~/.config.</summary>
    Config,
    /// <summary>What a program keeps: %LOCALAPPDATA%, ~/.local/share.</summary>
    Data,
    /// <summary>What can be made again: %LOCALAPPDATA%, ~/.cache.</summary>
    Cache,
}

public enum Font
{
    /// <summary>What the system draws its own interface in.</summary>
    Ui,
    /// <summary>And its code.</summary>
    Mono,
    /// <summary>Emoji in colour; NotFound where none a font library can draw.</summary>
    Emoji,
    /// <summary>Flags, where a system keeps them apart from the rest.</summary>
    EmojiFlags,
}

public static unsafe class Places
{
    private delegate PlatformError PathSink(byte* out_, nuint cap, nuint* len);

    /// <summary>A path into a buffer, asked again with the room it says it wants.</summary>
    private static string Path(PathSink write)
    {
        nuint len = 0;
        Span<byte> first = stackalloc byte[260 * 3];
        fixed (byte* p = first)
        {
            PlatformError e = write(p, (nuint)first.Length, &len);
            if (e == PlatformError.Ok) return Native.Text(p, (int)len);
            if (e != PlatformError.OutOfMemory) throw new PlatformException(e);
        }
        var buffer = new byte[(int)len + 1];
        fixed (byte* p = buffer)
        {
            PlatformException.Check(write(p, (nuint)buffer.Length, &len));
            return Native.Text(p, (int)len);
        }
    }

    private static void Call(string path, delegate*<byte*, PlatformError> f)
    {
        using var strings = new Utf8Arena();
        PlatformException.Check(f(strings.Add(path)));
    }

    public static string FolderPath(Folder which) => Path((p, cap, len) => Native.fx_platform_folder_path(which, p, cap, len));

    /// <summary>A file a font library can open, and the face in it (a .ttc's index).</summary>
    public static (string Path, uint Index) FontPath(Font which)
    {
        uint index = 0;
        string path = Path((p, cap, len) => { uint i; var e = Native.fx_platform_font_path(which, p, cap, len, &i); index = i; return e; });
        return (path, index);
    }

    /// <summary>The file or folder to the system's trash, where the person can take it back from.</summary>
    public static void Trash(string path) => Call(path, &Native.fx_platform_trash);
    /// <summary>Opened with the program the system opens it with.</summary>
    public static void OpenPath(string path) => Call(path, &Native.fx_platform_open_path);
    /// <summary>The file manager, at the folder it is in, with it selected.</summary>
    public static void ShowInFolder(string path) => Call(path, &Native.fx_platform_show_in_folder);
    public static void OpenUrl(string url) => Call(url, &Native.fx_platform_open_url);
}
