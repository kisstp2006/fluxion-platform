// SPDX-License-Identifier: MIT OR Apache-2.0

const std = @import("std");

const core_dir = "Code/Foundation/Platform/";
const impl_dir = core_dir ++ "Implementation/";
const test_dir = "UnitTests/FoundationTest/Platform/";

const c_flags: []const []const u8 = &.{ "-std=c11", "-Wall", "-Wextra", "-Werror", "-Wno-missing-field-initializers" };
const c_shared_flags: []const []const u8 = &.{ "-std=c11", "-Wall", "-Wextra", "-Werror", "-Wno-missing-field-initializers", "-DFX_PLATFORM_SHARED", "-DFX_PLATFORM_BUILD" };

/// What every target compiles: the context and its parts, and the backend with no windows.
const common_sources: []const []const u8 = &.{
    "fluxion_platform.c",           "fluxion_platform_window.c", "fluxion_platform_elsewhere.c", "fluxion_platform_cursor.c",  "fluxion_platform_monitor.c",
    "fluxion_platform_input.c",     "fluxion_platform_keys.c",   "fluxion_platform_text.c",    "fluxion_platform_clipboard.c",
    "fluxion_platform_dialog.c",    "fluxion_platform_gamepad.c", "fluxion_platform_gl.c",     "fluxion_platform_vulkan.c",
    "fluxion_platform_culture.c",   "NoImpl/fluxion_platform_none.c",
};

const win_sources: []const []const u8 = &.{
    "Win/fluxion_platform_win.c",           "Win/fluxion_platform_win_window.c", "Win/fluxion_platform_win_messages.c",
    "Win/fluxion_platform_win_keys.c",      "Win/fluxion_platform_win_cursor.c", "Win/fluxion_platform_win_monitor.c",
    "Win/fluxion_platform_win_text.c",      "Win/fluxion_platform_win_clipboard.c", "Win/fluxion_platform_win_dialog.c",
    "Win/fluxion_platform_win_xinput.c",    "Win/fluxion_platform_win_wgl.c",    "Win/fluxion_platform_win_vulkan.c",
    "Win/fluxion_platform_win_com.c",       "Win/fluxion_platform_win_shell.c",  "Win/fluxion_platform_win_folders.c",
    "Win/fluxion_platform_win_trash.c",     "Win/fluxion_platform_win_fonts.c",  "Win/fluxion_platform_win_culture.c",
};

/// What Linux, Android and the web share as POSIX systems.
const posix_sources: []const []const u8 = &.{ "Posix/fluxion_platform_posix_files.c", "Posix/fluxion_platform_posix_culture.c" };

/// OpenGL through EGL: Wayland's and Android's.
const egl_sources: []const []const u8 = &.{"Posix/fluxion_platform_posix_egl.c"};

/// What a phone and a browser do not let a program do.
const sandbox_sources: []const []const u8 = &.{"Posix/fluxion_platform_posix_sandbox.c"};

const web_sources: []const []const u8 = &.{
    "Web/fluxion_platform_web.c",      "Web/fluxion_platform_web_window.c", "Web/fluxion_platform_web_input.c",
    "Web/fluxion_platform_web_text.c", "Web/fluxion_platform_web_places.c",
};

const android_sources: []const []const u8 = &.{
    "Android/fluxion_platform_android.c",          "Android/fluxion_platform_android_jni.c",     "Android/fluxion_platform_android_window.c",
    "Android/fluxion_platform_android_egl.c",      "Android/fluxion_platform_android_input.c",   "Android/fluxion_platform_android_gamepad.c",
    "Android/fluxion_platform_android_text.c",     "Android/fluxion_platform_android_clipboard.c", "Android/fluxion_platform_android_dialog.c",
    "Android/fluxion_platform_android_places.c",
};

/// What X11 and Wayland share on a Linux desktop.
const linux_sources: []const []const u8 = &.{
    "Linux/fluxion_platform_linux_dbus.c",    "Linux/fluxion_platform_linux_bus.c",     "Linux/fluxion_platform_linux_portal.c",
    "Linux/fluxion_platform_linux_dialog.c",  "Linux/fluxion_platform_linux_run.c",     "Linux/fluxion_platform_linux_shell.c",
    "Linux/fluxion_platform_linux_keys.c",    "Linux/fluxion_platform_linux_folders.c", "Linux/fluxion_platform_linux_trash.c",
    "Linux/fluxion_platform_linux_fonts.c",   "Linux/fluxion_platform_linux_gamepad.c", "Linux/fluxion_platform_linux_settings.c",
    "Linux/fluxion_platform_linux_drop.c",    "Linux/fluxion_platform_linux_xkb.c",
};

