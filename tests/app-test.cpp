// The app itself (app/main.cpp), BananaOS's side of its contract played here: which games it takes, its start, the
// emulator's answers through the export, its pictures and touches through the overlay, its end.
//   app-test <companion> <folder with pokemon-test's poke.gba and poke-party.txt>
#include "bcomp.h"
#include "bovl.h"
#include "input.h"
#include "nds-romgen.h"
#include "test.h"
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <functional>
#include <linux/uinput.h>
#include <map>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static double now() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }

// the app and the folder to work in, as given; and the made-up games in it: an Emerald (pokemon-test's), a Platinum, a
// Golden Sun, and two of no interest to it
static std::string APP, DIR, EMERALD, PLATINUM, GOLDEN_SUN, OTHER_DS, OTHER_GBA;

static void makeGames()
{
	auto header = [](const std::string& p, size_t titleAt, const char* title, size_t codeAt, const char* code)
	{
		std::vector<uint8_t> h(0x400);
		memcpy(&h[titleAt], title, strlen(title));
		memcpy(&h[codeAt], code, strlen(code));
		writeFile(p, h);
	};
	EMERALD = DIR + "/poke.gba"; PLATINUM = DIR + "/app-poke.nds"; GOLDEN_SUN = DIR + "/app-sun.gba";
	OTHER_DS = DIR + "/app-other.nds"; OTHER_GBA = DIR + "/app-none.gba";
	header(PLATINUM, 0, "POKEMON PL", 12, "CPUE01");
	header(OTHER_DS, 0, "BRAINTRAIN", 12, "ANDE01");
	header(GOLDEN_SUN, 0xa0, "Golden_Sun_A", 0xac, "AGSE");
	header(OTHER_GBA, 0xa0, "PEELQUEST", 0xac, "ZZPE");
}

static pid_t start(const std::vector<std::string>& args, const std::map<std::string, std::string>& env, const std::string& log)
{
	const pid_t pid = fork();
	if (pid) return pid;
	for (auto& e : env) setenv(e.first.c_str(), e.second.c_str(), 1);
	if (!freopen(log.c_str(), "w", stderr)) _exit(126);
	std::vector<char*> a{ (char*)APP.c_str() };
	for (auto& s : args) a.push_back((char*)s.c_str());
	a.push_back(nullptr);
	execv(APP.c_str(), a.data());
	_exit(127);
}
// the exit status of a run that ends by itself (-1: a signal ended it)
static int run(const std::vector<std::string>& args, const std::map<std::string, std::string>& env, const std::string& log)
{
	int st = 0;
	waitpid(start(args, env, log), &st, 0);
	return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}
// whether it takes a game (companion: the app's folder, where its game files and its switches are)
static bool takes(const std::string& sys, const std::string& rom, const std::string& companion = "")
{
	std::map<std::string, std::string> env;
	if (!companion.empty()) env["COMPANION_DIR"] = companion;
	const int st = run({ "--takes", sys, rom }, env, "/dev/null");
	CHECK(st == 0 || st == 1, "--takes %s %s ended with %d", sys.c_str(), rom.c_str(), st);
	return st == 0;
}
static bool shell(const std::string& commands) { return system(commands.c_str()) == 0; }

// the app beside a running game
struct Game
{
	bcomp_shm* c = nullptr;
	bovl_shm* o = nullptr;
	pid_t pid = -1;
	uint64_t frame = 0;
	std::string log;

