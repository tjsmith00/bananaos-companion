// The app's tile on the Apps shelf. The companion has nothing to play by itself, so its screen says how to use it: on the
// top screen whether what it needs is on, on the bottom one the games on the card it knows.
//   companion --home                              on the panels, till B, Back or SIGTERM
//   companion --home-picture <out> <w>x<h>        both screens as <out>-top.ppm and <out>-bot.ppm (tests, the Store)
#include "app.h"
#include "input.h"
#include "kms.h"
#include "nds/pages.h"
#include "soft.h"
#include <atomic>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <mutex>
#include <poll.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

using namespace banana;

static Display display;		// (opened by homeScale: the panel's size is what the fonts are made for)
static int W = 640, H = 480;

float homeScale(int argc, char** argv)
{
	if (!strcmp(argv[1], "--home-picture"))
	{
		if (argc < 4 || sscanf(argv[3], "%dx%d", &W, &H) != 2 || W < 320 || H < 240 || W > 4096 || H > 4096) { fprintf(stderr, "companion: --home-picture <out> <w>x<h>\n"); _exit(2); }
		return W / 640.0f;
	}
	std::string err;
	if (!display.open(env("BANANA_TOP", "DSI-2"), err)) { fprintf(stderr, "companion: no screens: %s\n", err.c_str()); _exit(1); }
	W = display.width(); H = display.height();
	return W / 640.0f;
}

// the games in a system's folder the companion takes, folders in it too
static void look(const std::string& dir, bool ds, int depth, const std::atomic<bool>& stop, const std::function<void(const std::string&)>& found)
{
	std::vector<std::string> names;
	if (DIR* d = opendir(dir.c_str()))
	{
		while (dirent* e = readdir(d)) if (e->d_name[0] != '.') names.push_back(e->d_name);
		closedir(d);
	}
	std::sort(names.begin(), names.end());
	for (auto& n : names)
	{
		if (stop) return;
		const std::string p = dir + "/" + n;
		struct stat st;
		if (stat(p.c_str(), &st) != 0) continue;
		if (S_ISDIR(st.st_mode)) { if (depth > 0) look(p, ds, depth - 1, stop, found); continue; }
		std::string ext = n.rfind('.') == std::string::npos ? "" : n.substr(n.rfind('.') + 1);
		for (auto& c : ext) c = (char)tolower((unsigned char)c);
		if (ext != "zip" && ext != "7z" && ext != (ds ? "nds" : "gba")) continue;
		if (takes(ds ? "nds" : "gba", p)) found(n.substr(0, n.size() - ext.size() - 1));
	}
}

static std::vector<nds::HomeInfo::Check> checks(const std::string& data)
{
	std::vector<nds::HomeInfo::Check> v;
	// (BananaOS tells what it starts: from the first one that starts companion apps on)
	const bool can = !env("BANANA_COMPANION_API").empty(), on = can && switchedOn();
	const bool panel = setting(data, "retroarch_panel", "panel") == "panel", bds = setting(data, "nds_emulator", "superdrastic") == "bananads";
	if (!can) v.push_back({ "Companion", "Not in this BananaOS", "This BananaOS can't start a companion app beside a game yet. Update BananaOS.", false });
	else v.push_back({ "Companion", on ? "On" : "Off", on ? "BananaOS starts it with the games on the bottom screen's list." :
		"Your games start without it. BananaOS's own companion shows instead, if it is on in Settings.", on });
	v.push_back({ "Game Boy Advance", !panel ? "Second screen is off" : on ? "Ready" : "Off", panel ? "Its pages are on the second screen. Menu, or the icon in the corner, switches to the game's own menu." :
		"Turn it on: Settings > Other systems > Second screen.", on && panel });
	v.push_back({ "Nintendo DS", !bds ? "Needs BananaDS" : on ? "Ready" : "Off", bds ? "Tap the icon in the bottom screen's corner to open its pages, and Back to game to close them." :
		"Choose BananaDS as the Nintendo DS emulator in Settings.", on && bds });
	return v;
}

static bool ppm(const std::string& path, const uint32_t* p)
{
	std::ofstream f(path, std::ios::binary);
	f << "P6 " << W << " " << H << " 255\n";
	for (int i = 0; i < W * H; i++) { const char c[3] = { (char)(p[i] >> 16), (char)(p[i] >> 8), (char)p[i] }; f.write(c, 3); }
	return (bool)f;
}