const x11_sources: []const []const u8 = &.{
    "X11/fluxion_platform_x11.c",         "X11/fluxion_platform_x11_events.c",    "X11/fluxion_platform_x11_window.c",
    "X11/fluxion_platform_x11_cursor.c",  "X11/fluxion_platform_x11_monitor.c",   "X11/fluxion_platform_x11_text.c",
    "X11/fluxion_platform_x11_clipboard.c", "X11/fluxion_platform_x11_drop.c",    "X11/fluxion_platform_x11_glx.c",
};

const wayland_sources: []const []const u8 = &.{
    "Wayland/fluxion_platform_wayland.c",        "Wayland/fluxion_platform_wayland_protocols.c", "Wayland/fluxion_platform_wayland_window.c",
    "Wayland/fluxion_platform_wayland_input.c",  "Wayland/fluxion_platform_wayland_cursor.c",    "Wayland/fluxion_platform_wayland_monitor.c",
    "Wayland/fluxion_platform_wayland_data.c",   "Wayland/fluxion_platform_wayland_egl.c",
};

pub fn build(b: *std.Build) void {
    const target = b.standardTargetOptions(.{ .default_target = oldestProcessor(b) });
    const optimize = b.standardOptimizeOption(.{});
    // The core is always optimised: a Debug build of it says nothing.
    const core_optimize: std.lang.Optimize = if (optimize == .debug) .fast else optimize;

    const dyn = dynLibrary(b, target, core_optimize);
    const static = coreLibrary(b, target, core_optimize, "fluxion_platform_static", .static, dyn);
    const shared = coreLibrary(b, target, core_optimize, "fluxion_platform", .dynamic, dyn);
    const native = b.step("native", "Build the C core as a static and a shared library, with its header");
    native.dependOn(&b.addInstallArtifact(dyn, .{}).step);
    native.dependOn(&b.addInstallArtifact(static, .{}).step);
    // A page links the program whole: WebAssembly has no shared library yet.
    if (!target.result.cpu.arch.isWasm()) native.dependOn(&b.addInstallArtifact(shared, .{}).step);
    b.getInstallStep().dependOn(native);

    // The other halves of two backends, named so a program's build installs
    // them without reaching into this package by path: the JavaScript a page
    // runs beside the module, and the activity an Android app names in its
    // manifest; `zig build android-dex` compiles that here.
    b.addNamedLazyPath("fluxion-platform.js", b.path(impl_dir ++ "Web/web.js"));
    const activity_java = b.path(impl_dir ++ "Android/FluxionActivity.java");
    b.addNamedLazyPath("FluxionActivity.java", activity_java);
    addAndroidDex(b, activity_java);

    // zig build test: the C API, with the backend this machine has and with none.
    const c_test_mod = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true });
    includes(b, c_test_mod);
    c_test_mod.addCSourceFiles(.{ .root = b.path(test_dir), .files = &.{ "native_c.c", "window_test.c", "backend_test.c", "places_test.c" }, .flags = c_flags });
    if (target.result.os.tag == .windows) c_test_mod.linkSystemLibrary("user32", .{});
    c_test_mod.linkLibrary(static);
    const c_test = b.addExecutable(.{ .name = "fluxion-platform-c-tests", .root_module = c_test_mod });
    const run_c_test = b.addRunArtifact(c_test);
    run_c_test.expectExitCode(0);
    b.step("test", "Run the C API tests").dependOn(&run_c_test.step);

    // zig build bench [-- --out platform.json]: the event loop's costs, written
    // as fluxion-bench-v1 when asked.
    const bench_mod = b.createModule(.{ .target = target, .optimize = core_optimize, .link_libc = true });
    includes(b, bench_mod);
    bench_mod.addCSourceFile(.{ .file = b.path("Tools/Bench/bench.c"), .flags = c_flags });
    bench_mod.linkLibrary(static);
    const bench = b.addExecutable(.{ .name = "fluxion-platform-bench", .root_module = bench_mod });
    b.installArtifact(bench);
    const run_bench = b.addRunArtifact(bench);
    run_bench.addPassthruArgs();
    b.step("bench", "Time the event loop").dependOn(&run_bench.step);

    // zig build test-c3: the C3 module's tests, against the static libraries.
    const c3c = b.option([]const u8, "c3c", "Path to the C3 compiler (c3c)") orelse "c3c";
    const c3 = b.addSystemCommand(&.{ c3c, "compile-test", "--test-quiet" });
    c3.addFileArg2(b.path(core_dir ++ "C3/fluxion_platform.c3"), .{ .make_absolute = true });
    c3.addFileArg2(b.path(test_dir ++ "fluxion_platform_test.c3"), .{ .make_absolute = true });
    for ([_]*std.Build.Step.Compile{ static, dyn }) |lib| {
        c3.addArg("-l");
        c3.addFileArg2(lib.getEmittedBin(), .{ .make_absolute = true });
    }
    for (systemLibraries(target)) |lib| c3.addArgs(&.{ "-l", lib });
    c3.addArg("--obj-out");
    _ = c3.addOutputDirectoryArg2("c3-obj", .{ .make_absolute = true });
    c3.addArg("-o");
    _ = c3.addOutputFileArg2("fluxion-platform-c3-tests", .{ .make_absolute = true });
    const c3_scratch = b.addWriteFiles();
    _ = c3_scratch.add("README", "c3c working directory");
    c3.setCwd(c3_scratch.getDirectory());
    b.step("test-c3", "Run the C3 module's tests").dependOn(&c3.step);

    // zig build test-managed: the C# layer against the shared library.
    const dotnet = b.option([]const u8, "dotnet", "Path to the .NET SDK's dotnet") orelse "dotnet";
    const managed = b.addSystemCommand(&.{ dotnet, "run", "--project" });
    managed.addFileArg(b.path(test_dir ++ "Fluxion.Platform.Tests/Fluxion.Platform.Tests.csproj"));
    managed.addArgs(&.{ "--configuration", "Release" });
    managed.addDirectoryArg2(shared.getEmittedBin().dirname(), .{ .prefix = "--property:FluxionPlatformNativeDir=", .make_absolute = true });
    b.step("test-managed", "Run the C# layer's tests (.NET 10)").dependOn(&managed.step);
}