	bool up(const std::string& sys, const std::string& rom, int w, int h, const std::string& n, const std::string& language = "en",
		const std::string& folder = ".")
	{
		const std::string cf = DIR + "/app-" + n + "-c.shm", of = DIR + "/app-" + n + "-o.shm", data = DIR + "/app-data";
		mkdir(data.c_str(), 0755);
		writeText(data + "/settings.conf", "accent = blue\nlanguage = " + language + "\n");
		log = DIR + "/app-" + n + ".txt";
		c = bcomp_create(cf.c_str());
		o = bovl_create(of.c_str(), (uint32_t)w, (uint32_t)h, 3);
		if (!c || !o) return false;
		pid = start({}, { { BCOMP_ENV, cf }, { BOVL_ENV, of }, { "BANANA_SYSTEM", sys }, { "BANANA_ROM", rom }, { "BANANA_DATA", data },
			{ "BANANA_THEME", "dark" }, { "BANANA_COMPANION_VIEW", sys == "nds" ? "overlay" : "panel" }, { "COMPANION_DIR", folder } }, log);
		return until([&] { return bovl_painting(o); }, 2000);
	}
	bool until(const std::function<bool()>& f, double ms) { for (const double t = now(); now() - t < ms; usleep(3000)) if (f()) return true; return f(); }

	// the emulator's side: there
	void attach()
	{
		c->pid = (uint32_t)getpid();
		c->state = BCOMP_ST_RUNNING;
		__atomic_store_n(&c->attach_seq, 1u, __ATOMIC_RELEASE);
	}
	// and its answers: every set asked for in ms (or until there were enough), each read filled by fill(address, bytes, how
	// many). How many sets
	int answer(const std::function<void(uint32_t, uint8_t*, size_t)>& fill, double ms, int enough = INT32_MAX)
	{
		int answered = 0;
		until([&]
		{
			const uint32_t q = __atomic_load_n(&c->req_seq, __ATOMIC_ACQUIRE);
			if (q == __atomic_load_n(&c->ack_seq, __ATOMIC_ACQUIRE)) return false;
			uint8_t* d = (uint8_t*)c + BCOMP_DATA_OFF;
			for (uint32_t i = 0; i < c->req_count; d += c->req[i].len, i++)
			{
				fill(c->req[i].addr, d, c->req[i].len);
				c->status[i] = BCOMP_OK;
			}
			__atomic_store_n(&c->ack_seq, q, __ATOMIC_RELEASE);
			return ++answered >= enough;
		}, ms);
		return answered;
	}
	// the program that shows the pages: there, and opened by the player
	void open() { bovl_presenter_ready(o, 1); bovl_set_open(o, 1); }

	// a picture for this opening: how many colours it has (0: none came)
	size_t picture(double ms = 3000)
	{
		size_t n = 0;
		until([&]
		{
			bovl_slot h;
			const int k = bovl_claim(o, frame, &h);
			if (k < 0) return false;
			frame = h.frame;
			if (h.open_seq == bovl_open_seq(o))
			{
				std::map<uint16_t, int> cs;
				const uint16_t* p = bovl_pixels(o, (uint32_t)k);
				for (uint32_t y = 0; y < o->height; y++) for (uint32_t x = 0; x < o->width; x++) cs[p[y * (o->stride / 2) + x]]++;
				n = cs.size();
			}
			bovl_release(o);
			return n > 0;
		}, ms);
		return n;
	}
	void tap(int x, int y)
	{
		bovl_touch_push(o, BOVL_TOUCH_DOWN, x, y, (uint32_t)now());
		usleep(60000);
		bovl_touch_push(o, BOVL_TOUCH_UP, x, y, (uint32_t)now());
	}
	// the end, as BananaOS asks for it
	void end()
	{
		const double t = now();
		int st = -1;
		kill(pid, SIGTERM);
		const bool ended = until([&] { return waitpid(pid, &st, WNOHANG) == pid; }, 2000);
		if (!ended) { kill(pid, SIGKILL); waitpid(pid, &st, 0); }
		const double ms = now() - t;
		CHECK(ended && ms < 1000 && WIFEXITED(st) && WEXITSTATUS(st) == 0, "ends when asked: %.0f ms, status %x", ms, st);
	}
	std::string said() const { return readText(log); }
};

// the left stick's reader: with nothing new in /dev/input nothing is due (it was, at every turn: the pad was opened anew
// each time, and a stick held down forgotten)
static void testStickReader()
{
	banana::Input in;
	in.openStick();
	int fd[16];
	const int n = in.fds(fd, 16);
	for (int i = 0; i < n; i++) in.read(fd[i], [](const banana::InputEvent&) {});
	CHECK(!in.rescanDue(), "a quiet /dev/input");
}

