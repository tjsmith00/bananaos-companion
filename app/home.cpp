// The app's tile on the Apps shelf. The companion has nothing to play by itself, so its screen says how to use it: on the
// top screen whether what it needs is on, on the bottom one its switches and the games on the card it knows.
//   companion --home                              on the panels, till B, Back or SIGTERM
//   companion --home-picture <out> <w>x<h>        both screens as <out>-top.ppm and <out>-bot.ppm (tests, the Store);
//                                                 a number after it: the setting picked
#include "app.h"
#include "input.h"
#include "kms.h"
#include "nds/pages.h"
#include "soft.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <functional>
#include <map>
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

// what the companion has for each game on the card, kept from one opening to the next: opening every zip for its header
// takes seconds. A file is looked at again when its size or time changed, all of them when the app or the game files did
struct Known
{
	struct E { long long size = 0, time = 0; Kind kind = Kind::NONE; };
	std::map<std::string, E> was, now;
	std::string path, stamp;

	void open(const std::string& data)
	{
		auto age = [](const std::string& p) { struct stat st; return stat(p.c_str(), &st) ? std::string("-") : std::to_string((long long)st.st_mtime) + "/" + std::to_string((long long)st.st_size); };
		path = data + "/cache/companion-games.tsv";
		stamp = std::string("companion ") + COMPANION_VERSION + " " + age(gamesDir() + "/index.tsv") + " " + age(CARD_GAMES);
		std::ifstream f(path);
		std::string l;
		if (!std::getline(f, l) || l != stamp) return;
		while (std::getline(f, l))
		{
			E e; int k = 0, at = 0;
			if (sscanf(l.c_str(), "%lld\t%lld\t%d\t%n", &e.size, &e.time, &k, &at) != 3 || !at || k < 0 || k > (int)Kind::GAME) continue;
			e.kind = (Kind)k;
			was[l.substr(at)] = e;
		}
	}
	Kind kind(const std::string& p, const struct stat& st, const char* system)
	{
		E e{ (long long)st.st_size, (long long)st.st_mtime, Kind::NONE };
		auto i = was.find(p);
		e.kind = i != was.end() && i->second.size == e.size && i->second.time == e.time ? i->second.kind : kindOf(system, p);
		if (p.find('\n') == std::string::npos) now[p] = e;
		return e.kind;
	}
	void keep() const
	{
		bool same = was.size() == now.size();
		for (auto i = was.begin(), j = now.begin(); same && i != was.end(); ++i, ++j)
			same = i->first == j->first && i->second.size == j->second.size && i->second.time == j->second.time;
		if (same) return;
		mkdir(path.substr(0, path.rfind('/')).c_str(), 0755);
		{
			std::ofstream f(path + ".new");
			f << stamp << "\n";
			for (auto& e : now) f << e.second.size << "\t" << e.second.time << "\t" << (int)e.second.kind << "\t" << e.first << "\n";
			if (!f.flush()) { remove((path + ".new").c_str()); return; }
		}
		rename((path + ".new").c_str(), path.c_str());
	}
};

// the games in a system's folder the companion knows, folders in it too
static void look(const std::string& dir, bool ds, int depth, Known& known, const std::atomic<bool>& stop, const std::function<void(const std::string&, Kind)>& found)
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
		if (S_ISDIR(st.st_mode)) { if (depth > 0) look(p, ds, depth - 1, known, stop, found); continue; }
		std::string ext = n.rfind('.') == std::string::npos ? "" : n.substr(n.rfind('.') + 1);
		for (auto& c : ext) c = (char)tolower((unsigned char)c);
		if (ext != "zip" && ext != "7z" && ext != (ds ? "nds" : "gba")) continue;
		const Kind k = known.kind(p, st, ds ? "nds" : "gba");
		if (k != Kind::NONE) found(n.substr(0, n.size() - ext.size() - 1), k);
	}
}

static std::string named(OpenButton b)
{
	static const char* const N[(int)OpenButton::COUNT] = { "Off", "L2", "R2", "L3", "R3" };
	return N[(int)b];
}

