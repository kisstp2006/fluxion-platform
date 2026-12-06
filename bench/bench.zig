// SPDX-License-Identifier: BSL-1.0

//! The event loop timed, on a hidden window: what a frame pays to pump, how
//! long a wake takes to arrive, how close a timed wait comes to its time,
//! and a few window and system calls a frame or a tool makes.
//!
//!   zig build bench                          timings, printed
//!   zig build bench -- --out platform.json   and written as fluxion-bench-v1
//!   zig build bench -- --only pump           only the cases whose name has it
//!   zig build bench -- --rounds 15           more rounds (at most 64)
//!
//! Every round repeats the operation until it has taken at least 30 ms;
//! the numbers are per operation. Nothing is shown and nothing asks for the
//! person at the machine: the window is never made visible, the clipboard is
//! only asked whether it holds text (never written, never read out), and no
//! dialog is opened. A machine without a windowing system says so and
//! writes no results.

const std = @import("std");
const builtin = @import("builtin");
const platform = @import("fluxion_platform");

const Allocator = std.mem.Allocator;
const Io = std.Io;

const lib_name = "platform";
const min_round_ns: u64 = 30 * std.time.ns_per_ms;

/// How long a wait for a wake is allowed before it is counted as not woken.
const wake_timeout_ms = 20;