// the button that opens the pages: each press of it, but with F held it is the emulator's hotkey
static void testOpenButton()
{
	using banana::InputEvent;
	auto event = [](int code, bool down) { InputEvent e; e.type = down ? InputEvent::PRESS : InputEvent::RELEASE; e.code = code; return e; };
	banana::PadButton b(BTN_TL2);
	CHECK(b.take(event(BTN_TL2, true)) && !b.take(event(BTN_TL2, false)), "a press, once");
	CHECK(!b.take(event(BTN_TL, true)) && !b.take(event(BTN_TR2, true)), "other buttons");
	CHECK(!b.take(event(BTN_MODE, true)) && !b.take(event(BTN_TL2, true)), "F + L2 is not ours");
	CHECK(!b.take(event(BTN_TL2, false)) && !b.take(event(BTN_MODE, false)) && b.take(event(BTN_TL2, true)), "F let go: ours again");
	banana::PadButton none(0);
	none.open();
	CHECK(!none.there() && !none.presses() && !none.take(event(0, true)), "off: nothing opened, nothing pressed");
}

static void testWhichGames()
{
	CHECK(takes("gba", EMERALD), "a made-up Emerald");
	CHECK(takes("nds", PLATINUM), "a made-up Platinum");
	CHECK(!takes("nds", OTHER_DS), "another DS game");
	// HeartGold in a language the app can't read: left to BananaOS (it was taken, then had no pages); an hg-engine hack
	// built on that one is read
	for (bool hge : { false, true })
	{
		const std::string p = DIR + "/app-heartgold.nds";
		writeFile(p, romgen::heartgold("IPKF", hge));
		CHECK(takes("nds", p) == hge, "%s", hge ? "an hg-engine hack of the French HeartGold" : "the French HeartGold");
	}
	CHECK(!takes("gba", PLATINUM), "not a GBA game");
	CHECK(!takes("gba", "/none.gba") && !takes("nds", "/none.nds"), "no such file");
	CHECK(!takes("snes", EMERALD), "another system");
	CHECK(takes("gba", GOLDEN_SUN, "."), "a made-up Golden Sun: it has a game file");
	CHECK(!takes("gba", OTHER_GBA, "."), "a GBA game without one");
	CHECK(!takes("nds", GOLDEN_SUN, "."), "game files are the GBA's");
}

