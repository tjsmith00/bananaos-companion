// The other games' pages (src/nds/gamepages.inc): every page of every game file drawn, with made-up answers from the
// "emulator" and before any came; what a tap, a fight and a list's row do; a translation from the app's own folder.
//   games-test <out> <assets> <themes> <games> [part parts]
#include "gamecomp.h"
#include "lang.h"
#include "nds/pages.h"
#include "soft.h"
#include "theme.h"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

using namespace banana;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fprintf(stderr, "\n"); fails++; } } while (0)

// every byte of memory: the address's own mixture (small numbers, so that lists have rows and pointers mostly don't lead anywhere)
static std::string answer(const std::string& req, int salt)
{
	std::istringstream in(req);
	std::string l, out;
	while (std::getline(in, l))
	{
		unsigned a; int n;
		if (sscanf(l.c_str(), "READ_CORE_MEMORY %x %d", &a, &n) != 2) continue;
		char b[32];
		snprintf(b, sizeof b, "READ_CORE_MEMORY %x", a);
		out += b;
		for (int i = 0; i < n; i++) { snprintf(b, sizeof b, " %02X", ((a + i) & 3) ? 0 : (unsigned)(((a + i) >> 2) * 7 + salt) % 9); out += b; }
		out += "\n";
	}
	return out;
}
static double t = 0;
static void feed(gcomp::Engine& e, int salt = 3)
{
	for (int i = 0; i < 3; i++) { t += 2000; const std::string q = e.requests(t); if (!q.empty()) { const std::string a = answer(q, salt); e.feed(a.data(), a.size()); } }
}
static size_t colours(SoftBackend& be, int y0, int y1)
{
	std::set<uint32_t> s;
	const uint32_t* p = be.pixels(1);
	for (int y = y0; y < y1; y++) for (int x = 0; x < be.width(); x += 1) s.insert(p[y * be.width() + x]);
	return s.size();
}
static void shot(SoftBackend& be, const std::string& path)
{
	std::ofstream f(path, std::ios::binary);
	f << "P6 " << be.width() << " " << be.height() << " 255\n";
	for (int i = 0; i < be.width() * be.height(); i++) { const uint32_t v = be.pixels(1)[i]; const char c[3] = { (char)(v >> 16), (char)(v >> 8), (char)v }; f.write(c, 3); }
}

