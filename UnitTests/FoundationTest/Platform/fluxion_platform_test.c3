// SPDX-License-Identifier: MIT OR Apache-2.0
// The C3 module: names, the context with no windows, a hidden window on this
// machine's own, the system's folders and a culture. Run with
// `zig build test-c3 -Dc3c=<path>`.
module fluxion::platform::tests;
import fluxion::platform;
import std::core::test;

fn void abi() @test
{
	assert(platform::abi_version() == platform::ABI_VERSION);
	assert(platform::error_name(platform::Error.NOT_FOUND).len() > 0);
	assert(platform::key_name(platform::Key.A).str_view() == "a");
	platform::Backend[4] out;
	assert(platform::supported(&out).len >= 1);
}

fn void no_windows() @test
{
	platform::Context ctx = platform::create(platform::Backend.NONE)!!;
	defer ctx.destroy();
	assert(ctx.backend() == platform::Backend.NONE);
	ctx.pump()!!;
	platform::Event e;
	assert(!ctx.poll(&e));
	assert(@catch(ctx.create_window(&&platform::window_desc())));
	assert(ctx.should_close(42));
}

fn void a_hidden_window() @test
{
	platform::Context? made = platform::create();
	if (catch made) return; // no desktop here
	platform::Context ctx = made;
	defer ctx.destroy();
	platform::WindowDesc desc = platform::window_desc("c3");
	desc.visible = false;
	desc.width = 320;
	desc.height = 200;
	platform::Window w = ctx.create_window(&desc)!!;
	assert(ctx.alive(w) && ctx.window_count() == 1);
	ctx.set_title(w, "c3 again")!!;
	ctx.pump()!!;
	platform::Event e;
	while (ctx.poll(&e)) {}
	uint[2] size = ctx.size(w);
	assert(size[0] > 0 && size[1] > 0);
	assert(ctx.gamepads().len == platform::MAX_GAMEPADS);
	ctx.post();
	ctx.pump_wait(1000)!!;
	ctx.show_elsewhere(w, { .width = 800, .height = 600, .scale = 2 })!!;
	platform::Elsewhere there;
	assert(ctx.is_elsewhere(w, &there) && there.width == 800 && ctx.size(w)[0] == 400);
	platform::Event typed = { .kind = platform::EventKind.CHAR };
	ctx.send(w, &typed)!!;
	ctx.show_itself(w)!!;
	assert(!ctx.is_elsewhere(w));
	ctx.destroy_window(w);
	assert(!ctx.alive(w));
}

fn void places() @test
{
	char[1024] buf;
	String home = platform::folder_path(platform::Folder.HOME, &buf)!!;
	assert(home.len > 1);
	assert(@catch(platform::trash("fluxion-platform-no-such-file.txt")) == platform::NOT_FOUND);
	char[2] tiny;
	assert(@catch(platform::folder_path(platform::Folder.HOME, &tiny)) == platform::OUT_OF_MEMORY);
}

fn void culture() @test
{
	platform::Culture en = platform::english()!!;
	defer en.close();
	assert(en.month(9).str_view() == "September");
	assert(en.weekday(7, platform::Width.ABBREVIATED).str_view() == "Sun");
	char[64] buf;
	assert(en.relative(-1, platform::TimeUnit.DAYS, &buf) == "yesterday");
	assert(en.amount(5, platform::TimeUnit.MINUTES, &buf) == "5 minutes");
	ZString[2] items = { "1 hour", "5 minutes" };
	assert(en.list(&items, &buf) == "1 hour, 5 minutes");
	assert(en.plural(1) == platform::Plural.ONE);

	char[platform::MAX_TAG] tag;
	assert(platform::user_locale(&tag).len >= 2);
	int offset = platform::utc_offset(1790358125000);
	assert(offset >= -14 * 3600 && offset <= 14 * 3600);
	platform::Culture hu = platform::culture("hu-HU")!!;
	defer hu.close();
	if (hu.from_system()) assert(hu.month(9).str_view() == "szeptember");
}