// its switches: on when nothing is kept, one off takes none of those games, and removing the app (remove.sh) forgets them
static void testSwitches()
{
	const std::string d = DIR + "/app-dir";
	CHECK(shell("rm -rf '" + d + "'; mkdir '" + d + "'; cp app/remove.sh '" + d + "/'; ln -s \"$PWD/games\" '" + d + "/games'"), "a folder for it");
	auto keep = [&](const char* t) { writeText(d + "/switch.conf", t); };
	auto taken = [&](bool pokemon, bool others) { return takes("gba", EMERALD, d) == pokemon && takes("nds", PLATINUM, d) == pokemon && takes("gba", GOLDEN_SUN, d) == others; };
	CHECK(taken(true, true), "just installed: on");
	keep("pokemon = off\n");
	CHECK(taken(false, true), "Pokémon games off, the others on");
	keep("pokemon = on\ngames = off\n");
	CHECK(taken(true, false), "the others off");
	keep("games = off\npokemon = off\nchallenge = on\n");
	CHECK(taken(false, false), "both off: BananaOS's own companions have the games");
	CHECK(shell("BANANA_DATA='" + d + "' sh '" + d + "/remove.sh'") && taken(true, true), "removed and installed again: on");
	// its font size and the left stick, on its own screen: kept there too, and told apart (another word: the normal size)
	auto screen = [&](const char* t)
	{
		keep(t);
		const int st = run({ "--home-picture", DIR + "/app-size", "640x480" }, { { "BANANA_ROMS", "/nowhere" }, { "BANANA_DATA", DIR + "/app-home" },
			{ "COMPANION_DIR", d } }, "/dev/null");
		CHECK(st == 0, "its screen drawn with \"%s\"", t);
		return readText(DIR + "/app-size-bot.ppm");
	};
	CHECK(shell("ln -s \"$PWD/assets\" '" + d + "/assets'"), "its fonts");
	const std::string normal = screen(""), large = screen("font = large\n"), largest = screen("font = largest\n"), stick = screen("stick = on\n");
	CHECK(!normal.empty() && normal != large && large != largest && normal != largest, "three font sizes");
	CHECK(screen("font = normal\nstick = off\n") == normal && screen("font = huge\n") == normal, "the normal one, and the stick off, when nothing else is kept");
	CHECK(stick != normal, "the stick's switch");
	// the button that opens the pages, and the corner icon, that can only go when there is a button
	const std::string l2 = screen("button = l2\n"), r3 = screen("button = r3\n");
	CHECK(l2 != normal && r3 != normal && l2 != r3, "the open button, by its name");
	CHECK(screen("button = off\nicon = on\n") == normal && screen("button = start\n") == normal, "off, and the icon on, when nothing else is kept");
	CHECK(screen("icon = off\n") == normal, "no button: the icon stays on");
	CHECK(screen("button = l2\nicon = off\n") != l2, "with one it goes");
	// what the top screen says while one of the two is picked: how to set it up, and what BananaOS has the button do now
	const std::string data = DIR + "/app-home", conf = data + "/settings.conf";
	mkdir(data.c_str(), 0755);
	auto help = [&](const char* kept, const char* banana, const char* picked, const char* size = "640x480")
	{
		keep(kept);
		writeText(conf, banana);
		const int st = run({ "--home-picture", DIR + "/app-help", size, picked }, { { "BANANA_ROMS", "/nowhere" }, { "BANANA_DATA", data },
			{ "COMPANION_DIR", d } }, "/dev/null");
		CHECK(st == 0, "its help drawn with \"%s\"", kept);
		return readText(DIR + "/app-help-top.ppm");
	};
	const std::string about = help("", "", "0"), button = help("", "", "5"), icon = help("", "", "6");
	CHECK(button != about && icon != about && button != icon, "each has its own help");
	const std::string bds = "nds_emulator = bananads\n", none = bds + "nds_btn_l2 = none\n", both = none + "ra_btn_l2.gba = none\n";
	CHECK(help("button = l2\n", bds.c_str(), "5") == help("button = l2\n", (bds + "nds_btn_l2 = swap\nra_btn_l2.gba = game\n").c_str(), "5"), "BananaOS's own jobs for it");
	CHECK(help("button = l2\n", bds.c_str(), "5") != help("button = l2\n", none.c_str(), "5"), "set to Nothing for the DS");
	CHECK(help("button = l2\n", none.c_str(), "5") != help("button = l2\n", both.c_str(), "5"), "and for the GBA");
	// where there are no pages, nothing about what the button does there: another DS emulator, no second screen, switched off
	CHECK(help("button = l2\n", "", "5") == help("button = l2\n", "nds_btn_l2 = none\n", "5") && help("button = l2\n", "", "5") != help("button = l2\n", bds.c_str(), "5"), "no BananaDS");
	CHECK(help("button = l2\n", (bds + "retroarch_panel = game\n").c_str(), "5") == help("button = l2\n", (bds + "retroarch_panel = game\nra_btn_l2.gba = none\n").c_str(), "5"), "no second screen");
	CHECK(help("pokemon = off\nbutton = l2\n", bds.c_str(), "5") == help("pokemon = off\nbutton = l2\n", none.c_str(), "5"), "Pokémon games switched off: no DS ones");
	CHECK(help("button = r3\n", "", "5", "1024x768") == help("", "", "5", "1024x768"), "the RG DS Plus has no R3");
	remove(conf.c_str());
}