static std::vector<nds::HomeInfo::Check> checks(const std::string& data)
{
	std::vector<nds::HomeInfo::Check> v;
	// (BananaOS tells what it starts: from the first one that starts companion apps on)
	const bool can = !env("BANANA_COMPANION_API").empty(), pokemon = can && switchedOn(SW_POKEMON, data), games = can && switchedOn(SW_GAMES, data);
	const bool panel = setting(data, "retroarch_panel", "panel") == "panel", bds = setting(data, "nds_emulator", "superdrastic") == "bananads";
	if (!can) v.push_back({ "Companion", "Not in this BananaOS", "This BananaOS can't start a companion app beside a game yet. Update BananaOS.", false });
	else v.push_back({ "Companion", pokemon && games ? "On" : pokemon ? "Pokémon games only" : games ? "Other games only" : "Off",
		pokemon && games ? "BananaOS starts it with the games on the bottom screen's list." :
		"Games switched off start without it.", pokemon || games });
	const OpenButton b = openButton(W);
	const bool icon = iconShown(W, data);
	const std::string n = named(b);
	v.push_back({ "Game Boy Advance", !panel ? "Second screen is off" : pokemon || games ? "Ready" : "Off", panel ? b == OpenButton::OFF ?
		std::string("Its pages are on the second screen. Close shows the game's own menu there, and the icon in the corner brings them back.") :
		"Its pages are on the second screen. " + n + " switches between them and the game's own menu" + (icon ? ", and so do Close and the icon." : ".") :
		"Turn it on: Settings > Other systems > Second screen.", (pokemon || games) && panel });
	v.push_back({ "Nintendo DS", !bds ? "Needs BananaDS" : pokemon ? "Ready" : "Off", bds ? b == OpenButton::OFF ?
		std::string("Pokémon games. Tap the icon in the bottom screen's corner to open its pages, and Close to go back to the game.") :
		"Pokémon games. Press " + n + (icon ? ", or tap the icon in the bottom screen's corner," : "") + " to open its pages, and " + n + " or Close to go back to the game." :
		"Choose BananaDS as the Nintendo DS emulator in Settings.", pokemon && bds });
	return v;
}

// ---- the button that opens the pages, and the icon: how to set them up, on the top screen while one of them is picked

// what BananaOS has a button do in the games of a system, by the names its settings show ("Nothing": only ours then). No
// line in its settings: what it does then
static std::string bananaJob(const std::string& data, bool ds, OpenButton b)
{
	static const std::map<std::string, std::string> DS = { { "swap", "Swap screens" }, { "ff", "Fast-forward" }, { "blow", "Blow on the mic" },
		{ "save", "Save state" }, { "load", "Load state" }, { "menu", "Menu" }, { "none", "Nothing" } };
	static const std::map<std::string, std::string> GBA = { { "game", "Game's own" }, { "ff", "Fast-forward" }, { "save", "Save state" },
		{ "load", "Load state" }, { "menu", "Menu" }, { "pause", "Pause" }, { "screenshot", "Screenshot" }, { "companion", "Companion" }, { "none", "Nothing" } };
	static const char* const DS_WITHOUT[(int)OpenButton::COUNT] = { "none", "swap", "ff", "blow", "none" };
	const std::string n = OPEN_BUTTON_NAME[(int)b];
	const std::string v = ds ? setting(data, "nds_btn_" + n, DS_WITHOUT[(int)b]) : setting(data, "ra_btn_" + n + ".gba", "game");
	const auto& names = ds ? DS : GBA;
	const auto i = names.find(v);
	return i != names.end() ? i->second : ds ? "A DS button" : "Game's own";
}

