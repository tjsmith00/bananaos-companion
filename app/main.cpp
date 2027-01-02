// The companion as an app of BananaOS's (its docs/COMPANION-APPS.md): started beside a Pokémon game, or a GBA game with a
// file in games/, it reads the game's
// memory through the companion export (bcomp.h), and paints its pages into the companion overlay (bovl.h), which the
// game panel (GBA) or BananaDS (DS) shows. No emulator here, and nothing of the games: names, sprites and tables are read
// from the player's ROM.
//   companion --takes <gba|nds> <rom>   exit status 0: a game it knows (and is switched on for)
//   companion                           beside the game, all it needs in its environment
//   companion --home                    its tile on the Apps shelf: a screen of its own (home.cpp)
//   companion --version
#include "app.h"
#include "complink.h"
#include "gamecomp.h"
#include "gba/host.h"
#include "input.h"
#include "lang.h"
#include "nds/guide.h"
#include "nds/logic.h"
#include "nds/overlay.h"
#include "nds/pages_page.h"
#include "nds/rom.h"
#include "nds/romfile.h"
#include "nds/session.h"
#include "pokemon.h"
#include "theme.h"
#include "../third_party/stb_image.h"
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <future>
#include <linux/input-event-codes.h>
#include <memory>
#include <poll.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

using namespace banana;

#ifndef COMPANION_VERSION
#define COMPANION_VERSION "dev"
#endif

volatile sig_atomic_t gameOver = 0;

std::string env(const char* k, const std::string& def) { const char* e = getenv(k); return e && *e ? e : def; }