// its tile's screen: the games on the card it knows, folders in it too, and nothing else's
static void testHomeScreen()
{
	const std::string roms = DIR + "/app-roms", data = DIR + "/app-home";
	const std::string hack = roms + "/gba/hacks/Green Peel.GBA", ds = roms + "/nds/Blue Peel.nds", other = roms + "/nds/Other.nds";
	CHECK(shell("rm -rf '" + roms + "' '" + data + "'; mkdir -p '" + data + "' '" + roms + "/gba/hacks' '" + roms + "/nds'; cp '" + EMERALD + "' '" + hack +
		"'; cp '" + PLATINUM + "' '" + ds + "'; cp '" + OTHER_DS + "' '" + other + "'; echo x > '" + roms + "/gba/notes.txt'"), "the made-up card");
	auto shot = [&](const std::string& n, const std::string& folder, const char* size)
	{
		const int st = run({ "--home-picture", DIR + "/app-home-" + n, size }, { { "BANANA_ROMS", folder }, { "BANANA_DATA", data },
			{ "COMPANION_DIR", "." }, { "BANANA_COMPANION_API", "1" } }, DIR + "/app-home.txt");
		CHECK(st == 0, "its screen drawn: %s", n.c_str());
		return readText(DIR + "/app-home-" + n + "-bot.ppm");
	};
	const std::string all = shot("all", roms, "640x480"), none = shot("none", DIR + "/nowhere", "640x480");
	remove(ds.c_str());
	const std::string gbaOnly = shot("gba", roms, "640x480");
	CHECK(all.size() == none.size() && all.size() > 640 * 480 * 3 && all != none && all != gbaOnly && gbaOnly != none, "a row for each game");
	remove(other.c_str());
	CHECK(shot("gba2", roms, "640x480") == gbaOnly, "no row for another game");
	// the list it keeps from one opening to the next: used for a file that is the same, not for one that changed
	const std::string kept = data + "/cache/companion-games.tsv";
	std::string list = readText(kept);
	const size_t at = list.find("\t1\t" + hack + "\n");
	CHECK(at != std::string::npos, "kept: %s", list.c_str());
	if (at != std::string::npos) list.replace(at, 3, "\t0\t");
	writeText(kept, list);
	CHECK(shot("kept", roms, "640x480") != gbaOnly, "(the kept answer is what shows)");
	CHECK(shell("touch -d '2020-01-01' '" + hack + "'") && shot("again", roms, "640x480") == gbaOnly, "a changed file looked at again");
	CHECK(shell("cp '" + GOLDEN_SUN + "' '" + roms + "/gba/Sunny Peel.gba'") && shot("sun", roms, "640x480") != gbaOnly,
		"another game it knows, under its own heading");
	CHECK(shot("big", roms, "1024x768").size() > 1024 * 768 * 3, "the RG DS Plus's size");
}

// a GBA game on the panel, its memory as pokemon-test left it
static void testPokemonGame(int w)
{
	std::map<uint32_t, std::vector<uint8_t>> mem;
	{
		std::istringstream f(readText(DIR + "/poke-party.txt"));
		for (std::string l; std::getline(f, l);)
		{
			std::istringstream is(l);
			std::string cmd; uint32_t a;
			is >> cmd >> std::hex >> a;
			for (unsigned v; is >> v;) mem[a].push_back((uint8_t)v);
		}
	}
	CHECK(!mem.empty(), "pokemon-test's answers");
	Game g;
	CHECK(g.up("gba", EMERALD, w, w * 3 / 4, "gba" + std::to_string(w)), "%s", g.said().c_str());
	g.attach();
	g.open();
	CHECK(g.picture() > 3, "a page, not one colour");
	const int answered = g.answer([&](uint32_t a, uint8_t* to, size_t n)
	{
		memset(to, 0, n);
		auto m = mem.find(a);
		if (m != mem.end()) memcpy(to, m->second.data(), std::min(m->second.size(), n));
	}, 2000);
	CHECK(answered >= 3, "asks for the memory about four times a second: %d", answered);
	// the pages' own Close: asks to be closed
	g.tap(600 * w / 640, 28 * w / 640);
	uint32_t want = 9;
	CHECK(g.until([&] { return bovl_take_request(g.o, &want) != 0; }, 1000) && want == 0, "Close asks to close");
	bovl_set_open(g.o, 0);
	usleep(50000);
	bovl_set_open(g.o, 1);
	CHECK(g.picture() > 3, "opened again, painted again");
	g.end();
	CHECK(g.said().find("party of 4") != std::string::npos, "it read the party: %s", g.said().c_str());
	CHECK(!bovl_painting(g.o), "and says it paints no more");
}

