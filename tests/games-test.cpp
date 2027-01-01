// The other games' pages (src/nds/gamepages.inc): every page of every game file drawn, with made-up answers from the
// "emulator" and before any came; what a tap and a fight do. Pictures of one game, at both panel sizes, in the output folder.
//   games-test <out> <assets> <games> [part parts]
#include "gamecomp.h"
#include "nds/pages.h"
#include "emulator.h"
#include "pictures.h"
#include "test.h"
#include "theme.h"
#include <functional>
#include <set>

using namespace banana;

// the emulator's side, its clock going on 2 s a set: what the engine asks for, from a memory of byteAt(address)
static double t = 0;
static void feed(gcomp::Engine& e, const std::function<uint8_t(uint32_t)>& byteAt, int sets)
{
	for (int i = 0; i < sets; i++)
	{
		t += 2000;
		const std::string a = answerReads(e.requests(t), [&](uint32_t at, size_t n)
		{
			std::vector<uint8_t> v(n);
			for (size_t k = 0; k < n; k++) v[k] = byteAt(at + (uint32_t)k);
			return v;
		});
		if (!a.empty()) e.feed(a.data(), a.size());
	}
}
// every byte of memory: the address's own mixture (small numbers, so that lists have rows and pointers mostly don't lead anywhere)
static uint8_t mixture(uint32_t a) { return (uint8_t)((a & 3) ? 0 : ((a >> 2) * 7 + 3) % 9); }

static std::vector<uint32_t> grab(const SoftBackend& be) { return { be.pixels(1), be.pixels(1) + (size_t)be.width() * be.height() }; }
// how many colours there are between two heights
static size_t colours(const SoftBackend& be, int y0, int y1)
{
	const uint32_t* p = be.pixels(1);
	return std::set<uint32_t>(p + y0 * be.width(), p + y1 * be.width()).size();
}

// every page of every game file (one in parts of them, from part on)
static void testEveryGame(const std::string& assets, const std::string& games, int part, int parts)
{
	const bool light = applyTheme("dark", "yellow") == "light";
	std::ifstream idx(games + "/index.tsv");
	int n = 0, drawn = 0, k = 0, rows = 0;
	SoftBackend be(640, 480);
	for (std::string l; std::getline(idx, l);)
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
			feed(e, mixture, 3);
			pages.render();
			CHECK(pages.gamePage() == i && colours(be, 64, 410) > 3, "%s: %s drawn", file.c_str(), gcomp::pageIdName(i));
			drawn++;
			for (auto& w : d->pages[i].widgets)		// (a list's first row in full)
				if (w.type == gcomp::Widget::LIST && w.listId < (int)e.snapshot().lists.size() && !e.snapshot().lists[w.listId].empty())
				{
					const auto list = grab(be);
					pages.showGamePage(i, w.listId, 0);
					pages.render();
					CHECK(grab(be) != list, "%s: %s: a row in full", file.c_str(), gcomp::pageIdName(i));
					rows++;
					break;
				}
		}
	}
	CHECK(n > 0 && drawn >= n, "game files drawn: %d, %d pages", n, drawn);
	fprintf(stderr, "games-test: %d games, %d pages, %d rows in full\n", n, drawn, rows);
}

// one game, as a player has it, at a panel's size
static void testOneGame(const std::string& out, const std::string& assets, const std::string& games, int W)
{
	const std::string shots = out + "/games-" + std::to_string(W) + "-";
	SoftBackend be(W, W * 3 / 4);
	applyTheme(W == 640 ? "dark" : "light", "blue");
	const float s = W / 640.0f;
	gcomp::Engine e;
	std::string why;
	auto d = gcomp::loadDef(games + "/golden-sun.json", &why);
	CHECK(d, "%s", why.c_str());
	if (!d) return;
	e.openDef(d);
	nds::Pages pages(&be, 1, W, W * 3 / 4, assets, W != 640);
	pages.setBackLabel("Close");
	pages.setGame(&e);
	pages.opened(1);
	pages.render();
	CHECK(savePng(be, 1, shots + "waiting.png"));
	feed(e, mixture, 3);
	pages.gameChanged();
	for (int i = 0; i < gcomp::NUM_PAGES; i++)
	{
		pages.showGamePage(i);
		pages.render();
		feed(e, mixture, 3);
		pages.render();
		CHECK(savePng(be, 1, shots + gcomp::pageIdName(i) + ".png"));
	}
	// taps: a tab, Close
	auto tap = [&](float x, float y)
	{
		pages.touchDown((int)(x * s), (int)(y * s), 10);
		const auto a = pages.touchUp((int)(x * s), (int)(y * s), 60);
		pages.render();
		return a;
	};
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
			CHECK(savePng(be, 1, shots + (z == nds::TextSize::LARGE ? "large-" : "largest-") + gcomp::pageIdName(i) + ".png"));
		}
	}
	CHECK(tap(600, 28) == nds::Pages::Action::CLOSE, "Close");
}

// a fight shows its page and leaves it
static void testFight(const std::string& assets)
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
	if (!d) return;
	gcomp::Engine e;
	SoftBackend be(640, 480);
	e.openDef(d);
	nds::Pages pages(&be, 1, 640, 480, assets, false);
	pages.setGame(&e);
	auto mem = [&](uint8_t foe)
	{
		feed(e, [&](uint32_t at) { return at == 0x02000000 ? 5 : at == 0x02000004 ? foe : 0; }, 2);
		pages.gameChanged();
		pages.render();
	};
	mem(0); CHECK(pages.gamePage() == gcomp::P_STATUS, "no fight");
	mem(4); CHECK(pages.gamePage() == gcomp::P_BATTLE, "a fight shows its page");
	mem(0); CHECK(pages.gamePage() == gcomp::P_STATUS, "its end the status");
	mem(4); pages.showGamePage(gcomp::P_BAG); mem(4); CHECK(pages.gamePage() == gcomp::P_BAG, "another page picked in a fight stays");
	mem(0); CHECK(pages.gamePage() == gcomp::P_BAG, "and after it");
}

int main(int argc, char** argv)
{
	if (argc < 4) { fprintf(stderr, "FAIL usage: games-test <out> <assets> <games> [part parts]\n"); return 2; }
	const std::string out = argv[1], assets = argv[2], games = argv[3];
	const int part = argc > 5 ? atoi(argv[4]) : 0, parts = argc > 5 ? atoi(argv[5]) : 1;
	gcomp::setSystemsDir(games + "/systems");
	testEveryGame(assets, games, part, parts);
	if (part == 0)
	{
		for (int w : { 640, 1024 }) testOneGame(out, assets, games, w);
		testFight(assets);
	}
	return report("games-test");
}
