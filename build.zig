// SPDX-License-Identifier: BSL-1.0

const std = @import("std");

pub fn build(b: *std.Build) void {
    const target = b.standardTargetOptions(.{});
    const optimize = b.standardOptimizeOption(.{});

    // fluxion-dyn: opening a shared library at run time and binding a struct of
    // entry points. Every backend here is loaded that way - `user32.dll`,
    // `libX11.so.6`, `libwayland-client.so.0`, `libandroid.so` - so that one
    // binary runs on a machine that has only some of them.
    const dyn = b.dependency("fluxion_dyn", .{
        .target = target,
        .optimize = optimize,
    });

    // Every POSIX backend needs libc: the wake pipe and `poll` come from it, and
    // so does the `dlopen` that finds `libX11`, `libwayland-client` or
    // `libandroid` in the first place. A Windows build links nothing extra -
    // there `user32.dll` is reached through the system loader.
    const needs_libc = switch (target.result.os.tag) {
        .linux, .freebsd, .netbsd, .openbsd, .dragonfly, .illumos => true,
        else => false,
    };

    // The importable module. Consumers do:
    //   const platform = @import("fluxion_platform");
    const mod = b.addModule("fluxion_platform", .{
        .root_source_file = b.path("src/root.zig"),
        .target = target,
        .optimize = optimize,
        .link_libc = if (needs_libc) true else null,
        .imports = &.{
            .{ .name = "fluxion_dyn", .module = dyn.module("fluxion_dyn") },
        },
    });

    // The other half of the web backend: the JavaScript every page needs beside
    // the module. Named, so that a program building for the browser installs
    // it with
    //   b.addInstallFile(fluxion.namedLazyPath("fluxion-platform.js"), "web/fluxion-platform.js");
    // rather than reaching into this package's source tree by path.
    const web_glue = b.path("src/backend/web.js");
    b.addNamedLazyPath("fluxion-platform.js", web_glue);

    // The one piece of Java: the activity an Android app names in its
    // manifest to have a file dialog. Named like the glue, for an app's own
    // build to compile; `zig build android-dex` does it here.
    const activity_java = b.path("src/backend/android/FluxionActivity.java");
    b.addNamedLazyPath("FluxionActivity.java", activity_java);
    addAndroidDex(b, activity_java);

    // zig build test
    const tests = b.addTest(.{
        .name = "fluxion-platform-tests",
        .root_module = mod,
    });
    const run_tests = b.addRunArtifact(tests);
    const test_step = b.step("test", "Run the library test suite");
    test_step.dependOn(&run_tests.step);

    // zig build bench [-- --out platform.json]: the event loop timed on a
    // hidden window. Always optimised: a debug build's timings say nothing,
    // so the library and fluxion-dyn are built again for it, optimised too.
    const bench_optimize: @TypeOf(optimize) = if (optimize == .debug) .fast else optimize;
    const bench_dyn = b.dependency("fluxion_dyn", .{ .target = target, .optimize = bench_optimize });
    const bench_lib = b.createModule(.{
        .root_source_file = b.path("src/root.zig"),
        .target = target,
        .optimize = bench_optimize,
        .link_libc = if (needs_libc) true else null,
        .imports = &.{.{ .name = "fluxion_dyn", .module = bench_dyn.module("fluxion_dyn") }},
    });
    const bench_mod = b.createModule(.{
        .root_source_file = b.path("bench/bench.zig"),
        .target = target,
        .optimize = bench_optimize,
        .imports = &.{.{ .name = "fluxion_platform", .module = bench_lib }},
    });
    const bench = b.addExecutable(.{ .name = "fluxion-platform-bench", .root_module = bench_mod });
    const run_bench = b.addRunArtifact(bench);
    run_bench.addPassthruArgs();
    b.step("bench", "Time the event loop, timers and window calls on a hidden window").dependOn(&run_bench.step);

    // The tests above run on this machine, where the web backend talks to its
    // stub and never to `web_imports.zig` - the whole point of that file is
    // that it exists for one target. So the suite also *builds* the library for
    // that target, through every vtable entry, without running anything.
    //
    // That is not a formality. Compiling for the browser is what analyses the
    // imports, and analysing them is what runs `web.verify`, which is what
    // proves the stub the tests just used has the same signatures the page
    // will be handed. A mismatch is a compile error here rather than an
    // argument quietly coerced in somebody's tab.
    // A browser build is freestanding, or WASI, whose calls the page's glue
    // answers - which is how `std.Io` reads files there. Both are checked.
    const wasm_target = b.resolveTargetQuery(.{
        .cpu_arch = .wasm32,
        .os_tag = .freestanding,
    });
    const wasi_target = b.resolveTargetQuery(.{
        .cpu_arch = .wasm32,
        .os_tag = .wasi,
    });
    const wasm_mod = webModule(b, wasm_target, optimize);
    const wasi_mod = webModule(b, wasi_target, optimize);
    for ([_]struct { name: []const u8, module: *std.Build.Module, target: std.Build.ResolvedTarget, files: bool }{
        .{ .name = "fluxion-platform-wasm-check", .module = wasm_mod, .target = wasm_target, .files = false },
        .{ .name = "fluxion-platform-wasi-check", .module = wasi_mod, .target = wasi_target, .files = true },
    }) |check| {
        const wasm_check = b.addExecutable(.{
            .name = check.name,
            .root_module = b.createModule(.{
                .root_source_file = b.addWriteFiles().add("wasm_check.zig", b.fmt(
                    \\//! The library as a browser build sees it. Nothing calls this: that
                    \\//! it compiles, imports and all, is the test.
                    \\const std = @import("std");
                    \\const platform = @import("fluxion_platform");
                    \\
                    \\pub const std_options: std.Options = .{{ .logFn = platform.web.logFn }};
                    \\pub const panic = platform.web.panic;
                    \\
                    \\export fn check() void {{
                    \\    var ctx = platform.Context.init(std.heap.wasm_allocator, .{{}}) catch return;
                    \\    defer ctx.deinit();
                    \\    const win = ctx.createWindow(.{{}}) catch return;
                    \\    defer win.destroy();
                    \\    ctx.pump() catch {{}};
                    \\    if (platform.web.droppedFile(&ctx, 0, std.heap.wasm_allocator)) |bytes| {{
                    \\        std.log.info("{{d}} dropped bytes", .{{bytes.len}});
                    \\        std.heap.wasm_allocator.free(bytes);
                    \\    }} else |_| {{}}
                    \\    _ = ctx.openFileDialog(.{{ .window = win, .multiple = true }}) catch {{}};
                    \\    if (ctx.chosenFile(0, std.heap.wasm_allocator)) |bytes| {{
                    \\        std.heap.wasm_allocator.free(bytes);
                    \\    }} else |_| {{}}
                    \\}}
                    \\{s}
                , .{if (check.files)
                    \\
                    \\/// The page's folders and fonts, through `std.Io` under WASI.
                    \\export fn files() void {
                    \\    var threaded: std.Io.Threaded = .init_single_threaded;
                    \\    const io = threaded.io();
                    \\    const user = platform.folders.path(std.heap.wasm_allocator, io, .data) catch return;
                    \\    std.heap.wasm_allocator.free(user);
                    \\    const face = platform.fonts.systemUi(std.heap.wasm_allocator, io) catch return;
                    \\    face.deinit(std.heap.wasm_allocator);
                    \\    var tag: [platform.culture.max_tag]u8 = undefined;
                    \\    var zone: [64]u8 = undefined;
                    \\    std.log.info("{s} {s} {d}", .{ platform.culture.userLocale(&tag), platform.culture.timeZoneName(&zone), platform.culture.utcOffset(0) });
                    \\}
                    \\
                else
                    ""})),
                .target = check.target,
                .optimize = optimize,
                .imports = &.{.{ .name = "fluxion_platform", .module = check.module }},
            }),
        });
        wasm_check.entry = .disabled;
        wasm_check.rdynamic = true;
        test_step.dependOn(&wasm_check.step);
    }

    // zig build docs -> zig-out/docs
    const docs_lib = b.addLibrary(.{
        .name = "fluxion-platform",
        .root_module = mod,
    });
    const install_docs = b.addInstallDirectory(.{
        .source_dir = docs_lib.getEmittedDocs(),
        .install_dir = .prefix,
        .install_subdir = "docs",
    });
    const docs_step = b.step("docs", "Generate API documentation into zig-out/docs");
    docs_step.dependOn(&install_docs.step);
}

/// `FluxionActivity` as `zig-out/android/classes.dex`, with the JDK's `javac`
/// and the SDK's `d8`. Only when asked for: nothing else here needs Java.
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

/// The library, built for a browser target.
fn webModule(b: *std.Build, target: std.Build.ResolvedTarget, optimize: std.lang.Optimize) *std.Build.Module {
    return b.createModule(.{
        .root_source_file = b.path("src/root.zig"),
        .target = target,
        .optimize = optimize,
        .imports = &.{
            .{ .name = "fluxion_dyn", .module = b.dependency("fluxion_dyn", .{
                .target = target,
                .optimize = optimize,
            }).module("fluxion_dyn") },
        },
    });
}