// another GBA game: its file's pages, in the menu's language
static void testOtherGame()
{
	Game g;
	CHECK(g.up("gba", GOLDEN_SUN, 640, 480, "sun", "es"), "%s", g.said().c_str());
	g.attach();
	g.open();
	CHECK(g.picture() > 3, "a page");
	const int answered = g.answer([](uint32_t, uint8_t* to, size_t n) { memset(to, 1, n); }, 3000, 3);
	CHECK(answered >= 3, "asks for its values: %d", answered);
	CHECK(g.picture() > 3, "drawn again with them");
	g.tap(240, 448);
	CHECK(g.picture() > 3, "another tab");
	g.end();
	CHECK(g.said().find("golden-sun.json") != std::string::npos && g.said().find("words from ./games/lang/es/golden-sun.json") != std::string::npos,
		"which file, and its words: %s", g.said().c_str());
}

// a DS game over its bottom screen (the made-up one has no files: the pages say so)
static void testDsGame()
{
	Game g;
	CHECK(g.up("nds", PLATINUM, 640, 480, "nds"), "%s", g.said().c_str());
	bovl_icon ic;
	uint32_t seq = 0;
	CHECK(g.until([&] { return bovl_icon_read(g.o, &seq, &ic) == 1; }, 2000) && ic.on && ic.w > 0, "its icon, for BananaDS to draw");
	CHECK(g.picture(100) == 0, "nothing painted while closed");
	g.open();
	CHECK(g.picture() > 3, "opened: a page");
	g.end();
}