pub fn main(init: std.process.Init) !void {
    const gpa = init.gpa;
    const io = init.io;
    const arena = init.arena.allocator();
    const args = try init.minimal.args.toSlice(arena);

    var out_path: ?[]const u8 = null;
    var rounds: usize = 9;
    var only: ?[]const u8 = null;
    var i: usize = 1;
    while (i < args.len) : (i += 1) {
        const a = args[i];
        const value = if (i + 1 < args.len) args[i + 1] else "";
        if (std.mem.eql(u8, a, "--out")) {
            out_path = value;
            i += 1;
        } else if (std.mem.eql(u8, a, "--only")) {
            only = value;
            i += 1;
        } else if (std.mem.eql(u8, a, "--rounds")) {
            rounds = std.math.clamp(try std.fmt.parseInt(usize, value, 10), 1, 64);
            i += 1;
        } else if (std.mem.eql(u8, a, "--quick")) {
            rounds = 5;
        } else {
            std.debug.print("unknown argument: {s}\n", .{a});
            return error.BadArgument;
        }
    }

    var stdout_buffer: [4096]u8 = undefined;
    var stdout: Io.File.Writer = .init(.stdout(), io, &stdout_buffer);
    const out = &stdout.interface;
    defer out.flush() catch {};

    // Stays where it is: windows point back at it.
    var ctx = platform.Context.init(gpa, .{}) catch |err| {
        try out.print("no windowing system here ({t}): nothing to time\n", .{err});
        return;
    };
    defer ctx.deinit();
    const win = try ctx.createWindow(.{ .title = "fluxion-platform-bench", .width = 640, .height = 360, .visible = false });
    defer win.destroy();
    // Whatever making it queued, out of the way before anything is timed.
    for (0..4) |_| try drainPump(&ctx);

    var results: std.ArrayList(Result) = .empty;
    try out.print("backend: {t}\n", .{ctx.backend()});
    try out.print("{s:<40}{s:>12}{s:>12}{s:>8}\n", .{ "case", "median", "p95", "spread" });

    // A frame's pump with nothing happening: the floor of the event loop.
    if (selected(only, "platform-pump-idle-hidden-window")) {
        var c: Pumping = .{ .ctx = &ctx };
        const t = try measure(io, gpa, rounds, &c, Pumping.run);
        try report(arena, out, &results, "platform-pump-idle-hidden-window", t, &.{
            .{ .key = "pumps_per_s", .value = perSecond(t.ns_median, 1) },
        });
    }

    // A wake posted on the loop's own thread, then waited for.
    if (selected(only, "platform-post-then-wait-same-thread")) {
        var c: SameThreadWake = .{ .ctx = &ctx, .io = io };
        const t = try measure(io, gpa, rounds, &c, SameThreadWake.run);
        try report(arena, out, &results, "platform-post-then-wait-same-thread", t, &.{
            .{ .key = "latency_us", .value = nsToUs(t.ns_median) },
            .{ .key = "woken_pct", .value = c.wokenPct() },
        });
    }

    // A wake posted from another thread while the loop waits: what a worker
    // finishing costs the frame that waits for it. `woken_pct` below 100
    // means some waits ran to their timeout instead.
    if (selected(only, "platform-post-from-thread-wake")) {
        var c: CrossThreadWake = .{ .ctx = &ctx, .io = io };
        const poster = try std.Thread.spawn(.{}, CrossThreadWake.poster, .{&c});
        const t = measure(io, gpa, rounds, &c, CrossThreadWake.run);
        c.stop.store(true, .release);
        poster.join();
        const timing = try t;
        try report(arena, out, &results, "platform-post-from-thread-wake", timing, &.{
            .{ .key = "latency_us", .value = nsToUs(timing.ns_median) },
            .{ .key = "woken_pct", .value = c.wokenPct() },
            .{ .key = "timeout_ms", .value = wake_timeout_ms },
        });
    }

    // A timed wait with nothing to wake it: how far past its time it ends.
    inline for (.{ 0, 1, 4 }) |timeout_ms| {
        const name = std.fmt.comptimePrint("platform-pumpwait-timeout-{d}ms", .{timeout_ms});
        if (selected(only, name)) {
            var c: TimedWait = .{ .ctx = &ctx, .timeout_ms = timeout_ms };
            const t = try measure(io, gpa, rounds, &c, TimedWait.run);
            const late = @as(f64, @floatFromInt(t.ns_median)) - timeout_ms * 1e6;
            try report(arena, out, &results, name, t, &.{
                .{ .key = "asked_us", .value = timeout_ms * 1000 },
                .{ .key = "oversleep_us", .value = late / 1000 },
            });
        }
    }

    // A resize the program asks for, until its event comes back out of the
    // queue: a round trip through the window system and the pump.
    if (selected(only, "platform-resize-event-roundtrip")) {
        var c: ResizeRoundTrip = .{ .ctx = &ctx, .win = win };
        const t = try measure(io, gpa, rounds, &c, ResizeRoundTrip.run);
        try report(arena, out, &results, "platform-resize-event-roundtrip", t, &.{
            .{ .key = "latency_us", .value = nsToUs(t.ns_median) },
            .{ .key = "pumps_per_resize", .value = c.pumpsPerResize() },
        });
    }

    if (selected(only, "platform-window-set-title")) {
        var c: Titling = .{ .win = win };
        const t = try measure(io, gpa, rounds, &c, Titling.run);
        try report(arena, out, &results, "platform-window-set-title", t, &.{});
    }

    // A hidden window made and closed, and the pump that clears up after it.
    if (selected(only, "platform-window-create-destroy-hidden")) {
        var c: CreateDestroy = .{ .ctx = &ctx };
        const t = try measure(io, gpa, rounds, &c, CreateDestroy.run);
        try report(arena, out, &results, "platform-window-create-destroy-hidden", t, &.{
            .{ .key = "windows_per_s", .value = perSecond(t.ns_median, 1) },
        });
    }

    if (selected(only, "platform-monitors-refresh")) {
        var c: Monitors = .{ .ctx = &ctx };
        const t = try measure(io, gpa, rounds, &c, Monitors.run);
        try report(arena, out, &results, "platform-monitors-refresh", t, &.{
            .{ .key = "monitors", .value = @floatFromInt(ctx.monitors().len) },
        });
    }

    // Asked only whether it holds text: never written, never read out.
    if (selected(only, "platform-clipboard-has-text")) {
        var c: ClipboardQuery = .{ .ctx = &ctx };
        const t = try measure(io, gpa, rounds, &c, ClipboardQuery.run);
        try report(arena, out, &results, "platform-clipboard-has-text", t, &.{});
    }

    if (out_path) |path| {
        try writeJson(gpa, io, path, rounds, ctx.backend(), results.items);
        try out.print("wrote {s}\n", .{path});
    }
}

fn selected(only: ?[]const u8, name: []const u8) bool {
    const o = only orelse return true;
    return std.mem.indexOf(u8, name, o) != null;
}

fn drainPump(ctx: *platform.Context) !void {
    try ctx.pump();
    while (ctx.poll()) |ev| std.mem.doNotOptimizeAway(ev);
}

// -------------------------------------------------------------------------
// The operations
// -------------------------------------------------------------------------

const Pumping = struct {
    ctx: *platform.Context,

    fn run(c: *Pumping) !void {
        try drainPump(c.ctx);
    }
};

/// Counts the waits that ended well before their timeout.
const WakeCount = struct {
    waits: u64 = 0,
    woken: u64 = 0,

    fn note(w: *WakeCount, ns: u64) void {
        w.waits += 1;
        if (ns < (wake_timeout_ms / 2) * std.time.ns_per_ms) w.woken += 1;
    }

    fn pct(w: WakeCount) f64 {
        if (w.waits == 0) return 0;
        return 100 * @as(f64, @floatFromInt(w.woken)) / @as(f64, @floatFromInt(w.waits));
    }
};