/// What the core links on this system, besides libc.
fn systemLibraries(target: std.Build.ResolvedTarget) []const []const u8 {
    return switch (target.result.os.tag) {
        .windows => &.{ "user32", "gdi32", "imm32", "shell32", "advapi32" },
        else => if (target.result.abi.isAndroid()) &.{"android"} else &.{},
    };
}

/// The headers the core and everything over it include: its own, the Fluxion
/// Foundation's, and fluxion-dyn's, which loads what the system may not have.
fn includes(b: *std.Build, m: *std.Build.Module) void {
    m.addIncludePath(b.path(core_dir));
    m.addIncludePath(b.path(impl_dir));
    const foundation = b.dependency("fluxion_foundation", .{});
    m.addIncludePath(foundation.path("Code/Foundation/Basics"));
    m.addIncludePath(foundation.path("Code/Foundation/Testing"));
    m.addIncludePath(b.dependency("fluxion_dyn", .{}).path("Code/Foundation/System"));
}

/// fluxion-dyn's static library, built here for this target: a program
/// linking the static core links this beside it, and the shared core has it inside.
fn dynLibrary(b: *std.Build, target: std.Build.ResolvedTarget, optimize: std.lang.Optimize) *std.Build.Step.Compile {
    const m = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true, .pic = true });
    includes(b, m);
    m.addCSourceFile(.{ .file = b.dependency("fluxion_dyn", .{}).path("Code/Foundation/System/Implementation/fluxion_dyn.c"), .flags = c_flags });
    return b.addLibrary(.{ .name = "fluxion_dyn_static", .linkage = .static, .root_module = m });
}