int main(int argc, char** argv)
{
	if (argc < 5) return 2;
	const std::string out = argv[1], assets = argv[2], games = argv[4];
	const int part = argc > 6 ? atoi(argv[5]) : 0, parts = argc > 6 ? atoi(argv[6]) : 1;
	gcomp::setSystemsDir(games + "/systems");
	const bool light = applyTheme("dark", "yellow") == "light";
	std::ifstream idx(games + "/index.tsv");
	std::string l;
	int n = 0, drawn = 0, k = 0;
	SoftBackend be(640, 480);
	while (std::getline(idx, l))
	{
		if (l.empty() || l[0] == '#' || k++ % parts != part) continue;
		const std::string file = l.substr(0, l.find('\t'));
		std::string why;
		auto d = gcomp::loadDef(games + "/" + file, &why);
		CHECK(d, "%s: %s", file.c_str(), why.c_str());
		if (!d) continue;
		n++;
		gcomp::Engine e;
		e.openDef(d);
		nds::Pages pages(&be, 1, 640, 480, assets, light);
		pages.setBackLabel("Close");
		pages.setGame(&e);
		pages.render();		// (nothing answered yet)
		CHECK(colours(be, 0, 56) > 3 && colours(be, 420, 480) > 3, "%s: a header and tabs before the game answers", file.c_str());
		for (int i = 0; i < gcomp::NUM_PAGES; i++)
		{
			if (!d->pages[i].present) continue;
			pages.showGamePage(i);
			pages.render();
			feed(e);
			pages.render();
			CHECK(pages.gamePage() == i && colours(be, 64, 410) > 3, "%s: %s drawn", file.c_str(), gcomp::pageIdName(i));
			drawn++;
			for (auto& w : d->pages[i].widgets)		// (a list's first row in full)
				if (w.type == gcomp::Widget::LIST && w.listId < (int)e.snapshot().lists.size() && !e.snapshot().lists[w.listId].empty())
				{
					pages.showGamePage(i, w.listId, 0);
					pages.render();
					break;
				}
		}
	}
	CHECK(n > 0 && drawn >= n, "game files drawn: %d, %d pages", n, drawn);
	fprintf(stderr, "games-test: %d games, %d pages\n", n, drawn);

	// ---- one game, as a player has it, at both sizes ----
	if (part == 0) for (const int W : { 640, 1024 })
	{
		const std::string sz = std::to_string(W);
		SoftBackend b2(W, W * 3 / 4);
		applyTheme(W == 640 ? "dark" : "light", "blue");
		const float s = W / 640.0f;
		gcomp::Engine e;
		std::string why;
		e.openDef(gcomp::loadDef(games + "/golden-sun.json", &why));
		nds::Pages pages(&b2, 1, W, W * 3 / 4, assets, W != 640);
		pages.setBackLabel("Close");
		pages.setGame(&e);
		pages.opened(1);
		pages.render();
		shot(b2, out + "/games-" + sz + "-waiting.ppm");
		feed(e);
		pages.gameChanged();
		for (int i = 0; i < gcomp::NUM_PAGES; i++)
		{
			pages.showGamePage(i);
			pages.render();
			feed(e);
			pages.render();
			shot(b2, out + "/games-" + sz + "-" + gcomp::pageIdName(i) + ".ppm");
		}
		// taps: a tab, a list's row and back out of it, Close
		auto tap = [&](float x, float y) { pages.touchDown((int)(x * s), (int)(y * s), 10); const auto a = pages.touchUp((int)(x * s), (int)(y * s), 60); pages.render(); return a; };
		tap(40, 448);
		CHECK(pages.gamePage() == gcomp::P_STATUS, "the first tab: %d", pages.gamePage());
		// the left stick: the tabs the game has, and round at the ends
		auto push = [&](int x) { pages.stick(x, 0, 100); pages.render(); pages.stick(0, 0, 110); };
		push(1);
		CHECK(pages.gamePage() == gcomp::P_DETAIL, "right: the next tab (%d)", pages.gamePage());
		push(-1); push(-1);
		CHECK(pages.gamePage() == gcomp::P_PROGRESS, "left past the first: the last (%d)", pages.gamePage());
		// the bigger font sizes
		for (const auto z : { nds::TextSize::LARGE, nds::TextSize::LARGEST })
		{
			pages.setTextSize(z);
			for (int i = 0; i < gcomp::NUM_PAGES; i++)
			{
				pages.showGamePage(i);
				pages.render();
				shot(b2, out + "/games-" + sz + (z == nds::TextSize::LARGE ? "-large-" : "-largest-") + gcomp::pageIdName(i) + ".ppm");
			}
		}
		CHECK(tap(600, 28) == nds::Pages::Action::CLOSE, "Close");
	}
	// ---- a fight shows its page and leaves it ----
	if (part == 0)
	{
		const char* const J = R"({"schema":1,"title":"Peel Quest","match":{"code":"PEEL"},"accent":"#40a0f0","quality":"live-unverified","sources":[],
			"vars":{"hp":{"addr":"0x02000000","type":"u8"},"foe":{"addr":"0x02000004","type":"u8"}},"pages":[
			{"id":"status","title":"Hero","widgets":[{"type":"bar","label":"HP","value":"hp","max":9}]},
			{"id":"detail","title":"Detail","reference":true,"widgets":[{"type":"static","text":"Notes."}]},
			{"id":"battle","title":"Fight","when":"foe > 0","widgets":[{"type":"number","label":"Foe","value":"foe"}]},
			{"id":"map","title":"Map","reference":true,"widgets":[{"type":"static","text":"Notes."}]},
			{"id":"bag","title":"Bag","reference":true,"widgets":[{"type":"static","text":"Notes."}]},
			{"id":"collection","title":"Finds","reference":true,"widgets":[{"type":"static","text":"Notes."}]},
			{"id":"progress","title":"Progress","reference":true,"widgets":[{"type":"static","text":"Notes."}]}]})";
		std::string why;
		auto d = gcomp::parseDef(*parseJson(J), &why);
		CHECK(d, "the made-up game: %s", why.c_str());
		if (d)
		{
			gcomp::Engine e;
			e.openDef(d);
			nds::Pages pages(&be, 1, 640, 480, assets, false);
			pages.setGame(&e);
			auto mem = [&](int foe)
			{
				for (int i = 0; i < 2; i++)
				{
					t += 2000;
					std::istringstream in(e.requests(t));
					std::string r, a;
					while (std::getline(in, r))
					{
						unsigned ad; int len;
						if (sscanf(r.c_str(), "READ_CORE_MEMORY %x %d", &ad, &len) != 2) continue;
						char b[32]; snprintf(b, sizeof b, "READ_CORE_MEMORY %x", ad); a += b;
						for (int k2 = 0; k2 < len; k2++) { snprintf(b, sizeof b, " %02X", ad + k2 == 0x02000000 ? 5 : ad + k2 == 0x02000004 ? foe : 0); a += b; }
						a += "\n";
					}
					e.feed(a.data(), a.size());
				}
				pages.gameChanged();
				pages.render();
			};
			mem(0); CHECK(pages.gamePage() == gcomp::P_STATUS, "no fight");
			mem(4); CHECK(pages.gamePage() == gcomp::P_BATTLE, "a fight shows its page");
			mem(0); CHECK(pages.gamePage() == gcomp::P_STATUS, "its end the status");
			mem(4); pages.showGamePage(gcomp::P_BAG); mem(4); CHECK(pages.gamePage() == gcomp::P_BAG, "another page picked in a fight stays");
			mem(0); CHECK(pages.gamePage() == gcomp::P_BAG, "and after it");
		}
	}
	fprintf(stderr, "%s: %d failed\n", fails ? "FAIL" : "ok", fails);
	return fails ? 1 : 0;
}
