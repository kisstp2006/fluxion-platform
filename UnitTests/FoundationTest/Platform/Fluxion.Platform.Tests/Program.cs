// SPDX-License-Identifier: MIT OR Apache-2.0
// The C# layer: names, the layouts the C core shares, the context with no
// windows, a hidden window on this machine's own, the system's places and a
// culture. Run with `zig build test-managed`.
using System.Runtime.CompilerServices;
using Fluxion.Platform;
using Window = Fluxion.Platform.Window;

static class Program
{
    static int checks;

    static void Check(bool condition, string what)
    {
        checks++;
        if (!condition) throw new Exception("check failed: " + what);
    }

    static PlatformError Fails(Action call)
    {
        try { call(); }
        catch (PlatformException e) { return e.Error; }
        return PlatformError.Ok;
    }

    static void Abi()
    {
        Check(Library.AbiVersion == 2, "the ABI version");
        Check(Library.KeyName(Key.A) == "a" && Library.KeyName(Key.Unknown) is null, "key names");
        Check(Library.Supported.Length >= 1 && Library.BackendName(Backend.None) == "none", "backends");
        Check(new PlatformException(PlatformError.NotFound).Message.Length > 20, "an error's name");
        Check(Unsafe.SizeOf<Event>() == 48 && Unsafe.SizeOf<GlConfig>() == 24 && Unsafe.SizeOf<Fluxion.Platform.Monitor>() == 132 && Unsafe.SizeOf<Gamepad>() == 212 && Unsafe.SizeOf<Elsewhere>() == 16, "layouts");
        Check(GlConfig.Default is { Major: 3, Minor: 3, DepthBits: 24, DoubleBuffer: true }, "the default OpenGL config");
        Check(Library.AxisDeadzone(0.1f, 0.2f) == 0 && Library.AxisDeadzone(1, 0.2f) == 1, "the deadzone");
    }

    static void NoWindows()
    {
        using var ctx = Context.Create(Backend.None);
        Check(ctx.Backend == Backend.None, "the backend asked for");
        ctx.Pump();
        Check(!ctx.Poll(out _), "no events");
        Check(Fails(() => ctx.CreateWindow()) != PlatformError.Ok, "no window without a system");
        Check(new Window(ctx, 42).ShouldClose, "a window not there should close");
        ctx.Dispose();
        Check(ThrowsDisposed(ctx), "used after disposing");
    }

    static bool ThrowsDisposed(Context ctx)
    {
        try { ctx.Pump(); return false; }
        catch (ObjectDisposedException) { return true; }
    }

    static void AHiddenWindow()
    {
        Context ctx;
        try { ctx = Context.Create(); }
        catch (PlatformException) { Console.WriteLine("no desktop here: the window skipped"); return; }
        using (ctx)
        {
            var w = ctx.CreateWindow(new WindowOptions { Title = "c#", Visible = false, Width = 320, Height = 200 });
            Check(w.Alive && ctx.WindowCount == 1, "a window made");
            w.Title = "c# again – ő";
            ctx.Pump();
            while (ctx.Poll(out _)) { }
            var (width, height) = w.Size;
            Check(width > 0 && height > 0, "its size");
            Check(ctx.Gamepads.Length == Context.MaxGamepads, "the gamepad slots");
            Check(ctx.Monitors.Length == 0 || ctx.Monitors[0].Name.Length > 0, "monitors named");
            _ = ctx.HasClipboardText;
            ctx.Post();
            ctx.PumpWait(1000);
            Check(w.Elsewhere is null && Fails(() => w.Send(new Event { Kind = EventKind.Char })) == PlatformError.Unavailable, "a window that stands by itself");
            w.ShowElsewhere(new Elsewhere { Width = 800, Height = 600, Scale = 2 });
            w.Send(new Event { Kind = EventKind.Char, Character = new() { Codepoint = 'k' } });
            w.CursorMode = CursorMode.Disabled;
            w.CursorShape = CursorShape.PointingHand;
            w.SetTextInputArea(3, 4, 1, 20);
            Check(w.Elsewhere is { Width: 800, Scale: 2, Focused: false } && w.Size == (400, 300) && w.FramebufferSize == (800, 600), "a window shown elsewhere");
            Check(w is { CursorMode: CursorMode.Disabled, CursorShape: CursorShape.PointingHand, TextInputArea: { X: 3, Height: 20 } }, "what it asks for there");
            ctx.Pump();
            var typed = 0u;
            while (ctx.Poll(out var e)) if (e.Kind == EventKind.Char && e.Window == w.Id) typed = e.Character.Codepoint;
            Check(typed == 'k', "what is typed there");
            w.ShowItself();
            Check(w.Elsewhere is null && w.Size == (width, height), "a window by itself again");
            w.Destroy();
            Check(!w.Alive && ctx.WindowCount == 0, "a window gone");
        }
    }

    static void Places_()
    {
        string home = Places.FolderPath(Folder.Home);
        Check(Path.IsPathRooted(home) && Directory.Exists(home), "home");
        foreach (var f in Enum.GetValues<Folder>()) Check(Path.IsPathRooted(Places.FolderPath(f)), "folder " + f);
        var (ui, _) = Places.FontPath(Font.Ui);
        Check(File.Exists(ui), "the interface's font");
        Check(Fails(() => Places.Trash("fluxion-platform-no-such-file.txt")) == PlatformError.NotFound, "no file to trash");
        Check(Fails(() => Places.OpenPath("fluxion-platform-no-such-file.txt")) == PlatformError.NotFound, "no file to open");
    }

    static void Culture_()
    {
        using (var en = Culture.OpenEnglish())
        {
            Check(!en.FromSystem && en.Month(9) == "September" && en.Weekday(DayOfWeek.Sunday, Width.Abbreviated) == "Sun", "English names");
            Check(en.Relative(-1, TimeUnit.Days) == "yesterday" && en.Amount(5, TimeUnit.Minutes) == "5 minutes", "English phrases");
            Check(en.List(Width.Wide, "1 hour", "5 minutes") == "1 hour, 5 minutes" && en.PluralOf(1) == Plural.One, "an English list");
            Check(en.FirstWeekday == DayOfWeek.Sunday, "the English week");
        }
        Check(Culture.UserLocale.Length >= 2, "the person's locale");
        Check(Math.Abs(Culture.UtcOffset(DateTimeOffset.UtcNow).TotalHours) <= 14, "the offset");
        using var hu = Culture.Open("hu-HU");
        if (!hu.FromSystem) return;
        Check(hu.Month(9) == "szeptember" && hu.Weekday(DayOfWeek.Monday) == "hétfő", "Hungarian names");
        Check(hu.Relative(-1, TimeUnit.Days) == "tegnap" && hu.Amount(5, TimeUnit.Hours) == "5 óra", "Hungarian phrases");
        Check(hu.BestPattern("MMMMd") == "MMMM d." && hu.FirstWeekday == DayOfWeek.Monday, "a Hungarian pattern");
        Check(Culture.TimeZoneName.Length > 0, "the time zone");
    }

    static int Main()
    {
        Abi();
        NoWindows();
        AHiddenWindow();
        Places_();
        Culture_();
        Console.WriteLine($"fluxion platform C# layer: {checks} checks passed");
        return 0;
    }
}