const SameThreadWake = struct {
    ctx: *platform.Context,
    io: Io,
    count: WakeCount = .{},

    fn run(c: *SameThreadWake) !void {
        const t = Io.Timestamp.now(c.io, .awake);
        c.ctx.post();
        try c.ctx.pumpWait(wake_timeout_ms);
        c.count.note(nanosSince(c.io, t));
        while (c.ctx.poll()) |ev| std.mem.doNotOptimizeAway(ev);
    }

    fn wokenPct(c: *const SameThreadWake) f64 {
        return c.count.pct();
    }
};

const CrossThreadWake = struct {
    ctx: *platform.Context,
    io: Io,
    /// Raised by the loop for each wake it wants; the poster answers each
    /// once.
    asked: std.atomic.Value(u64) = .init(0),
    stop: std.atomic.Value(bool) = .init(false),
    count: WakeCount = .{},

    fn poster(c: *CrossThreadWake) void {
        var answered: u64 = 0;
        while (!c.stop.load(.acquire)) {
            const asked = c.asked.load(.acquire);
            if (asked != answered) {
                answered = asked;
                c.ctx.post();
            } else std.atomic.spinLoopHint();
        }
    }

    fn run(c: *CrossThreadWake) !void {
        const t = Io.Timestamp.now(c.io, .awake);
        _ = c.asked.fetchAdd(1, .release);
        try c.ctx.pumpWait(wake_timeout_ms);
        c.count.note(nanosSince(c.io, t));
        while (c.ctx.poll()) |ev| std.mem.doNotOptimizeAway(ev);
    }

    fn wokenPct(c: *const CrossThreadWake) f64 {
        return c.count.pct();
    }
};

const TimedWait = struct {
    ctx: *platform.Context,
    timeout_ms: u32,

    fn run(c: *TimedWait) !void {
        try c.ctx.pumpWait(c.timeout_ms);
        while (c.ctx.poll()) |ev| std.mem.doNotOptimizeAway(ev);
    }
};

const ResizeRoundTrip = struct {
    ctx: *platform.Context,
    win: platform.Window,
    flip: bool = false,
    resizes: u64 = 0,
    pumps: u64 = 0,

    const max_pumps = 10_000;

    fn run(c: *ResizeRoundTrip) !void {
        c.flip = !c.flip;
        const width: u32 = if (c.flip) 641 else 640;
        try c.win.setSize(width, 360);
        var pumps: u64 = 0;
        while (pumps < max_pumps) {
            try c.ctx.pump();
            pumps += 1;
            var seen = false;
            while (c.ctx.poll()) |ev| switch (ev) {
                // Any resize: the event may be in other units than the
                // call, on a display that is scaled.
                .resize => seen = true,
                else => {},
            };
            if (seen) break;
        } else return error.ResizeNeverArrived;
        c.resizes += 1;
        c.pumps += pumps;
    }

    fn pumpsPerResize(c: *const ResizeRoundTrip) f64 {
        if (c.resizes == 0) return 0;
        return @as(f64, @floatFromInt(c.pumps)) / @as(f64, @floatFromInt(c.resizes));
    }
};

const Titling = struct {
    win: platform.Window,
    n: u32 = 0,

    fn run(c: *Titling) !void {
        c.n +%= 1;
        var buffer: [64]u8 = undefined;
        const title = try std.fmt.bufPrint(&buffer, "fluxion-platform-bench {d}", .{c.n % 1000});
        try c.win.setTitle(title);
    }
};

const CreateDestroy = struct {
    ctx: *platform.Context,

    fn run(c: *CreateDestroy) !void {
        const w = try c.ctx.createWindow(.{ .title = "fluxion-platform-bench-extra", .width = 320, .height = 200, .visible = false });
        w.destroy();
        try drainPump(c.ctx);
    }
};

const Monitors = struct {
    ctx: *platform.Context,

    fn run(c: *Monitors) !void {
        try c.ctx.refreshMonitors();
        std.mem.doNotOptimizeAway(c.ctx.monitor_list.items.len);
    }
};

const ClipboardQuery = struct {
    ctx: *platform.Context,

    fn run(c: *ClipboardQuery) !void {
        std.mem.doNotOptimizeAway(c.ctx.hasClipboardText());
    }
};

// -------------------------------------------------------------------------
// Timing and the fluxion-bench-v1 file
// -------------------------------------------------------------------------

const Timing = struct { ns_median: u64, ns_p95: u64, iters: u64 };

const Extra = struct { key: []const u8, value: f64 };

const Result = struct {
    case: []const u8,
    ns_median: u64,
    ns_p95: u64,
    iters: u64,
    extra: []const Extra,
};