// the icon hidden: only when the pad has the button that opens the pages too. And with PAD=1 a pad made up for this
// (/dev/uinput; the computer sees it as one plugged in), its button opening and closing the pages beside each kind of game
static void testButtonBesideGames()
{
	const std::string d = DIR + "/app-pad";
	CHECK(shell("rm -rf '" + d + "'; mkdir '" + d + "'; for l in games assets lang guides; do ln -s \"$PWD/$l\" '" + d + "/'$l; done"), "a folder for it");
	writeText(d + "/switch.conf", "button = l2\nicon = off\n");
	auto icon = [](Game& g, uint32_t& seq) { static bovl_icon ic; return g.until([&] { return bovl_icon_read(g.o, &seq, &ic) == 1; }, 2000) ? (int)ic.on : -1; };
	banana::PadButton real(BTN_TL2);
	real.open();
	if (!real.there())
	{
		Game g;
		uint32_t seq = 0;
		CHECK(g.up("nds", PLATINUM, 640, 480, "nopad", "en", d), "%s", g.said().c_str());
		CHECK(icon(g, seq) == 1, "no pad with that button: the icon stays");
		g.end();
	}
	if (!getenv("PAD")) return;
	auto pad = [](const std::vector<int>& keys)
	{
		const int u = open("/dev/uinput", O_WRONLY | O_NONBLOCK);
		CHECK(u >= 0, "/dev/uinput: %s", strerror(errno));
		if (u < 0) return u;
		ioctl(u, UI_SET_EVBIT, EV_KEY);
		for (int k : keys) ioctl(u, UI_SET_KEYBIT, k);
		uinput_setup us = {};
		us.id.bustype = BUS_VIRTUAL;
		strcpy(us.name, "companion app-test pad");
		CHECK(ioctl(u, UI_DEV_SETUP, &us) == 0 && ioctl(u, UI_DEV_CREATE) == 0, "a made-up pad");
		usleep(500000);	// (its file, and the right to read it)
		return u;
	};
	// (F on a device of its own: a pad needs only the button)
	const int l2 = pad({ BTN_TL2, BTN_SOUTH }), f = pad({ BTN_MODE, BTN_SOUTH });
	if (l2 < 0 || f < 0) return;
	auto key = [&](int code, int down)
	{
		const int u = code == BTN_MODE ? f : l2;
		input_event e[2] = {};
		e[0].type = EV_KEY; e[0].code = (uint16_t)code; e[0].value = down;
		e[1].type = EV_SYN; e[1].code = SYN_REPORT;
		CHECK(write(u, e, sizeof e) == (ssize_t)sizeof e, "a button");
		usleep(40000);
	};
	for (const auto& game : { std::pair<std::string, std::string>{ "nds", PLATINUM }, { "gba", EMERALD }, { "gba", GOLDEN_SUN } })
	{
		Game g;
		uint32_t seq = 0, want = 9;
		CHECK(g.up(game.first, game.second, 640, 480, "pad", "en", d), "%s", g.said().c_str());
		CHECK(icon(g, seq) == 0, "%s: no icon", game.second.c_str());
		key(BTN_TL2, 1); key(BTN_TL2, 0);	// (nobody there yet to show the pages)
		bovl_presenter_ready(g.o, 1);
		usleep(200000);
		CHECK(!bovl_take_request(g.o, &want), "a press from before");
		key(BTN_MODE, 1); key(BTN_TL2, 1); key(BTN_TL2, 0); key(BTN_MODE, 0);
		usleep(100000);
		CHECK(!bovl_take_request(g.o, &want), "F + L2");
		for (const uint32_t open : { 1u, 0u, 1u })
		{
			key(BTN_TL2, 1); key(BTN_TL2, 0);
			CHECK(g.until([&] { return bovl_take_request(g.o, &want) != 0; }, 1000) && want == open, "%s: asks to %s", game.second.c_str(), open ? "open" : "close");
			bovl_set_open(g.o, want);
			if (open) CHECK(g.picture() > 3, "a page");
		}
		// what shows the pages away for a while: what was pressed then is not for them
		bovl_presenter_ready(g.o, 0);
		usleep(300000);
		key(BTN_TL2, 1); key(BTN_TL2, 0);
		bovl_presenter_ready(g.o, 1);
		usleep(200000);
		CHECK(!bovl_take_request(g.o, &want), "a press while nobody was there");
		// a pad plugged in with F held: still held
		key(BTN_MODE, 1);
		const int other = pad({ BTN_TL2, BTN_SOUTH });
		key(BTN_TL2, 1); key(BTN_TL2, 0);
		usleep(100000);
		CHECK(!bovl_take_request(g.o, &want), "F + L2 after another pad came");
		key(BTN_MODE, 0);
		if (other >= 0) { ioctl(other, UI_DEV_DESTROY); close(other); }
		usleep(200000);
		key(BTN_TL2, 1); key(BTN_TL2, 0);
		CHECK(g.until([&] { return bovl_take_request(g.o, &want) != 0; }, 1000) && !want, "and ours again");
		g.end();
	}
	for (int u : { l2, f }) { ioctl(u, UI_DEV_DESTROY); close(u); }
}

int main(int argc, char** argv)
{
	if (argc < 3) { fprintf(stderr, "FAIL usage: app-test <companion> <folder with poke.gba>\n"); return 2; }
	APP = argv[1]; DIR = argv[2];
	makeGames();
	testStickReader();
	testOpenButton();
	testWhichGames();
	testSwitches();
	testHomeScreen();
	for (int w : { 640, 1024 }) testPokemonGame(w);
	testOtherGame();
	testDsGame();
	testButtonBesideGames();
	return report("app-test");
}