int runHome(int argc, char** argv, const std::string& data, const std::string& assets, bool light)
{
	const bool picture = !strcmp(argv[1], "--home-picture");
	SoftBackend be(W, H);
	nds::Pages top(&be, 0, W, H, assets, light), bottom(&be, 1, W, H, assets, light);
	nds::HomeInfo info;
	info.version = COMPANION_VERSION;
	const char* const NOTE = "Opens by itself with your Pokémon games.";
	auto state = [&](const char* note) { info.on = switchedOn(); info.note = note; info.checks = checks(data); };
	state(NOTE);
	info.looking = true;
	std::mutex m;
	std::vector<nds::HomeInfo::Game> games;
	std::atomic<bool> stop{ false }, looked{ false };
	std::atomic<int> count{ 0 };
	const std::string roms = env("BANANA_ROMS", "/data/roms");
	std::thread finder([&]
	{
		for (const bool ds : { false, true })
			look(roms + (ds ? "/nds" : "/gba"), ds, 3, stop, [&](const std::string& n) { std::lock_guard<std::mutex> l(m); games.push_back({ n, ds }); count++; });
		looked = true;
	});
	int have = -1;
	bool done = false, dirty = true;
	auto fresh = [&]
	{
		const bool d = looked;
		if (count == have && d == !info.looking) return;
		std::lock_guard<std::mutex> l(m);
		info.games = games;
		have = (int)games.size();
		info.looking = !d;
		dirty = true;
	};
	auto draw = [&]
	{
		be.beginScreen(0); top.drawHome(info, true); be.endScreen();
		be.beginScreen(1); bottom.drawHome(info, false); be.endScreen();
	};
	if (picture)
	{
		finder.join();
		fresh();
		draw();
		return ppm(std::string(argv[2]) + "-top.ppm", be.pixels(0)) && ppm(std::string(argv[2]) + "-bot.ppm", be.pixels(1)) ? 0 : 1;
	}
	(void)argc;

	const float s = W / 640.0f;
	Input input;
	const std::string touch = env("BANANA_BOTTOM_TOUCH", "fe5e0000.i2c");
	input.open(touch, W, H);
	int held = 0;			// up or down held: repeats
	double heldAt = 0;
	float grabY = -1, grabScroll = 0;
	auto onSwitch = [](float y) { return y >= nds::HomeInfo::SWITCH_Y && y < nds::HomeInfo::SWITCH_Y + nds::HomeInfo::SWITCH_H; };
	auto scroll = [&](float to)
	{
		to = std::max(0.0f, std::min(info.scrollMax(), to));
		if (to != info.scroll) { info.scroll = to; dirty = true; }
	};
	auto toggle = [&] { state(setSwitch(!info.on) ? NOTE : "That couldn't be kept: is the card full, or read-only?"); dirty = true; };
	auto ms = [] { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; };
	while (!done && !gameOver)
	{
		fresh();
		if (dirty && !display.flipPending())
		{
			draw();
			const uint32_t* const px[2] = { be.pixels(0), be.pixels(1) };
			const Damage dm[2] = { be.takeDamage(0), be.takeDamage(1) };
			display.present(px, dm);
			dirty = false;
		}
		if (input.rescanDue()) input.open(touch, W, H);
		int fd[32];
		pollfd p[33] = { { display.pollFd(), POLLIN, 0 } };
		const int n = input.fds(fd, 32);
		for (int i = 0; i < n; i++) p[i + 1] = { fd[i], POLLIN, 0 };
		if (poll(p, (nfds_t)n + 1, held ? 16 : info.looking ? 100 : 1000) > 0)
		{
			if (p[0].revents & POLLIN) display.handleEvents();
			for (int i = 1; i <= n; i++)
				if (p[i].revents) input.read(p[i].fd, [&](const InputEvent& e)
				{
					const float x = e.x / s, y = e.y / s;
					switch (e.type)
					{
					case InputEvent::PRESS:
						if (e.key == Key::A) toggle();
						else if (e.key == Key::B || e.key == Key::START) done = true;
						else if (e.key == Key::UP || e.key == Key::DOWN) { held = e.key == Key::UP ? -1 : 1; heldAt = ms(); scroll(info.scroll + held * nds::HomeInfo::ROW); }
						else if (e.key == Key::L || e.key == Key::LEFT) scroll(info.scroll - nds::HomeInfo::LIST_H);
						else if (e.key == Key::R || e.key == Key::RIGHT) scroll(info.scroll + nds::HomeInfo::LIST_H);
						break;
					case InputEvent::RELEASE: if (e.key == Key::UP || e.key == Key::DOWN) held = 0; break;
					case InputEvent::TOUCH_DOWN: if (e.screen == 1) { grabY = y; grabScroll = info.scroll; } break;
					case InputEvent::TOUCH_MOVE: if (e.screen == 1 && grabY >= nds::HomeInfo::LIST_Y) scroll(grabScroll + grabY - y); break;
					case InputEvent::TOUCH_UP:
						if (e.screen == 1 && grabY >= 0 && grabY < 56 && x >= 505 && y < 56) done = true;
						else if (e.screen == 1 && onSwitch(grabY) && onSwitch(y)) toggle();
						grabY = -1;
						break;
					}
				});
		}
		if (held && ms() - heldAt > 350) scroll(info.scroll + held * 8);
	}
	stop = true;
	finder.join();
	return 0;
}