static void buttonHelp(nds::HomeInfo& info, const std::string& data)
{
	const OpenButton b = openButton(W);
	const std::string n = named(b);
	info.title = "Open button";
	info.intro = "One button to open and close the pages, in Game Boy Advance and DS games.";
	info.checks.clear();
	info.checks.push_back({ "1. Choose the button", n, b == OpenButton::OFF ? "Press A, or tap the setting, until it shows the button you want. Off: the icon and Close only." :
		"In a game, press " + n + " to open the pages and " + n + " again to close them.", b != OpenButton::OFF });
	const bool pokemon = switchedOn(SW_POKEMON, data), games = switchedOn(SW_GAMES, data);
	for (const bool ds : { true, false })
	{
		// (no pages there: no reason to take the button off what it does)
		const bool can = ds ? setting(data, "nds_emulator", "superdrastic") == "bananads" : setting(data, "retroarch_panel", "panel") == "panel";
		if (!can || !(pokemon || (games && !ds)))
		{
			info.checks.push_back({ ds ? "2. DS games" : "3. GBA games", can ? "Off" : ds ? "Needs BananaDS" : "Second screen is off",
				can ? "Switched off below: no pages in these games, so leave your button as it is there." :
				ds ? "No pages without it, so leave your button as it is there. Choose BananaDS as the Nintendo DS emulator in Settings first." :
				"No pages without it, so leave your button as it is there. Turn it on first: Settings > Other systems > Second screen.", false });
			continue;
		}
		const std::string where = ds ? "Settings > Nintendo DS > Buttons" : "Settings > Other systems > Buttons > Game Boy Advance";
		const std::string job = b == OpenButton::OFF ? "" : bananaJob(data, ds, b);
		const bool ok = job == "Nothing";
		info.checks.push_back({ ds ? "2. Free it in DS games" : "3. Free it in GBA games", b == OpenButton::OFF ? "" : ok ? "Ready" : "Now: " + job,
			b == OpenButton::OFF ? "In BananaOS: " + where + ". Set your button to Nothing, or it does two things at once." :
			ok ? "BananaOS has " + n + " set to Nothing, so it only opens and closes the pages." :
			"In BananaOS: " + where + ". Set " + n + " to Nothing, or it does both.", ok });
	}
}