// a value of BananaOS's settings.conf ("key = value" lines, the last one holds)
std::string setting(const std::string& data, const std::string& key, const std::string& def)
{
	std::ifstream f(data + "/settings.conf");
	std::string r = def;
	for (std::string l; std::getline(f, l);)
	{
		const size_t eq = l.find('=');
		if (l.empty() || l[0] == '#' || eq == std::string::npos) continue;
		auto trim = [](const std::string& s) { const size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r"); return a == std::string::npos ? std::string() : s.substr(a, b - a + 1); };
		if (trim(l.substr(0, eq)) == key && !trim(l.substr(eq + 1)).empty()) r = trim(l.substr(eq + 1));
	}
	return r;
}

std::string appDir()
{
	char exe[4096];
	const ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
	const std::string p(exe, n > 0 ? (size_t)n : 0);
	return env("COMPANION_DIR", p.substr(0, p.rfind('/')));
}

static const char* const SWITCH_NAME[SWITCHES] = { "pokemon", "games", "challenge", "font", "stick", "button", "icon" };
static const char* const SIZE_NAME[(int)nds::TextSize::COUNT] = { "normal", "large", "largest" };

// switch.conf's lines ("" one that isn't there)
static std::vector<std::string> readSwitches()
{
	std::vector<std::string> r(SWITCHES);
	std::ifstream f(appDir() + "/switch.conf");
	for (std::string k, eq, v; f >> k >> eq >> v;)
		for (int i = 0; i < SWITCHES; i++) if (k == SWITCH_NAME[i]) r[i] = v;
	return r;
}

bool switchedOn(Switch s, const std::string& data)
{
	std::string v = readSwitches()[s];
	if (v.empty() && s == SW_STICK) return false;
	if (v.empty()) v = s != SW_CHALLENGE || setting(data, "gba_challenge", "off") == "on" || setting(data, "nds_challenge", "off") == "on" ? "on" : "off";
	return v != "off";
}

static bool keepSwitch(Switch s, const char* value)
{
	std::vector<std::string> v = readSwitches();
	v[s] = value;
	const std::string p = appDir() + "/switch.conf", t = p + ".new";
	{
		std::ofstream f(t);
		for (int i = 0; i < SWITCHES; i++) if (!v[i].empty()) f << SWITCH_NAME[i] << " = " << v[i] << "\n";
		if (!f.flush()) return false;
	}
	return rename(t.c_str(), p.c_str()) == 0;
}
bool setSwitch(Switch s, bool on) { return keepSwitch(s, on ? "on" : "off"); }

nds::TextSize textSize()
{
	const std::string v = readSwitches()[SW_FONT];
	for (int i = 0; i < (int)nds::TextSize::COUNT; i++) if (v == SIZE_NAME[i]) return (nds::TextSize)i;
	return nds::TextSize::NORMAL;
}
bool setTextSize(nds::TextSize t) { return keepSwitch(SW_FONT, SIZE_NAME[(int)t]); }

const char* const OPEN_BUTTON_NAME[(int)OpenButton::COUNT] = { "off", "l2", "r2", "l3", "r3" };
OpenButton openButton(int width)
{
	const std::string v = readSwitches()[SW_BUTTON];
	for (int i = 0; i < (int)OpenButton::COUNT; i++)
		if (v == OPEN_BUTTON_NAME[i]) return (OpenButton)i == OpenButton::R3 && width >= 1024 ? OpenButton::OFF : (OpenButton)i;
	return OpenButton::OFF;
}
bool setOpenButton(OpenButton b) { return keepSwitch(SW_BUTTON, OPEN_BUTTON_NAME[(int)b]); }
bool iconShown(int width, const std::string& data) { return openButton(width) == OpenButton::OFF || switchedOn(SW_ICON, data); }

// a theme's pictures
static rnds::Bitmap decode(const std::string& path)
{
	rnds::Bitmap b;
	int w = 0, h = 0, n = 0;
	if (stbi_uc* p = stbi_load(path.c_str(), &w, &h, &n, 4))
	{
		b.w = w; b.h = h;
		b.px.assign(p, p + (size_t)w * h * 4);
		stbi_image_free(p);
	}
	return b;
}

const char* const CARD_GAMES = "/data/banana/companions";
std::string gamesDir() { return appDir() + "/games"; }

Kind kindOf(const std::string& system, const std::string& rom)
{
	if (system == "nds")
	{
		uint8_t h[0x200] = {};
		if (!nds::romHeader(rom, h)) return Kind::NONE;
		// (HeartGold or SoulSilver in a language not checked, French say: only as an hg-engine hack. The game itself was
		// taken too, then couldn't be read, so it had no pages at all instead of BananaOS's)
		return nds::detectGame(h, sizeof h).id != nds::GameId::NONE || (nds::maybeRomHack(h, sizeof h) && nds::hgEngineRom(rom)) ? Kind::POKEMON : Kind::NONE;
	}
	if (system != "gba") return Kind::NONE;
	if (pkmn::Companion::knows(rom)) return Kind::POKEMON;
	return (access(CARD_GAMES, F_OK) == 0 && !gcomp::findDef(CARD_GAMES, rom).empty()) || !gcomp::findDef(gamesDir(), rom).empty() ? Kind::GAME : Kind::NONE;
}

// (what is switched off isn't looked at any further)
static bool takes(const std::string& system, const std::string& rom, const std::string& data)
{
	const bool pokemon = switchedOn(SW_POKEMON, data), games = switchedOn(SW_GAMES, data);
	if (!pokemon && (!games || system == "nds")) return false;
	const Kind k = kindOf(system, rom);
	return (k == Kind::POKEMON && pokemon) || (k == Kind::GAME && games);
}

struct Run { std::string rom, data, assets; bool light = false; nds::Overlay ov; CompLink link; };

// the Dex's order (the region's or the national one) as the player last had it in this game: a file of its own beside the
// journeys, there while it is the region's
class DexOrder
{
public:
	DexOrder(nds::Pages& p, const std::string& dir) : pages(p), dir(dir) {}
	// at each turn of the loop, with the game's data once it is read
	void turn(const nds::RomData* rom)
	{
		if (!rom) return;
		if (file.empty())
		{
			file = dir + "/" + (rom->game.hack.empty() ? rom->game.code : rom->game.hack) + ".regional-dex";
			pages.setDexRegional(was = access(file.c_str(), F_OK) == 0);
		}
		if (pages.dexRegional() == was) return;
		was = !was;
		if (!was) unlink(file.c_str());
		else if (FILE* f = fopen(file.c_str(), "w")) fclose(f);
	}

private:
	nds::Pages& pages;
	const std::string dir;
	std::string file;
	bool was = false;
};

// the left stick on the pages, when the player turned that on. The game has it too (no way to tell it apart from here).
// The pad is open only while the pages are on the screen: closed, nothing here wakes for it
class StickOnPages
{
public:
	explicit StickOnPages(bool on) : on(on) {}
	// at each turn of the loop
	void turn(Run& r, nds::PagesPage& page, double now)
	{
		if (!on) return;
		const bool shown = r.ov.shown();
		if (shown != open || (open && input.rescanDue()))
		{
			input.close();
			if (shown) input.openStick();
			open = shown;
			x = y = 0;
		}
		if (!open) { page.stick(0, 0, now); return; }
		int fd[16];
		pollfd p[16];
		const int n = input.fds(fd, 16);
		for (int i = 0; i < n; i++) p[i] = { fd[i], POLLIN, 0 };
		// (one call a turn when nothing moves)
		if (poll(p, (nfds_t)n, 0) > 0) for (int i = 0; i < n; i++)
			if (p[i].revents) input.read(fd[i], [&](const InputEvent& e)
			{
				const int to = e.type == InputEvent::PRESS ? 1 : 0;
				if (e.key == Key::LEFT || e.key == Key::RIGHT) x = e.key == Key::LEFT ? -to : to;
				else if (e.key == Key::UP || e.key == Key::DOWN) y = e.key == Key::UP ? -to : to;
			});
		page.stick(x, y, now);
	}

private:
	const bool on;
	bool open = false;
	Input input;
	int x = 0, y = 0;
};

// the button that opens and closes the pages, when the player set one, and the icon that does too. The game and the
// emulator have the button as well: BananaOS's settings are where it is taken off them
class OpenAndClose
{
public:
	explicit OpenAndClose(Run& r) : button(code(openButton(r.ov.width()))), icon(iconShown(r.ov.width(), r.data))
	{
		button.open();
		look(r);
	}
	// at each turn of the loop
	void turn(Run& r)
	{
		const int n = button.presses();
		look(r);
		// (what was pressed while nothing could show the pages is not for them)
		if (ready && n % 2) r.ov.requestOpen(!r.ov.shown());
		ready = true;
	}
	void away() { ready = false; }	// (nothing there to show the pages: no turns)

private:
	static int code(OpenButton b)
	{
		static const int CODE[(int)OpenButton::COUNT] = { 0, BTN_TL2, BTN_TR2, BTN_THUMBL, BTN_THUMBR };
		return CODE[(int)b];
	}
	// (no pad with that button: the icon stays, or there would be no way to the pages)
	void look(Run& r) { r.ov.showIcon(icon || !button.there()); }
	PadButton button;
	const bool icon;
	bool ready = false;
};

// the game ended while its ROM was still being read: nothing to keep, and BananaOS waits (the reader can't be stopped; its
// cache file only gets its name once whole)
static void leaveReading(Run& r)
{
	fprintf(stderr, "companion: the game ended before it was read\n");
	r.ov.close();
	fflush(stderr);
	_exit(0);
}

static bool over() { return gameOver != 0; }

// a GBA game: the pages on a screen of their own, as BananaOS's game panel had them built in
static int runGba(Run& r)
{
	const std::string state = r.data + "/cache/gba-companion";	// (the built-in companion's: the journey goes on in either)
	mkdir((r.data + "/cache").c_str(), 0755);
	mkdir(state.c_str(), 0755);
	pkmn::Companion comp;
	if (!comp.open(r.rom)) { fprintf(stderr, "companion: not a game it knows\n"); return 1; }
	comp.wantExt(true);
	nds::PagesPage page(r.ov, r.assets, r.light);
	page.raw().setTextSize(textSize());
	StickOnPages stick(switchedOn(SW_STICK, r.data));
	OpenAndClose openAndClose(r);
	gba::Host host(comp, state, switchedOn(SW_CHALLENGE, r.data));
	bool linked = false, inBattle = false;
	DexOrder dex(page.raw(), state);
	std::shared_ptr<const nds::RomData> rom;
	nds::runUntil(r.ov, page, over, [&](double now)
	{
		openAndClose.turn(r);
		stick.turn(r, page, now);
		// (asked only once somebody can answer: a set that gets none isn't asked again for a while)
		if (r.link.attached())
		{
			if (!linked) { linked = true; fprintf(stderr, "companion: the emulator's memory is there (%s)\n", r.link.raw()->frontend); }
			const std::string q = comp.requests(now);
			if (!q.empty()) r.link.send(q);
		}
		if (r.link.waiting()) { const std::string a = r.link.receive(); if (!a.empty()) comp.feed(a.data(), a.size()); }
		if (host.tick()) { nds::PageData d; if (host.takeData(d)) { rom = d.rom; page.setData(d); } }
		dex.turn(rom.get());
		host.markSeen(page.takeSeen());
		// a battle starting shows the battle, its end the party (unless another page was picked meanwhile)
		const bool b = comp.snapshot().inBattle;
		if (b != inBattle)
		{
			if (b) page.raw().show(nds::Page::BATTLE);
			else if (page.raw().page() == nds::Page::BATTLE) page.raw().show(nds::Page::PARTY);
			page.setLook(r.light);	// (drawn again)
			inBattle = b;
		}
	}, [&] { openAndClose.away(); });
	fprintf(stderr, "companion: %s: party of %zu, %llu states read, %llu pictures\n", comp.game()->name, comp.snapshot().party.size(),
		(unsigned long long)host.fed, (unsigned long long)r.ov.framesSent);
	if (host.reading()) leaveReading(r);
	return 0;
}

// the game file for a ROM in a folder of them, with the menu's language put over its words: the card's own translation
// first, else ours (not the image's, which is of the image's own files and may be older)
static bool openGame(gcomp::Engine& e, const std::string& rom, const std::string& dir)
{
	std::string why;
	const std::string f = gcomp::findDef(dir, rom, &why);
	if (f.empty()) return false;
	auto d = gcomp::loadDef(f, &why);
	if (!d) { fprintf(stderr, "companion: %s: %s\n", f.c_str(), why.c_str()); return false; }
	std::vector<std::string> words;
	for (auto& p : gcomp::translationPaths(gamesDir(), gamesDir() + f.substr(f.rfind('/')))) if (p.compare(0, 11, "/usr/share/")) words.push_back(p);
	gcomp::translateFrom(*d, words);
	return e.openDef(d, rom);
}

// another GBA game: its game file's pages on the second screen
static int runGame(Run& r)
{
	gcomp::Engine eng;
	if (!((access(CARD_GAMES, F_OK) == 0 && openGame(eng, r.rom, CARD_GAMES)) || openGame(eng, r.rom, gamesDir()))) { fprintf(stderr, "companion: not a game it knows\n"); return 1; }
	fprintf(stderr, "companion: %s (%s)\n", eng.game()->title.c_str(), eng.game()->file.c_str());
	if (!eng.game()->translation.empty()) fprintf(stderr, "companion: words from %s\n", eng.game()->translation.c_str());
	nds::PagesPage page(r.ov, r.assets, r.light);
	page.raw().setTextSize(textSize());
	StickOnPages stick(switchedOn(SW_STICK, r.data));
	OpenAndClose openAndClose(r);
	page.raw().setGame(&eng);
	bool linked = false;
	unsigned long long sets = 0;
	nds::runUntil(r.ov, page, over, [&](double now)
	{
		openAndClose.turn(r);
		stick.turn(r, page, now);
		if (!r.ov.shown()) eng.want(-1);	// (nobody looks: only whether a fight is on)
		if (r.link.attached())
		{
			if (!linked) { linked = true; fprintf(stderr, "companion: the emulator's memory is there (%s)\n", r.link.raw()->frontend); }
			const std::string q = eng.requests(now);
			if (!q.empty()) r.link.send(q);
		}
		if (r.link.waiting()) { const std::string a = r.link.receive(); if (!a.empty()) { eng.feed(a.data(), a.size()); sets++; } }
		if (eng.takeChanged()) { page.raw().gameChanged(); page.redraw(); }
	}, [&] { openAndClose.away(); });
	fprintf(stderr, "companion: %llu answers read, %llu pictures\n", sets, (unsigned long long)r.ov.framesSent);
	return 0;
}

// a DS game: the pages behind an icon over the game's touch screen (BananaDS), as banana-ui's runGame had them built in
static int runNds(Run& r)
{
	const std::string cache = r.data + "/cache/nds-companion";
	mkdir((r.data + "/cache").c_str(), 0755);
	nds::PagesPage page(r.ov, r.assets, r.light);
	page.raw().setTextSize(textSize());
	StickOnPages stick(switchedOn(SW_STICK, r.data));
	OpenAndClose openAndClose(r);
	nds::PageData base;
	base.reading = true;
	page.setData(base);
	DexOrder dex(page.raw(), cache);
	struct Loaded { nds::PageData d; nds::RamHints hints; };
	std::atomic<bool> stop{ false };
	// the ROM's names, sprites, places and trainers (decoded once, then from the card's cache), and our guide
	std::future<Loaded> load = std::async(std::launch::async, [&]
	{
		Loaded o;
		uint8_t h[0x200] = {};
		if (!nds::romHeader(r.rom, h)) memset(h, 0, sizeof h);
		// a zipped game: the copy run-bananads unpacks it to, once that is whole
		std::string path = r.rom, err;
		if (nds::romZipped(r.rom) && (path = nds::waitUnzipped(r.rom, "/data/bananads/unzipped", h, stop, 120000)).empty())
		{
			fprintf(stderr, "companion: the unpacked game didn't appear\n");
			return o;
		}
		nds::RomLoadInfo info;
		auto rom = nds::loadRom(path, cache, &err, &info);
		o.d.rom = rom;
		if (!rom) { fprintf(stderr, "companion: the game's data didn't read: %s\n", err.c_str()); return o; }
		nds::useModernTypeChart(rom->game.modern);
		auto g = std::make_shared<nds::GuideData>();
		const nds::GuideResolver res = nds::guideResolver(*rom);
		std::string why;
		if (!nds::loadGuide(rom->game, *g, &why, &res)) { fprintf(stderr, "companion: no guide: %s\n", why.c_str()); *g = nds::GuideData(); }
		o.d.guide = g;
		o.hints = nds::ramHints(*rom);
		fprintf(stderr, "companion: %s read in %.0f ms%s\n", rom->game.title.c_str(), info.ms, info.fromCache ? " (from the cache)" : "");
		return o;
	});
	std::unique_ptr<nds::SessionThread> session;
	nds::runUntil(r.ov, page, over, [&](double now)
	{
		openAndClose.turn(r);
		stick.turn(r, page, now);
		if (load.valid() && load.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
		{
			Loaded o = load.get();
			base = o.d;
			page.setData(base);
			if (base.rom && base.guide)
			{
				auto s = std::make_unique<nds::Session>(base.rom, base.guide, cache);
				s->send = [&](const std::string& l) { return r.link.send(l); };
				s->receive = [&] { return r.link.receive(); };
				s->setChallenge(switchedOn(SW_CHALLENGE, r.data));
				s->setHints(o.hints);
				session = std::make_unique<nds::SessionThread>(std::move(s));
			}
		}
		dex.turn(base.rom.get());
		if (!session) return;
		session->markSeen(page.takeSeen());
		session->setSeason(page.raw().seasonPick());
		nds::SessionThread::Snapshot n;
		if (session->take(n))
		{
			nds::PageData d = base;
			d.live = n.live;
			d.advice = n.advice;
			d.journey = n.journey;
			d.seenNotices = n.seen;
			page.setData(d);
		}
	}, [&] { openAndClose.away(); });
	stop = true;
	session.reset();	// (it keeps the journey as it stops, before the link goes)
	if (load.valid())
	{
		if (load.wait_for(std::chrono::milliseconds(300)) != std::future_status::ready) leaveReading(r);
	}
	fprintf(stderr, "companion: %llu pictures\n", (unsigned long long)r.ov.framesSent);
	return 0;
}

int main(int argc, char** argv)
{
	if (argc == 2 && !strcmp(argv[1], "--version")) { puts(COMPANION_VERSION); return 0; }
	if (argc == 4 && !strcmp(argv[1], "--takes")) return takes(argv[2], argv[3], env("BANANA_DATA", "/data/banana")) ? 0 : 1;
	const bool home = argc >= 2 && !strncmp(argv[1], "--home", 6);
	if (!home && (argc != 1 || !getenv(BOVL_ENV) || !getenv(BCOMP_ENV)))
	{
		fprintf(stderr, "BananaOS Companion %s. BananaOS starts it with a game (docs/COMPANION-APPS.md there).\n", COMPANION_VERSION);
		return 2;
	}
	struct sigaction sa = {};
	sa.sa_handler = [](int) { gameOver = 1; };
	sigaction(SIGTERM, &sa, nullptr);
	sigaction(SIGINT, &sa, nullptr);
	Run r;
	// first of all: the emulator waits for it
	if (home) {}
	else if (!r.ov.attach(getenv(BOVL_ENV))) { fprintf(stderr, "companion: no overlay to paint in (%s)\n", getenv(BOVL_ENV)); return 1; }
	else if (!r.link.attach(getenv(BCOMP_ENV))) { fprintf(stderr, "companion: no memory export (%s)\n", getenv(BCOMP_ENV)); return 1; }

	const std::string dir = appDir();
	r.rom = env("BANANA_ROM");
	r.data = env("BANANA_DATA", "/data/banana");
	r.assets = dir + "/assets/rnds";
	setenv("BANANA_GBA_GUIDE", (dir + "/guides/gba-pokemon").c_str(), 0);
	setenv("BANANA_NDS_GUIDE", (dir + "/guides/nds-pokemon").c_str(), 0);
	rnds::setDecoder(decode);
	const float scale = home ? homeScale(argc, argv) : r.ov.scale();
	if (lang::load(dir + "/lang", setting(r.data, "language", "en"), lang::uiParts()) && lang::active())
	{
		rnds::setTranslator(lang::tr32);
		if (auto f = rnds::Font::load(r.assets + "/fonts/fusion-pixel-12px-proportional-zh_hans.ttf")) rnds::setFallbackFont(f, 12, scale);
	}
	rnds::accentTextMode = rnds::accentTextModeOf(setting(r.data, "accent_text", "auto"));
	r.light = applyTheme(env("BANANA_THEME", home ? setting(r.data, "theme", "dark") : "dark"), setting(r.data, "accent", "yellow")) == "light";
	nds::setAssets(r.assets);
	if (home) return runHome(argc, argv, r.data, r.assets, r.light);
	const std::string system = env("BANANA_SYSTEM");
	fprintf(stderr, "companion %s: %s, %dx%d\n", COMPANION_VERSION, system.c_str(), r.ov.width(), r.ov.height());
	if (system == "nds") return runNds(r);
	return system != "gba" ? 1 : pkmn::Companion::knows(r.rom) ? runGba(r) : runGame(r);
}
