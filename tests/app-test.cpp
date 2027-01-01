// The app itself (app/main.cpp), BananaOS's side of its contract played here: which games it takes, its start, the
// emulator's answers through the export, its pictures and touches through the overlay, its end.
//   app-test <companion> <folder with pokemon-test's poke.gba and poke-party.txt>
#include "bcomp.h"
#include "bovl.h"
#include "input.h"
#include "nds-romgen.h"
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <vector>

static int fails = 0;
#define CHECK(c, what) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s: %s\n", __FILE__, __LINE__, #c, std::string(what).c_str()); } } while (0)
static double now() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }

static std::string APP, DIR;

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

static int takes(const std::string& sys, const std::string& rom)
{
	int st = 0;
	waitpid(start({ "--takes", sys, rom }, {}, "/dev/null"), &st, 0);
	return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

struct Game
{
	bcomp_shm* c = nullptr;
	bovl_shm* o = nullptr;
	pid_t pid = -1;
	uint64_t frame = 0;
	std::string log;
	uint32_t tail = 0;

	bool up(const std::string& sys, const std::string& rom, int w, int h, const std::string& n)
	{
		const std::string cf = DIR + "/app-" + n + "-c.shm", of = DIR + "/app-" + n + "-o.shm", data = DIR + "/app-data";
		mkdir(data.c_str(), 0755);
		std::ofstream(data + "/settings.conf") << "accent = blue\nlanguage = " << (getenv("LANG_FOR_TEST") ? "es" : "en") << "\n";
		log = DIR + "/app-" + n + ".txt";
		c = bcomp_create(cf.c_str());
		o = bovl_create(of.c_str(), (uint32_t)w, (uint32_t)h, 3);
		if (!c || !o) return false;
		pid = start({}, { { BCOMP_ENV, cf }, { BOVL_ENV, of }, { "BANANA_SYSTEM", sys }, { "BANANA_ROM", rom }, { "BANANA_DATA", data },
			{ "BANANA_THEME", "dark" }, { "BANANA_COMPANION_VIEW", sys == "nds" ? "overlay" : "panel" }, { "COMPANION_DIR", "." } }, log);
		return until([&] { return bovl_painting(o); }, 2000);
	}
	bool until(const std::function<bool()>& f, double ms) { for (const double t = now(); now() - t < ms; usleep(3000)) if (f()) return true; return f(); }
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
	// the end, as BananaOS asks for it: ms it took (-1: it didn't)
	double end(int* status)
	{
		const double t = now();
		kill(pid, SIGTERM);
		if (!until([&] { return waitpid(pid, status, WNOHANG) == pid; }, 2000)) { kill(pid, SIGKILL); waitpid(pid, status, 0); return -1; }
		return now() - t;
	}
	std::string said() { std::ifstream f(log); std::stringstream s; s << f.rdbuf(); return s.str(); }
};

int main(int argc, char** argv)
{
	if (argc < 3) return 2;
	APP = argv[1]; DIR = argv[2];
	// ---- the left stick's reader: with nothing new in /dev/input nothing is due (it was, at every turn: the pad was
	// opened anew each time, and a stick held down forgotten) ----
	{
		banana::Input in;
		in.openStick();
		int fd[16];
		const int n = in.fds(fd, 16);
		for (int i = 0; i < n; i++) in.read(fd[i], [](const banana::InputEvent&) {});
		CHECK(!in.rescanDue(), "a quiet /dev/input");
	}
	// ---- which games ----
	const std::string gba = DIR + "/poke.gba", nds = DIR + "/app-poke.nds", other = DIR + "/app-other.nds";
	auto header = [](const std::string& p, const char* title, const char* code)
	{
		std::string h(0x400, 0);
		memcpy(&h[0], title, strlen(title));
		memcpy(&h[12], code, 4);
		memcpy(&h[16], "01", 2);
		std::ofstream(p, std::ios::binary) << h;
	};
	header(nds, "POKEMON PL", "CPUE");
	header(other, "BRAINTRAIN", "ANDE");
	CHECK(takes("gba", gba) == 0, "a made-up Emerald");
	CHECK(takes("nds", nds) == 0, "a made-up Platinum");
	CHECK(takes("nds", other) == 1, "another DS game");
	// HeartGold in a language the app can't read: left to BananaOS (it was taken, then had no pages); an hg-engine hack
	// built on that one is read
	for (bool hge : { false, true })
	{
		const std::string p = DIR + "/app-heartgold.nds";
		const auto g = romgen::heartgold("IPKF", hge);
		std::ofstream(p, std::ios::binary).write((const char*)g.data(), (std::streamsize)g.size());
		CHECK(takes("nds", p) == (hge ? 0 : 1), hge ? "an hg-engine hack of the French HeartGold" : "the French HeartGold");
	}
	CHECK(takes("gba", nds) == 1, "not a GBA game");
	CHECK(takes("gba", "/none.gba") == 1 && takes("nds", "/none.nds") == 1, "no such file");
	CHECK(takes("snes", gba) == 1, "another system");
	const std::string sun = DIR + "/app-sun.gba", nogame = DIR + "/app-none.gba";
	auto gbaHeader = [](const std::string& p, const char* title, const char* code)
	{
		std::string h(0x400, 0);
		memcpy(&h[0xa0], title, strlen(title));
		memcpy(&h[0xac], code, 4);
		std::ofstream(p, std::ios::binary) << h;
	};
	gbaHeader(sun, "Golden_Sun_A", "AGSE");
	gbaHeader(nogame, "PEELQUEST", "ZZPE");
	setenv("COMPANION_DIR", ".", 1);
	CHECK(takes("gba", sun) == 0, "a made-up Golden Sun: it has a game file");
	CHECK(takes("gba", nogame) == 1, "a GBA game without one");
	CHECK(takes("nds", sun) == 1, "game files are the GBA's");
	unsetenv("COMPANION_DIR");
	// ---- its switches: on when nothing is kept, one off takes none of those games, and removing the app (remove.sh)
	// forgets them ----
	{
		const std::string d = DIR + "/app-dir";
		CHECK(system(("rm -rf '" + d + "'; mkdir '" + d + "'; cp app/remove.sh '" + d + "/'; ln -s \"$PWD/games\" '" + d + "/games'").c_str()) == 0, "a folder for it");
		setenv("COMPANION_DIR", d.c_str(), 1);
		auto keep = [&](const char* t) { std::ofstream(d + "/switch.conf") << t; };
		CHECK(takes("gba", gba) == 0 && takes("nds", nds) == 0 && takes("gba", sun) == 0, "just installed: on");
		keep("pokemon = off\n");
		CHECK(takes("gba", gba) == 1 && takes("nds", nds) == 1 && takes("gba", sun) == 0, "Pokémon games off, the others on");
		keep("pokemon = on\ngames = off\n");
		CHECK(takes("gba", gba) == 0 && takes("nds", nds) == 0 && takes("gba", sun) == 1, "the others off");
		keep("games = off\npokemon = off\nchallenge = on\n");
		CHECK(takes("gba", gba) == 1 && takes("nds", nds) == 1 && takes("gba", sun) == 1, "both off: BananaOS's own companions have the games");
		CHECK(system(("BANANA_DATA='" + d + "' sh '" + d + "/remove.sh'").c_str()) == 0 && takes("gba", gba) == 0 && takes("gba", sun) == 0, "removed and installed again: on");
		// its font size and the left stick, on its own screen: kept there too, and told apart (another word: the normal size)
		auto screen = [&](const char* t)
		{
			keep(t);
			int st = 0;
			waitpid(start({ "--home-picture", DIR + "/app-size", "640x480" }, { { "BANANA_ROMS", "/nowhere" }, { "BANANA_DATA", DIR + "/app-home" } }, "/dev/null"), &st, 0);
			CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 0, t);
			std::ifstream f(DIR + "/app-size-bot.ppm", std::ios::binary);
			std::stringstream s; s << f.rdbuf();
			return s.str();
		};
		CHECK(system(("ln -s \"$PWD/assets\" '" + d + "/assets'").c_str()) == 0, "its fonts");
		const std::string normal = screen(""), large = screen("font = large\n"), largest = screen("font = largest\n"), stick = screen("stick = on\n");
		CHECK(!normal.empty() && normal != large && large != largest && normal != largest, "three font sizes");
		CHECK(screen("font = normal\nstick = off\n") == normal && screen("font = huge\n") == normal, "the normal one, and the stick off, when nothing else is kept");
		CHECK(stick != normal, "the stick's switch");
		unsetenv("COMPANION_DIR");
	}

	// ---- its tile's screen: the games on the card it knows, folders in it too, and nothing else's ----
	{
		const std::string roms = DIR + "/app-roms", sh = "rm -rf '" + roms + "'; mkdir -p '" + roms + "/gba/hacks' '" + roms + "/nds'; cp '" + gba + "' '" + roms +
			"/gba/hacks/Green Peel.GBA'; cp '" + nds + "' '" + roms + "/nds/Blue Peel.nds'; cp '" + other + "' '" + roms + "/nds/Other.nds'; echo x > '" + roms + "/gba/notes.txt'";
		CHECK(system(sh.c_str()) == 0, "the made-up card");
		auto shot = [&](const std::string& n, const std::string& folder, const char* size)
		{
			int st = 0;
			waitpid(start({ "--home-picture", DIR + "/app-home-" + n, size }, { { "BANANA_ROMS", folder }, { "BANANA_DATA", DIR + "/app-home" }, { "COMPANION_DIR", "." }, { "BANANA_COMPANION_API", "1" } }, DIR + "/app-home.txt"), &st, 0);
			CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 0, "its screen drawn");
			std::ifstream f(DIR + "/app-home-" + n + "-bot.ppm", std::ios::binary);
			std::stringstream s; s << f.rdbuf();
			return s.str();
		};
		mkdir((DIR + "/app-home").c_str(), 0755);
		const std::string all = shot("all", roms, "640x480"), none = shot("none", DIR + "/nowhere", "640x480"), gbaOnly = (remove((roms + "/nds/Blue Peel.nds").c_str()), shot("gba", roms, "640x480"));
		CHECK(all.size() == none.size() && all.size() > 640 * 480 * 3 && all != none && all != gbaOnly && gbaOnly != none, "a row for each game");
		remove((roms + "/nds/Other.nds").c_str());
		CHECK(shot("gba2", roms, "640x480") == gbaOnly, "no row for another game");
		// the list it keeps from one opening to the next: used for a file that is the same, not for one that changed
		const std::string kept = DIR + "/app-home/cache/companion-games.tsv", hack = roms + "/gba/hacks/Green Peel.GBA";
		auto keptText = [&] { std::ifstream f(kept); std::stringstream t; t << f.rdbuf(); return t.str(); };
		CHECK(keptText().find("\t1\t" + hack + "\n") != std::string::npos, "kept: " + keptText());
		std::string wrong = keptText();
		wrong.replace(wrong.find("\t1\t" + hack), 3, "\t0\t");
		std::ofstream(kept) << wrong;
		CHECK(shot("kept", roms, "640x480") != gbaOnly, "(the kept answer is what shows)");
		CHECK(system(("touch -d '2020-01-01' '" + hack + "'").c_str()) == 0 && shot("again", roms, "640x480") == gbaOnly, "a changed file looked at again");
		CHECK(system(("cp '" + sun + "' '" + roms + "/gba/Sunny Peel.gba'").c_str()) == 0 && shot("sun", roms, "640x480") != gbaOnly, "another game it knows, under its own heading");
		CHECK(shot("big", roms, "1024x768").size() > 1024 * 768 * 3, "the RG DS Plus's size");
	}

	// ---- a GBA game on the panel ----
	std::map<uint32_t, std::vector<uint8_t>> mem;
	{
		std::ifstream f(DIR + "/poke-party.txt");
		for (std::string l; std::getline(f, l);)
		{
			std::istringstream is(l);
			std::string cmd; uint32_t a;
			is >> cmd >> std::hex >> a;
			for (unsigned v; is >> v;) mem[a].push_back((uint8_t)v);
		}
	}
	CHECK(!mem.empty(), "pokemon-test's answers");
	for (const int w : { 640, 1024 })
	{
		Game g;
		CHECK(g.up("gba", gba, w, w * 3 / 4, "gba" + std::to_string(w)), g.said());
		g.c->pid = (uint32_t)getpid();	// (the emulator's side: attached, every request answered)
		g.c->state = BCOMP_ST_RUNNING;
		__atomic_store_n(&g.c->attach_seq, 1u, __ATOMIC_RELEASE);
		bovl_presenter_ready(g.o, 1);
		bovl_set_open(g.o, 1);
		CHECK(g.picture() > 3, "a page, not one colour");
		int answered = 0;
		g.until([&]
		{
			const uint32_t q = __atomic_load_n(&g.c->req_seq, __ATOMIC_ACQUIRE);
			if (q == __atomic_load_n(&g.c->ack_seq, __ATOMIC_ACQUIRE)) return false;
			size_t at = 0;
			for (uint32_t i = 0; i < g.c->req_count; i++)
			{
				uint8_t* d = (uint8_t*)g.c + BCOMP_DATA_OFF + at;
				memset(d, 0, g.c->req[i].len);
				auto m = mem.find(g.c->req[i].addr);
				if (m != mem.end()) memcpy(d, m->second.data(), std::min<size_t>(m->second.size(), g.c->req[i].len));
				g.c->status[i] = BCOMP_OK;
				at += g.c->req[i].len;
			}
			__atomic_store_n(&g.c->ack_seq, q, __ATOMIC_RELEASE);
			answered++;
			return false;
		}, 2000);
		CHECK(answered >= 3, "asks for the memory about four times a second: " + std::to_string(answered));
		// the pages' own Close: asks to be closed
		g.tap((int)(600 * w / 640.0), (int)(28 * w / 640.0));
		uint32_t want = 9;
		CHECK(g.until([&] { return bovl_take_request(g.o, &want) != 0; }, 1000) && want == 0, "Close asks to close");
		bovl_set_open(g.o, 0);
		usleep(50000);
		bovl_set_open(g.o, 1);
		CHECK(g.picture() > 3, "opened again, painted again");
		int st = -1;
		const double ms = g.end(&st);
		CHECK(ms >= 0 && ms < 1000 && WIFEXITED(st) && WEXITSTATUS(st) == 0, "ends when asked: " + std::to_string(ms));
		CHECK(g.said().find("party of 4") != std::string::npos, "it read the party: " + g.said());
		CHECK(!bovl_painting(g.o), "and says it paints no more");
	}

	// ---- another GBA game: its file's pages, in the menu's language ----
	{
		Game g;
		setenv("LANG_FOR_TEST", "es", 1);
		CHECK(g.up("gba", sun, 640, 480, "sun"), g.said());
		g.c->pid = (uint32_t)getpid();
		g.c->state = BCOMP_ST_RUNNING;
		__atomic_store_n(&g.c->attach_seq, 1u, __ATOMIC_RELEASE);
		bovl_presenter_ready(g.o, 1);
		bovl_set_open(g.o, 1);
		CHECK(g.picture() > 3, "a page");
		int answered = 0;
		g.until([&]
		{
			const uint32_t q = __atomic_load_n(&g.c->req_seq, __ATOMIC_ACQUIRE);
			if (q == __atomic_load_n(&g.c->ack_seq, __ATOMIC_ACQUIRE)) return false;
			size_t at = 0;
			for (uint32_t i = 0; i < g.c->req_count; i++) { memset((uint8_t*)g.c + BCOMP_DATA_OFF + at, 1, g.c->req[i].len); g.c->status[i] = BCOMP_OK; at += g.c->req[i].len; }
			__atomic_store_n(&g.c->ack_seq, q, __ATOMIC_RELEASE);
			return ++answered >= 3;
		}, 3000);
		CHECK(answered >= 3, "asks for its values: " + std::to_string(answered));
		CHECK(g.picture() > 3, "drawn again with them");
		g.tap(240, 448);
		CHECK(g.picture() > 3, "another tab");
		int st = -1;
		const double ms = g.end(&st);
		CHECK(ms >= 0 && ms < 1000 && WIFEXITED(st) && WEXITSTATUS(st) == 0, "ends when asked: " + std::to_string(ms));
		CHECK(g.said().find("golden-sun.json") != std::string::npos && g.said().find("words from ./games/lang/es/golden-sun.json") != std::string::npos, "which file, and its words: " + g.said());
		unsetenv("LANG_FOR_TEST");
	}

	// ---- a DS game over its bottom screen (the made-up one has no files: the pages say so) ----
	{
		Game g;
		CHECK(g.up("nds", nds, 640, 480, "nds"), g.said());
		usleep(100000);
		bovl_icon ic;
		uint32_t seq = 0;
		CHECK(bovl_icon_read(g.o, &seq, &ic) == 1 && ic.on && ic.w > 0, "its icon, for BananaDS to draw");
		CHECK(g.picture(100) == 0, "nothing painted while closed");
		bovl_presenter_ready(g.o, 1);
		bovl_set_open(g.o, 1);
		CHECK(g.picture() > 3, "opened: a page");
		int st = -1;
		const double ms = g.end(&st);
		CHECK(ms >= 0 && ms < 1000 && WIFEXITED(st) && WEXITSTATUS(st) == 0, "ends when asked: " + std::to_string(ms));
	}
	fprintf(stderr, "%s: %d failed\n", fails ? "FAIL" : "ok", fails);
	return fails ? 1 : 0;
}