static void iconHelp(nds::HomeInfo& info, const std::string& data)
{
	const OpenButton b = openButton(W);
	const bool shown = iconShown(W, data);
	info.title = "Corner icon";
	info.intro = "The icon that opens the pages, in the top corner of the bottom screen. Turn it off to keep that corner clear.";
	info.checks = {
		{ "Open button", named(b), b == OpenButton::OFF ? "Choose an open button first. Without one, the icon is the only way to open the pages, so it stays." :
			"The icon can go: " + named(b) + " opens and closes the pages.", b != OpenButton::OFF },
		{ "Corner icon", shown ? "On" : "Off", shown ? "Tap it to open the pages. Its number says how many new things there are to see." :
			"Nothing is drawn over the game. Close on the pages still goes back to it.", shown },
	};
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
	static const char* const SIZES[(int)nds::TextSize::COUNT] = { "Normal", "Large", "Extra large" };
	auto state = [&]
	{
		info.textSize = textSize();
		info.switches = {
			{ "Pokémon games", "Game Boy Advance and DS", switchedOn(SW_POKEMON, data) },
			{ "Other games", "Game Boy Advance", switchedOn(SW_GAMES, data) },
			{ "Challenge mode", "For a Nuzlocke-style run: notes first encounters and lost Pokémon.", switchedOn(SW_CHALLENGE, data) },
			{ "Font size", "On every page", info.textSize != nds::TextSize::NORMAL, SIZES[(int)info.textSize] },
			{ "Left stick", "Turns the pages. The game gets it too.", switchedOn(SW_STICK, data) },
			{ "Open button", "Opens the pages", openButton(W) != OpenButton::OFF, named(openButton(W)) },
			{ "Corner icon", "Opens the pages too", iconShown(W, data) },
		};
		info.pokemonOn = info.switches[SW_POKEMON].on;
		info.othersOn = info.switches[SW_GAMES].on;
	};
	// the top screen: about the setting picked, or the app (read again only when one or the other changed)
	int helpFor = -2;
	auto help = [&]
	{
		if (helpFor == info.focus) return;
		helpFor = info.focus;
		info.title = info.intro = "";
		if (info.focus == SW_BUTTON) buttonHelp(info, data);
		else if (info.focus == SW_ICON) iconHelp(info, data);
		else info.checks = checks(data);
	};
	state();
	if (picture && argc > 4) info.focus = atoi(argv[4]);	// (the setting picked: tests)
	info.looking = true;
	std::mutex m;
	std::vector<nds::HomeInfo::Game> pokemon, others;
	std::atomic<bool> stop{ false }, looked{ false };
	std::atomic<int> count{ 0 };
	const std::string roms = env("BANANA_ROMS", "/data/roms");
	std::thread finder([&]
	{
		Known known;
		known.open(data);
		for (const bool ds : { false, true })
			look(roms + (ds ? "/nds" : "/gba"), ds, 3, known, stop, [&](const std::string& n, Kind k)
			{
				std::lock_guard<std::mutex> l(m);
				(k == Kind::POKEMON ? pokemon : others).push_back({ n, ds });
				count++;
			});
		if (!stop) known.keep();
		looked = true;
	});
	int have = -1;
	bool done = false, dirty = true;
	auto fresh = [&]
	{
		const bool d = looked;
		if (count == have && d == !info.looking) return;
		std::lock_guard<std::mutex> l(m);
		info.pokemon = pokemon;
		info.others = others;
		have = (int)(pokemon.size() + others.size());
		info.looking = !d;
		dirty = true;
	};
	auto draw = [&]
	{
		help();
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

	const float s = W / 640.0f;
	Input input;
	const std::string touch = env("BANANA_TOUCH", "fe5e0000.i2c");
	input.open(touch, W, H);
	int held = 0;			// up or down held: repeats
	double heldAt = 0;
	float grabX = 0, grabY = -1, grabScroll = 0;
	auto scroll = [&](float to)
	{
		to = std::max(0.0f, std::min(info.scrollMax(), to));
		if (to != info.scroll) { info.scroll = to; dirty = true; }
	};
	auto toggle = [&](int k)
	{
		if (k < 0 || k >= (int)info.switches.size()) return;
		info.focus = k;
		dirty = true;
		if (k == SW_ICON && openButton(W) == OpenButton::OFF) { info.problem = "Choose an open button first."; return; }
		const nds::TextSize next = (nds::TextSize)(((int)info.textSize + 1) % (int)nds::TextSize::COUNT);
		// (the RG DS Plus has no R3)
		const OpenButton button = (OpenButton)(((int)openButton(W) + 1) % (W >= 1024 ? (int)OpenButton::R3 : (int)OpenButton::COUNT));
		info.problem = (k == SW_FONT ? setTextSize(next) : k == SW_BUTTON ? setOpenButton(button) : setSwitch((Switch)k, !info.switches[k].on)) ? "" : "That couldn't be kept: is the card full?";
		state();
		helpFor = -2;
	};
	// up and down: through the rows of switches, then the list (its top leads back up)
	auto step = [&](int dir)
	{
		using HI = nds::HomeInfo;
		const int last = HI::switchRow(SWITCHES - 1), row = HI::switchRow(info.focus);
		info.problem = "";
		if (info.focus < 0)
		{
			if (dir < 0 && info.scroll <= 0) info.focus = HI::rowStart(last);
			else return scroll(info.scroll + dir * HI::ROW);
		}
		else if (dir < 0) { if (row > 0) info.focus = HI::rowStart(row - 1); }
		else if (row < last) info.focus = HI::rowStart(row + 1);
		else if (info.scrollMax() > 0) info.focus = -1;
		dirty = true;
	};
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
						if (e.key == Key::A) toggle(info.focus);
						else if (e.key == Key::B || e.key == Key::START) done = true;
						else if (e.key == Key::UP || e.key == Key::DOWN) { held = e.key == Key::UP ? -1 : 1; heldAt = ms(); step(held); }
						else if ((e.key == Key::LEFT || e.key == Key::RIGHT) && info.focus >= 0)
						{
							// (the other one of its row)
							for (int k = 0; k < SWITCHES; k++)
								if (k != info.focus && nds::HomeInfo::switchRow(k) == nds::HomeInfo::switchRow(info.focus)) { info.focus = k; break; }
							dirty = true;
						}
						else if (e.key == Key::L || e.key == Key::LEFT) scroll(info.scroll - nds::HomeInfo::LIST_H);
						else if (e.key == Key::R || e.key == Key::RIGHT) scroll(info.scroll + nds::HomeInfo::LIST_H);
						break;
					case InputEvent::RELEASE: if (e.key == Key::UP || e.key == Key::DOWN) held = 0; break;
					case InputEvent::TOUCH_DOWN: if (e.screen == 1) { grabX = x; grabY = y; grabScroll = info.scroll; } break;
					case InputEvent::TOUCH_MOVE: if (e.screen == 1 && grabY >= nds::HomeInfo::LIST_Y) scroll(grabScroll + grabY - y); break;
					case InputEvent::TOUCH_UP:
						if (e.screen == 1 && grabY >= 0 && grabY < 56 && x >= 505 && y < 56) done = true;
						else if (e.screen == 1 && grabY >= 0 && info.switchAt(x, y) >= 0 && info.switchAt(x, y) == info.switchAt(grabX, grabY)) toggle(info.switchAt(x, y));
						grabY = -1;
						break;
					}
				});
		}
		if (held && info.focus < 0 && ms() - heldAt > 350) scroll(info.scroll + held * 8);
	}
	stop = true;
	finder.join();
	return 0;
}