fn nanosSince(io: Io, start: Io.Timestamp) u64 {
    const elapsed = start.durationTo(Io.Timestamp.now(io, .awake));
    return @intCast(@max(0, elapsed.nanoseconds));
}

/// Runs `op` once to warm up, finds how many runs make a round of at least
/// 30 ms, and times `rounds` such rounds; the figures are per run.
fn measure(io: Io, gpa: Allocator, rounds: usize, ctx: anytype, comptime op: fn (@TypeOf(ctx)) anyerror!void) !Timing {
    try op(ctx);

    var batch: u64 = 1;
    const per_op: u64 = while (true) {
        const t = Io.Timestamp.now(io, .awake);
        for (0..batch) |_| try op(ctx);
        const ns = nanosSince(io, t);
        if (ns >= 3 * std.time.ns_per_ms) break @max(1, ns / batch);
        batch *= if (ns < 100 * std.time.ns_per_us) 10 else 2;
    };
    const reps: u64 = @max(1, std.math.divCeil(u64, min_round_ns, per_op) catch unreachable);

    const samples = try gpa.alloc(u64, rounds);
    defer gpa.free(samples);
    for (samples) |*sample| {
        const t = Io.Timestamp.now(io, .awake);
        for (0..reps) |_| try op(ctx);
        sample.* = nanosSince(io, t) / reps;
    }
    std.mem.sort(u64, samples, {}, std.sort.asc(u64));
    const p95_index = @min(samples.len - 1, (samples.len * 95 + 99) / 100 - 1);
    return .{ .ns_median = samples[samples.len / 2], .ns_p95 = samples[p95_index], .iters = reps * rounds };
}

fn spreadPct(t: Timing) f64 {
    const median: f64 = @floatFromInt(@max(t.ns_median, 1));
    return 100.0 * @as(f64, @floatFromInt(t.ns_p95 - t.ns_median)) / median;
}

fn nsToUs(ns: u64) f64 {
    return @as(f64, @floatFromInt(ns)) / 1000.0;
}

/// How many of something an operation of `ns` does in a second.
fn perSecond(ns: u64, count: f64) f64 {
    return count * 1e9 / @as(f64, @floatFromInt(@max(ns, 1)));
}

fn report(arena: Allocator, out: *Io.Writer, results: *std.ArrayList(Result), case: []const u8, t: Timing, extra: []const Extra) !void {
    const all = try arena.alloc(Extra, extra.len + 1);
    all[0] = .{ .key = "spread_pct", .value = spreadPct(t) };
    @memcpy(all[1..], extra);
    try results.append(arena, .{ .case = case, .ns_median = t.ns_median, .ns_p95 = t.ns_p95, .iters = t.iters, .extra = all });
    try out.print("{s:<40}{d:>9.3} us{d:>9.3} us{d:>7.1}%", .{ case, nsToUs(t.ns_median), nsToUs(t.ns_p95), spreadPct(t) });
    for (extra) |e| try out.print("  {s}={d:.2}", .{ e.key, e.value });
    try out.writeAll("\n");
    try out.flush();
}

fn writeJson(gpa: Allocator, io: Io, path: []const u8, rounds: usize, backend: platform.Backend, results: []const Result) !void {
    var j: Io.Writer.Allocating = .init(gpa);
    defer j.deinit();
    const w = &j.writer;
    try w.print("{{\"schema\": \"fluxion-bench-v1\", \"lib\": \"{s}\", \"machine\": {{\"cpu\": \"{s}\", \"arch\": \"{s}\", \"os\": \"{s}\", \"backend\": \"{t}\"}}, \"optimize\": \"{s}\", \"rounds\": {d},\n \"results\": [\n", .{
        lib_name, builtin.cpu.model.name, @tagName(builtin.cpu.arch), @tagName(builtin.os.tag), backend, @tagName(builtin.mode), rounds,
    });
    for (results, 0..) |r, k| {
        try w.print("  {{\"lib\": \"{s}\", \"case\": \"{s}\", \"better\": \"lower\", \"ns_median\": {d}, \"ns_p95\": {d}, \"bytes\": 0, \"iters\": {d}, \"extra\": {{", .{
            lib_name, r.case, r.ns_median, r.ns_p95, r.iters,
        });
        for (r.extra, 0..) |e, n| try w.print("{s}\"{s}\": {d:.3}", .{ if (n == 0) "" else ", ", e.key, e.value });
        try w.print("}}}}{s}\n", .{if (k + 1 < results.len) "," else ""});
    }
    try w.writeAll(" ]}\n");
    try Io.Dir.cwd().writeFile(io, .{ .sub_path = path, .data = j.written() });
}