fn coreLibrary(
    b: *std.Build,
    target: std.Build.ResolvedTarget,
    optimize: std.lang.Optimize,
    name: []const u8,
    linkage: std.builtin.LinkMode,
    dyn: *std.Build.Step.Compile,
) *std.Build.Step.Compile {
    const m = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true, .pic = true });
    includes(b, m);
    const flags = if (linkage == .dynamic) c_shared_flags else c_flags;
    m.addCSourceFiles(.{ .root = b.path(impl_dir), .files = common_sources, .flags = flags });
    const os = target.result.os.tag;
    if (os == .windows) m.addCSourceFiles(.{ .root = b.path(impl_dir), .files = win_sources, .flags = flags });
    const web = target.result.cpu.arch.isWasm();
    if (os == .linux) m.addCSourceFiles(.{ .root = b.path(impl_dir), .files = posix_sources ++ egl_sources, .flags = flags });
    // The page says its culture itself, so the web takes the files half alone.
    if (web) m.addCSourceFiles(.{ .root = b.path(impl_dir), .files = posix_sources[0..1] ++ sandbox_sources ++ web_sources, .flags = flags });
    if (target.result.abi.isAndroid()) m.addCSourceFiles(.{ .root = b.path(impl_dir), .files = sandbox_sources, .flags = flags });
    if (target.result.abi.isAndroid()) m.addCSourceFiles(.{ .root = b.path(impl_dir), .files = android_sources, .flags = flags });
    if (os == .linux and !target.result.abi.isAndroid()) {
        for ([_][]const []const u8{ linux_sources, x11_sources, wayland_sources }) |files|
            m.addCSourceFiles(.{ .root = b.path(impl_dir), .files = files, .flags = flags });
    }
    for (systemLibraries(target)) |sys| m.linkSystemLibrary(sys, .{});
    m.linkLibrary(dyn);
    const lib = b.addLibrary(.{ .name = name, .linkage = linkage, .root_module = m });
    // Its stack probes (__chkstk_ms on Windows) come from compiler-rt, which a
    // C3 or C program linking this library does not otherwise have.
    if (linkage == .static) lib.bundle_compiler_rt = true;
    lib.installHeader(b.path(core_dir ++ "fluxion_platform.h"), "fluxion_platform.h");
    lib.installHeader(b.dependency("fluxion_foundation", .{}).path("Code/Foundation/Basics/fluxion_basics.h"), "fluxion_basics.h");
    return lib;
}

/// The activity as an APK's classes.dex, through javac and d8.
fn addAndroidDex(b: *std.Build, source: std.Build.LazyPath) void {
    const step = b.step("android-dex", "FluxionActivity as zig-out/android/classes.dex, for an APK (needs a JDK and the Android SDK)");
    const sdk = b.option([]const u8, "android-sdk", "The Android SDK, for android-dex (default: ANDROID_HOME, then ANDROID_SDK_ROOT)") orelse
        b.graph.environ_map.get("ANDROID_HOME") orelse
        b.graph.environ_map.get("ANDROID_SDK_ROOT") orelse {
        step.dependOn(&b.addFail("android-dex needs the Android SDK: -Dandroid-sdk=<path>, or ANDROID_HOME").step);
        return;
    };
    const platform_version = b.option([]const u8, "android-platform", "The SDK platform android-dex compiles against") orelse "android-35";
    const build_tools = b.option([]const u8, "android-build-tools", "The SDK build-tools version android-dex takes d8 from") orelse "36.0.0";
    const android_jar = b.pathJoin(&.{ sdk, "platforms", platform_version, "android.jar" });
    const d8 = b.pathJoin(&.{ sdk, "build-tools", build_tools, if (@import("builtin").target.os.tag == .windows) "d8.bat" else "d8" });

    const javac = b.addSystemCommand(&.{ "javac", "--release", "11", "-classpath", android_jar, "-d" });
    const classes = javac.addOutputDirectoryArg2("classes", .{});
    javac.addFileArg2(source, .{});

    // One class file, because the Java has lambdas and no inner classes: `d8`
    // takes files and not directories, and so knows this one by name.
    const dex = b.addSystemCommand(&.{ d8, "--release", "--min-api", "29", "--lib", android_jar, "--output" });
    const out = dex.addOutputDirectoryArg2("dex", .{});
    dex.addFileArg2(classes.path(b, "dev/fluxion/platform/FluxionActivity.class"), .{});

    step.dependOn(&b.addInstallFile(out.path(b, "classes.dex"), "android/classes.dex").step);
}

/// The oldest processor the library runs on, stated so that it does not depend
/// on the building computer's own: x86-64-v3 (AVX2 and FMA), as the games
/// compiled ahead of time are for. `-Dcpu` names another. A computer of another
/// kind builds for itself.
fn oldestProcessor(b: *std.Build) std.Target.Query {
    if (b.graph.host.result.cpu.arch != .x86_64) return .{};
    return .{ .cpu_model = .{ .explicit = &std.Target.x86.cpu.x86_64_v3 } };
}
