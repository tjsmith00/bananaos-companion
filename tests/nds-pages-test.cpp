// The DS Pokémon companion's pages (nds/pages.h) on made-up games (nds-fixture.h): every page and state drawn at both
// panel sizes and in a few themes into PNGs for a look (<out dir>/nds-pages), and the touch handling checked: tabs, rows,
// dragging, the Dex rail, Normal/Shiny, Close, notices and the sprites' frames.
//   nds-pages-test <out dir> <rnds assets> <themes dir>
#define STB_IMAGE_IMPLEMENTATION
#include "../third_party/stb_image.h"
#include "nds-fixture.h"
#include "pictures.h"
#include "test.h"
#include "theme.h"
#include <cmath>
#include <functional>
#include <sys/stat.h>

using namespace banana;
using namespace banana::nds;
using Action = Pages::Action;
using Picture = std::vector<uint32_t>;

// where the pictures go, and where the fonts and the themes are
static std::string OUT, ASSETS, THEMES;

// a panel with the pages on it, and a finger. Places are given as at 640x480, whatever the panel's size
struct Panel
{
	const int w, h;
	const float s;
	SoftBackend be;
	Pages pg;

	explicit Panel(int width, bool light = false) : w(width), h(width * 3 / 4), s(width / 640.0f), be(w, h), pg(&be, 1, w, h, ASSETS, light) { corner(); }

	// the icon's place as BananaOS's overlay puts it (the top-right corner, 2 px of the look in, a 53x53 picture of the
	// look) and BananaDS reports it back: Close goes there
	void corner()
	{
		const int m = (int)std::lround(2 * s), S = (int)std::lround(44 * s), O = (int)std::lround(9 * s);
		pg.setCorner(w - m - (O + S), m, O + S, S + O);
	}
	int px(float v) const { return (int)(v * s); }
	Picture grab() const { return Picture(be.pixels(1), be.pixels(1) + (size_t)w * h); }
	Picture picture() { pg.render(); return grab(); }
	Picture show(const PageData& d, Page page) { pg.setData(d); pg.show(page); return picture(); }
	bool save(const std::string& path) const { return savePng(be, 1, path); }

	Action down(float x, float y, double ms = 0) { return pg.touchDown(px(x), px(y), ms); }
	Action move(float x, float y, double ms = 0) { return pg.touchMove(px(x), px(y), ms); }
	Action up(float x, float y, double ms = 0) { return pg.touchUp(px(x), px(y), ms); }
	Action tap(float x, float y, double from = 0, double to = 0) { down(x, y, from); return up(x, y, to); }
	// from one height to another, in so many steps, starting at a time and taking ms
	Action drag(float x, float y0, float y1, int steps = 8, double from = 0, double ms = 0)
	{
		down(x, y0, from);
		for (int i = 1; i <= steps; i++) move(x, y0 + (y1 - y0) * i / steps, from + ms * i / steps);
		return up(x, y1, from + ms);
	}
	// a tab's middle (the whole width: Close is up in the icon's corner)
	static float tabX(Page p) { return 18 + ((int)p + 0.5f) * (628.0f - 12 - 12) / (int)Page::COUNT; }
	static constexpr float TAB_Y = 448;
};

// a fixture's data with its live state, or its guide, changed
static PageData with(const ndsfx::Fixture& f, const std::function<void(Live&)>& change)
{
	auto l = std::make_shared<Live>(*f.live);
	change(*l);
	PageData d = f.data();
	d.live = l;
	return d;
}
static PageData withGuide(const ndsfx::Fixture& f, const std::function<void(GuideData&)>& change)
{
	auto g = std::make_shared<GuideData>(*f.guide);
	change(*g);
	PageData d = f.data();
	d.guide = g;
	return d;
}

// every page of both games in one look at one size; all: their other states too
static void renderAll(int width, const std::string& look, bool light, bool all, TextSize size = TextSize::NORMAL)
{
	Panel a(width, light);
	Pages& pg = a.pg;
	pg.setTextSize(size);
	// (the menu's fallback font for what Pixelify has no glyph for, as BananaOS sets it)
	if (auto f = rnds::Font::load(ASSETS + "/fonts/fusion-pixel-12px-proportional-zh_hans.ttf")) rnds::setFallbackFont(f, 12, a.s);
	const std::string pre = std::to_string(a.w) + "x" + std::to_string(a.h) + "-" + look + "-";
	auto shot = [&](const std::string& name)
	{
		auto t0 = std::chrono::steady_clock::now();
		pg.render();
		const double first = msSince(t0);
		t0 = std::chrono::steady_clock::now();
		pg.render();	// (the second frame, as the overlay redraws: cached texts and boxes)
		fprintf(stderr, "render %s%s: %.1f ms, again %.1f ms\n", pre.c_str(), name.c_str(), first, msSince(t0));
		CHECK(a.save(OUT + "/" + pre + name + ".png"), "%s", name.c_str());
		return a.grab();
	};
	auto page = [&](Page p, const std::string& name) { pg.show(p); return shot(name); };
	// a page scrolled by dragging: half way, or to its end
	auto half = [&](const std::string& name, float x) { pg.render(); a.drag(x, 400, 200, 1); shot(name); };
	auto end = [&](const std::string& name, float x) { pg.render(); for (int i = 0; i < 6; i++) a.drag(x, 400, 70, 1); shot(name); };

	const ndsfx::Fixture pt = ndsfx::platinum(), b2 = ndsfx::black2();
	pg.setData(pt.data());
	// a tap on the foe's card: its type matchups (weak to, resists, immune) where the moves were; again: the moves
	const Picture moves = page(Page::BATTLE, "pt-battle");
	a.tap(470, 110);
	CHECK(shot("pt-battle-matchups") != moves, "a tap on the foe's card changed nothing");
	a.tap(320, 300);
	CHECK(shot("pt-battle-again") == moves, "a tap on the matchups didn't bring the moves back");
	page(Page::PARTY, "pt-party");
	page(Page::TEAM, "pt-team");
	page(Page::GUIDE, "pt-guide");
	pg.showSpecies(391); shot("pt-dex");
	if (!all) return;
	half("pt-dex-mid", 420);
	end("pt-dex-end", 420);
	pg.show(Page::GUIDE); end("pt-guide-end", 320);
	pg.show(Page::TEAM); end("pt-team-end", 320);
	page(Page::LOG, "pt-log");
	// Here: in Eterna Forest at night (the Platinum fixture is in Eterna City, which has no wild Pokémon)
	pg.setData(with(pt, [](Live& l)
	{
		l.zone = ndsfx::Z_ETERNA_FOREST; l.battle = Battle();
		l.daycare = { l.party[2], l.party[3] };
		l.eggSteps = 180;
		Roamer r; r.species = 481; r.zone = ndsfx::Z_R213; r.level = 50; r.hp = 1; r.active = true;
		l.roamers = { r };
	}));
	page(Page::HERE, "pt-here");
	end("pt-here-end", 320);
	page(Page::BATTLE, "pt-battle-none");
	// (the Party page's end: the evolution watch, the next moves, the effort points here)
	pg.show(Page::PARTY); end("pt-party-scrolled", 400);
	pg.setData(pt.data());
	pg.showSpecies(391);
	pg.render();
	a.tap(342, 241); shot("pt-dex-shiny");
	a.tap(286, 241);
	pg.showSpecies(493); shot("pt-dex-unseen");
	pg.showSpecies(29); shot("pt-dex-sign");
	// Black 2: a wild battle with the catch helper, challenge mode
	pg.setData(b2.data());
	page(Page::BATTLE, "b2-battle-wild");
	a.tap(470, 110); shot("b2-battle-wild-matchups"); a.tap(470, 110);
	{	// a tap on the catch panel opens every ball's chance, and one there goes back
		const Picture panel = shot("b2-battle-wild-again");
		a.tap(180, 360);
		CHECK(shot("b2-battle-balls") != panel, "a tap on the catch panel changed nothing");
		a.tap(300, 300);
		CHECK(shot("b2-battle-wild-back") == panel, "a tap on the balls didn't bring the panel back");
	}
	{	// what it holds; and the Safari Zone: nobody of ours, no moves, and a tap opens nothing
		const Picture bare = shot("b2-battle-wild-bare");
		const uint16_t item = pt.live->party[0].item;
		pg.setData(with(b2, [&](Live& l) { l.battle.foes[0].mon.item = item; }));
		CHECK(shot("b2-battle-wild-holds") != bare, "the wild one's item isn't shown");
		auto inSafari = [&](int angry, int eating, int caught)
		{
			PageData d = with(pt, [&](Live& l)
			{
				Battle& b = l.battle;
				b.kind = BattleKind::WILD; b.trainerId = 0; b.foeParty.clear(); b.ours[0] = Battler();
				b.safari = { true, 27, 438, caught, 7, angry, eating };
				Mon& m = b.foes[0].mon;
				m.hp = m.maxHp; m.item = angry ? item : 0;
				for (int i = 0; i < 6; i++) m.ivs[i] = (uint8_t)(31 - 6 * i);
			});
			auto a2 = std::make_shared<Advice>(*d.advice);
			a2->safariCatch = caught < 0 ? -1 : 32.4f; a2->safariFlee = caught < 0 ? -1 : angry ? 70 : eating ? 5 : 35;
			d.advice = a2;
			return d;
		};
		pg.setData(inSafari(3, 0, 14)); const Picture angry = shot("pt-battle-safari");
		a.tap(470, 110); a.tap(180, 360); a.tap(160, 110);
		CHECK(shot("pt-battle-safari-tapped") == angry, "a tap in the Safari Zone changed the page");
		pg.setData(inSafari(0, 2, 3)); CHECK(shot("pt-battle-safari-eating") != angry, "the same when it eats");
		pg.setData(inSafari(0, 0, -1)); shot("pt-battle-safari-unread");
		pg.setData(b2.data());
	}
	page(Page::HERE, "b2-here");
	end("b2-here-end", 320);
	page(Page::LOG, "b2-log");
	pg.showSpecies(447); shot("b2-dex");
	page(Page::PARTY, "b2-party");
	page(Page::TEAM, "b2-team");
	// a double battle (two foes, compact cards)
	const PageData plain = with(pt, [](Live& l)
	{
		Battle& b = l.battle;
		b.kind = BattleKind::DOUBLE_TRAINER;
		b.ours[1].mon = l.party[1]; b.ours[1].types[0] = NORMAL; b.ours[1].types[1] = FLYING; b.ours[1].present = true;
		b.foes[1].mon = b.foeParty[0]; b.foes[1].mon.hp = 30; b.foes[1].types[0] = b.foes[1].types[1] = GRASS; b.foes[1].present = true;
	});
	PageData dd = plain;
	{
		auto ad = std::make_shared<Advice>(*plain.advice);
		using namespace ndsfx;
		auto& m = ad->moves;
		m[0][1] = { verdict(FLAME_WHEEL, 8, 104, 123, true, true, ""), verdict(MACH_PUNCH, 4, 21, 25, false, true, ""),
			verdict(FURY_SWIPES, 4, 7, 9, false, true, ""), verdict(TAUNT, 4, 0, 0, false, true, "") };
		m[0][0][2].dmgHi = 0; m[0][0][2].note = "no effect";
		m[1][0] = { verdict(WING_ATTACK, 8, 40, 48, true, false, ""), verdict(QUICK_ATTACK, 4, 12, 15, false, true, ""),
			verdict(TACKLE, 4, 15, 18, false, false, ""), verdict(LEER, 4, 0, 0, false, false, "") };
		m[1][1] = m[1][0];
		for (auto& a2 : m) for (auto& f : a2) for (auto& v : f) v.damages = v.move != TAUNT && v.move != LEER;
		dd.advice = ad;
	}
	pg.setData(dd);
	const Picture two = page(Page::BATTLE, "pt-battle-double");
	a.tap(470, 150);	// (the second foe's)
	const Picture second = shot("pt-battle-double-matchups");
	CHECK(second != two, "a tap on the second foe's card changed nothing");
	a.tap(470, 90);		// (the first foe's)
	const Picture first = shot("pt-battle-double-matchups-1");
	CHECK(first != two && first != second, "the first foe's matchups aren't its own");
	a.tap(300, 220);	// (the matchups themselves)
	CHECK(shot("pt-battle-double-again") == two, "a tap on the first foe's matchups didn't bring the moves back");
	{	// one of ours fallen (the DS games keep it there, at 0 HP): the other's moves
		auto l = std::make_shared<Live>(*dd.live);
		l->battle.ours[0].mon.hp = 0;
		PageData w = dd;
		w.live = l;
		pg.setData(w);
		const Picture one = shot("pt-battle-double-fallen");
		a.tap(160, 90);
		CHECK(shot("pt-battle-double-fallen-tap") == one, "the fallen one's moves came up");
		pg.show(Page::PARTY); pg.show(Page::BATTLE);
		pg.setData(dd);
		CHECK(shot("pt-battle-double-risen") == two, "its moves aren't back");
	}
	// two wild ones (smaller cards, over the catch panel)
	{
		auto l = std::make_shared<Live>(*dd.live);
		l->battle.kind = BattleKind::DOUBLE_WILD;
		PageData w = dd;
		w.live = l;
		pg.setData(w); shot("pt-battle-double-wild");
		pg.setData(dd);
	}
	// our second: its moves, then whom to switch to
	a.tap(160, 150);
	const Picture mate = shot("pt-battle-double-mate");
	CHECK(mate != two, "a tap on our second changed nothing");
	a.tap(160, 90);
	CHECK(shot("pt-battle-double-first") == two, "a tap on our first didn't bring its moves back");
	// whom to switch to
	{
		PageData sw = pt.data();
		auto ad = std::make_shared<Advice>(*sw.advice);
		using namespace ndsfx;
		auto one = [](int party, uint16_t mv, Type t, int q, float lo, float hi, uint16_t theirs, float tl, float th, bool fall, bool fast, bool best)
		{
			SwitchVerdict v;
			v.party = party; v.move = mv; v.type = t; v.quarters = q; v.dmgLo = lo; v.dmgHi = hi; v.theirMove = theirs;
			v.takesLo = tl; v.takesHi = th; v.mayFall = fall; v.faster = fast; v.best = best;
			return v;
		};
		ad->switches = { one(1, WING_ATTACK, FLYING, 8, 62, 74, MAGICAL_LEAF, 22, 26, false, false, true),
			one(2, HEADBUTT, NORMAL, 4, 31, 37, GRASS_KNOT, 96, 114, true, false, false), one(3, SPARK, ELECTRIC, 2, 14, 17, MAGICAL_LEAF, 54, 64, false, false, false),
			one(5, 0, NO_TYPE, 4, 0, 0, 0, 0, 0, false, true, false) };
		sw.advice = ad;
		pg.setData(sw);
		const Picture own = page(Page::BATTLE, "pt-battle-own");
		a.tap(160, 110);
		const Picture list = shot("pt-battle-switch");
		CHECK(list != own, "a tap on our card changed nothing");
		a.tap(300, 250);
		CHECK(shot("pt-battle-switch-back") == own, "a tap on the list didn't bring the moves back");
		a.tap(160, 110);
		auto l = std::make_shared<Live>(*sw.live);
		l->battle.ours[0].mon = l->party[1];
		sw.live = l;
		pg.setData(sw);
		shot("pt-battle-switched");
		a.tap(160, 110);
		CHECK(shot("pt-battle-switch-again") != own, "no list for the one switched in");
		a.tap(160, 110);
	}
	// the states before the pages: reading the game, waiting for a save, no data
	PageData d;
	d.reading = true; d.readProgress = 0.42f; d.readWhat = "Sprites: 212 of 493";
	pg.setData(d); shot("state-reading");
	pg.setData(with(pt, [](Live& l) { l = Live(); })); shot("state-waiting");
	pg.setData(PageData()); shot("state-nodata");
	d = pt.data();
	d.journey = std::make_shared<Journey>();
	pg.setData(d); page(Page::LOG, "pt-log-empty");
}

// new data: a second played or a step taken warms only the page that shows it, anything else all of them
static void testWarming()
{
	Panel a(640);
	Pages& pg = a.pg;
	PageData d = ndsfx::platinum().data();
	pg.setData(d);
	while (pg.warmNext()) {}
	auto after = [&](const char* what, int pages, const std::function<void(Live&)>& change)
	{
		auto l = std::make_shared<Live>(*d.live);
		change(*l);
		d.live = l;
		pg.setData(d);
		int n = 0;
		while (pg.warmNext()) n++;
		CHECK(n == pages, "%s: %d pages warmed again, not %d", what, n, pages);
	};
	after("(from here)", (int)Page::COUNT, [](Live& l) { l.money = 1; });
	after("nothing new", 0, [](Live&) {});
	after("a second played", 1, [](Live& l) { l.playSeconds++; });
	after("a step", 1, [](Live& l) { l.mapX++; });
	after("a step in the next second", 2, [](Live& l) { l.playSeconds++; l.mapY++; });
	after("a step with a Repel", 2, [](Live& l) { l.mapX++; l.repelSteps = 99; });
	after("a step with two in the Day Care", 2, [](Live& l) { l.mapX++; l.eggSteps++; for (Mon& m : l.daycare) m.exp++; });
	after("one left in the other Day Care", 1, [](Live& l) { l.otherDaycare.push_back(l.party[0]); });
	after("HP lost", (int)Page::COUNT, [](Live& l) { l.party[0].hp--; });
	after("a move used", (int)Page::COUNT, [](Live& l) { l.party[0].pp[1]--; });
	after("another place", (int)Page::COUNT, [](Live& l) { l.zone++; });
	after("a Ball used", (int)Page::COUNT, [](Live& l) { l.bag[POCKET_BALLS].push_back({ 4, 1 }); });
	after("a battle", (int)Page::COUNT, [](Live& l) { l.battle.kind = l.battle.kind == BattleKind::NONE ? BattleKind::WILD : BattleKind::NONE; });
	after("the foe's stat down", (int)Page::COUNT, [](Live& l) { l.battle.foes[0].stages[1]--; });
	auto j = std::make_shared<Journey>(d.journey ? *d.journey : Journey());
	j->log.push_back(LogEntry());
	d.journey = j;
	after("an entry in the journey", (int)Page::COUNT, [](Live&) {});
	d.journey = std::make_shared<Journey>(*j);
	after("a copy of the same journey", 0, [](Live&) {});
	d.seenNotices.push_back("x:new");
	after("a notice seen", (int)Page::COUNT, [](Live&) {});
}

// what opening the pages shows and marks as seen, the tabs, and the ways back to the game
static void testOpening(int width)
{
	Panel a(width);
	Pages& pg = a.pg;
	const ndsfx::Fixture pt = ndsfx::platinum();
	pg.setData(pt.data());
	CHECK(pg.unseen() == 2, "two notices unseen (%d)", pg.unseen());
	// opened in a battle: the Battle page, whatever the notices are for (HeartGold on the RG DS landed on Guide in a
	// wild battle), and those stay unseen
	pg.opened(0);
	CHECK(pg.page() == Page::BATTLE, "opened in a battle on page %d, not Battle", (int)pg.page());
	CHECK(pg.takeSeen().empty() && pg.unseen() == 2, "notices still unseen after a battle opening");
	// out of the battle: lands on the page an unseen notice is for (the Team page's first), and that notice is reported
	// seen
	pg.setData(with(pt, [](Live& l) { l.battle = Battle{}; }));
	pg.opened(0);
	CHECK(pg.page() == Page::TEAM, "opened on page %d, not Team", (int)pg.page());
	auto seen = pg.takeSeen();
	CHECK(seen.size() == 1 && seen[0] == "pt-catch-zubat", "seen %zu", seen.size());
	CHECK(pg.unseen() == 1, "one left after the Team page (%d)", pg.unseen());
	// draw(): the same picture inside a frame the caller began (the overlay's)
	const Picture shown = a.picture();
	a.be.beginScreen(1); pg.draw(); a.be.endScreen();
	CHECK(a.grab() == shown, "draw() in the overlay's frame");
	// the pages warmed (each drawn on the other screen): the shown one's picture and its touches are as they were
	int warmed = 0;
	while (pg.warmNext()) warmed++;
	CHECK(warmed == (int)Page::COUNT, "%d pages warmed", warmed);
	CHECK(a.picture() == shown, "the shown page unchanged by the warming");
	for (int i = 0; i < (int)Page::COUNT; i++)
	{
		CHECK(a.tap(a.tabX((Page)i), a.TAB_Y) == Action::REDRAW, "tab %d", i);
		CHECK(pg.page() == (Page)i, "tab %d gave page %d", i, (int)pg.page());
		pg.render();
	}
	// the Here notice: seen once its page was shown
	seen = pg.takeSeen();
	CHECK(seen.size() == 1 && seen[0] == "pt-hidden-ef", "Here's notice seen (%zu)", seen.size());
	// Close: its plate in the header's top-right corner, and the icon's corner itself; the bottom-right corner is
	// the Log tab now
	CHECK(a.tap(530, 30) == Action::CLOSE, "Close");
	CHECK(a.tap(638, 2) == Action::CLOSE, "the very corner");
	CHECK(a.tap(600, 450) == Action::REDRAW && pg.page() == Page::LOG, "the bottom-right corner is a tab");
	CHECK(a.tap(470, 30) != Action::CLOSE, "left of Close: the header");
	CHECK(a.tap(600, 75) != Action::CLOSE, "under Close: the page");
	pg.setCorner(a.px(560), 0, a.px(80), a.px(56));
	pg.render();
	CHECK(a.tap(565, 5) == Action::CLOSE, "a wider corner");
	a.corner();
	// no data at all: no crash, the tabs do nothing, Close still closes
	pg.setData(PageData());
	pg.render();
	CHECK(a.tap(a.tabX(Page::BATTLE), a.TAB_Y) == Action::NONE, "no tabs without a game");
	CHECK(a.tap(530, 30) == Action::CLOSE, "Close without a game");
}

// Party: a row picks a member, a drag scrolls and picks nothing
static void testParty(int width)
{
	Panel a(width);
	Pages& pg = a.pg;
	// the row under the finger is lit while it's down, and not once it lifts
	const Picture before = a.show(ndsfx::platinum().data(), Page::PARTY);
	CHECK(a.down(100, 205) == Action::REDRAW, "a press is shown");
	CHECK(a.picture() != before, "the pressed row lit");
	CHECK(a.move(100, 260) == Action::REDRAW, "a drag unlights it");
	a.up(100, 260);
	CHECK(a.picture() == before && pg.partySel() == 0, "nothing picked by a drag");
	// (a tap between a warming and the next drawing goes to the shown page's rows: the warming drew another page)
	pg.setLook(false);
	pg.render();
	CHECK(pg.warmNext(), "a page warmed");
	CHECK(a.tap(100, 58 + 2 * 60 + 27) == Action::REDRAW && pg.partySel() == 2, "party row 3 (%d)", pg.partySel());
	pg.render();
	// a drag scrolls the member's page; a drag isn't a tap
	const float end = pg.scrollMax(Page::PARTY);
	CHECK(end > 0, "the party page scrolls (max %.0f)", end);
	a.drag(420, 380, 200);
	CHECK(pg.scrollOf(Page::PARTY) > 150 && pg.scrollOf(Page::PARTY) < 200, "dragged 180: scroll %.0f", pg.scrollOf(Page::PARTY));
	CHECK(pg.partySel() == 2, "a drag over the rows isn't a tap");
	for (int i = 0; i < 3; i++) a.drag(420, 400, 0);
	pg.render();
	CHECK(pg.scrollOf(Page::PARTY) == end, "clamped at the end: %.0f of %.0f", pg.scrollOf(Page::PARTY), end);
	for (int i = 0; i < 3; i++) a.drag(420, 70, 400);
	CHECK(pg.scrollOf(Page::PARTY) == 0, "back at the top: %.0f", pg.scrollOf(Page::PARTY));
}

// the Dex: how it's reached, its switch, its list and rail, and the evolution family's members
static void testDex(int width)
{
	Panel a(width);
	Pages& pg = a.pg;
	// Team: a Catch now row opens its Dex entry (once the page's notice, a card above the rows, was seen)
	PageData d = ndsfx::platinum().data();
	auto calm = std::make_shared<Advice>(*d.advice);
	calm->notices.clear();
	d.advice = calm;
	a.show(d, Page::TEAM);
	CHECK(a.tap(400, 56 + 2 + 232 + 26 + 20) == Action::REDRAW && pg.page() == Page::DEX && pg.dexSpecies() == 41,
		"catch-now row -> Dex %d (page %d)", pg.dexSpecies(), (int)pg.page());
	// Normal/Shiny, the picture changes
	auto entry = [&](uint16_t species) { pg.showSpecies(species); return a.picture(); };
	const Picture normal = entry(391);
	CHECK(!pg.shiny(), "starts Normal");
	CHECK(a.tap(342, 241) == Action::REDRAW && pg.shiny(), "Shiny");
	CHECK(a.picture() != normal, "the shiny picture differs");
	CHECK(a.tap(286, 241) == Action::REDRAW && !pg.shiny(), "Normal again");
	// the list's rail: its bottom is the end of the Pokédex
	pg.render();
	a.tap(199, 408);
	pg.render();
	a.tap(100, 395);
	CHECK(pg.dexSpecies() >= 480, "rail to the end, a row near 493 picked (%d)", pg.dexSpecies());
	// a row is picked by a finger that lifts where it came down; one that moved on to the next row picks nothing, even
	// when it moved too little to be a drag
	auto picked = [&](float from, float to) { entry(391); a.down(100, from); a.up(100, to); return pg.dexSpecies(); };
	int same = 0, next = 0;
	for (float y = 90; y < 90 + 36; y += 3)
	{
		const uint16_t here = picked(y, y), there = picked(y + 5, y + 5), moved = picked(y, y + 5);
		CHECK(here >= 380 && here < 400 && (there == here || there == here + 1), "the rows at %.0f: %d, then %d", y, here, there);
		CHECK(moved == (here == there ? here : 391), "from row %d to %d: %d picked", here, there, moved);
		(here == there ? same : next)++;
	}
	CHECK(same > 0 && next > 0, "within a row %d times, over its edge %d", same, next);
	// the evolution family's members are taps too: Monferno's entry, scrolled down to them, leads to Chimchar's
	entry(391);
	a.drag(420, 400, 200);
	pg.render();
	CHECK(a.tap(288, 315) == Action::REDRAW && pg.page() == Page::DEX && pg.dexSpecies() == 390, "Chimchar in Monferno's family: %d", pg.dexSpecies());
}

// the Pokédex bits as the RAM reader keeps them (species n at bit n - 1, ram.h): a species seen only through its own bit
// shows its picture, the bit of the species after it doesn't (found on HeartGold on the Plus: Caterpie seen showed as
// Blastoise)
static void testDexBits(int width)
{
	Panel a(width);
	const ndsfx::Fixture f = ndsfx::platinum();
	auto entryWith = [&](int bitIndex)
	{
		a.pg.setData(with(f, [&](Live& l)
		{
			l.dexSeen.assign(64, 0); l.dexCaught.assign(64, 0);
			if (bitIndex >= 0) setBit(l.dexSeen, (size_t)bitIndex);
		}));
		a.pg.showSpecies(41);
		const Picture all = a.picture();
		Picture entry;	// (the entry's panel only: the list beside it names the rows it has seen)
		for (int y = a.px(60); y < a.px(410); y++) entry.insert(entry.end(), all.begin() + y * a.w + a.px(224), all.begin() + y * a.w + a.px(624));
		return entry;
	};
	const Picture none = entryWith(-1), own = entryWith(40), next = entryWith(41);
	CHECK(own != none, "species 41 seen through bit 40 shows it");
	CHECK(next == none, "bit 41 (species 42) leaves 41 unseen");
}

// stat stages in Battler's order (HP, Atk, Def, Speed, SpA, SpD, Acc, Eva): the HP slot is never drawn, Speed is drawn as
// Speed (found on HeartGold on the Plus: String Shot's Speed -1 showed as "SpA -1")
static void testStages(int width)
{
	Panel a(width);
	const ndsfx::Fixture f = ndsfx::platinum();
	auto withStage = [&](int i, int v)
	{
		return a.show(with(f, [&](Live& l)
		{
			for (auto& st : l.battle.ours[0].stages) st = 0;
			if (i >= 0) l.battle.ours[0].stages[i] = (int8_t)v;
		}), Page::BATTLE);
	};
	const Picture plain = withStage(-1, 0), hp = withStage(0, 1), spe = withStage(3, -1), spa = withStage(4, -1);
	CHECK(hp == plain, "the HP stage slot draws nothing");
	CHECK(spe != plain && spe != spa, "Speed -1 and SpA -1 are drawn differently");
}

// what the guide's pages list, and what they leave out
static void testGuidePages(int width)
{
	Panel a(width);
	Pages& pg = a.pg;
	const ndsfx::Fixture f = ndsfx::platinum();
	// the Guide's "along the way": a step of a later stage stays away even when it names this area (HeartGold's post-game
	// Embedded Tower step showed on Route 30 at the start)
	CHECK(f.advice->next && f.guide->milestones.size() > 1, "the fixture has a next goal");
	const Picture without = a.show(f.data(), Page::GUIDE);
	CHECK(a.show(withGuide(f, [&](GuideData& g)
	{
		GuideStep later; later.id = "later-step"; later.title = "A post-game errand"; later.text = "Not yet.";
		later.stage = g.milestones.back().id; later.zones = { f.live->zone };
		g.steps.insert(g.steps.begin(), later);
	}), Page::GUIDE) == without, "a later stage's step isn't shown");
	// Here lists a secret of this place that holds the zone among its zones (a town's houses), as the badge counts it
	// (White 2: "1 secret here" in the player's house in Aspertia, Here showed none)
	auto hereWith = [&](bool secret)
	{
		return a.show(withGuide(f, [&](GuideData& g)
		{
			g.secrets.clear();
			if (!secret) return;
			Secret s; s.id = "town"; s.text = "A gift in this town."; s.zone = (uint16_t)(f.live->zone + 1); s.zones = { f.live->zone };
			g.secrets.push_back(s);
		}), Page::HERE);
	};
	hereWith(false);	// (the first opening shows the fixture's notice card: past it, the page alone)
	const Picture a0 = hereWith(false), b = hereWith(true), a1 = hereWith(false);
	CHECK(a0 == a1 && b != a0, "a secret found through its zones is listed");
	// the notice that raised the badge stays on the page it opened after the logic has dropped it as seen (the session
	// sends Advice without seen notices a tick later: on Platinum "Shinx lives here" never showed on Team)
	PageData d = with(f, [](Live& l) { l.battle = Battle{}; }), dropped = d;	// (out of the battle: a battle opens on Battle)
	auto bare = std::make_shared<Advice>(*f.advice);
	bare->notices.clear();
	dropped.advice = bare;
	const Picture never = a.show(dropped, Page::TEAM);
	pg.setData(d); pg.show(Page::GUIDE); pg.takeSeen(); pg.opened(0);
	CHECK(pg.page() == Page::TEAM, "opened on Team (%d)", (int)pg.page());
	dropped.seenNotices = pg.takeSeen();
	CHECK(!dropped.seenNotices.empty(), "its notice seen");
	pg.setData(dropped);
	CHECK(a.picture() != never, "the notice is still drawn after Advice dropped it");
}

// the sprites' frames: Black 2's animate (the Sprite steps) and wake the overlay when they change
static void testFrames(int width)
{
	Panel a(width);
	Pages& pg = a.pg;
	pg.setData(ndsfx::black2().data());
	pg.showSpecies(447);
	pg.update(1000);
	const Picture first = a.picture();
	const int wake = pg.nextWake(1000);
	CHECK(wake > 0 && wake <= 160, "next frame in %d ms", wake);
	CHECK(!pg.update(1000 + wake - 1) && pg.update(1000 + wake), "update says when");
	CHECK(a.picture() != first, "the next frame is drawn");
	// nothing animated: no wake
	PageData none;
	none.reading = true;
	pg.setData(none);
	pg.render();
	CHECK(pg.nextWake(0) == -1, "no animation, no wake (%d)", pg.nextWake(0));
}

// momentum: a quick drag on the Dex list flings it on after the finger lifts, slowing down and stopping (the RG DS
// validation: a 320 px drag moved 9 rows of 493, no fling); a slow drag doesn't; a tap while it flings fast only stops it
// on the list, a tap anywhere else (a tab) is taken (B2: a tab right after a fast drag needed a second tap)
static void testFling(int width)
{
	Panel a(width);
	Pages& pg = a.pg;
	pg.setData(ndsfx::platinum().data());
	pg.showSpecies(1);
	pg.render();
	auto list = [&] { return pg.scrollOf(Page::DEX, 0); };
	auto flick = [&](double at) { a.drag(100, 380, 200, 6, at, 90); };	// 180 px in 90 ms: 2 px a ms
	flick(1000);
	const float atUp = list();
	CHECK(atUp > 150 && atUp < 200, "the drag itself: %.0f", atUp);
	double t = 1100;
	CHECK(pg.update(t) && pg.nextWake(t) >= 0 && pg.nextWake(t) <= 20, "flinging: frames wanted (%d)", pg.nextWake(t));
	int frames = 0;
	while (pg.update(t += 16) && frames < 1000) { pg.render(); frames++; }
	CHECK(list() > atUp + 300, "flung on: %.0f after %.0f", list(), atUp);
	CHECK(frames > 20 && frames < 400, "and stopped (%d frames)", frames);
	CHECK(pg.nextWake(t) == -1 || pg.nextWake(t) > 100, "no frames wanted once it stopped (%d)", pg.nextWake(t));
	// a slow drag (the finger stops before it lifts): no fling
	a.down(100, 380, 5000);
	a.move(100, 300, 5100);
	a.move(100, 300, 5400);
	a.up(100, 300, 5450);
	const float slow = list();
	CHECK(!pg.update(5500) && !pg.update(5600) && list() == slow, "a slow drag stays where it was let go");
	// a tap on the list while it flings fast stops it and picks nothing
	const uint16_t sel = pg.dexSpecies();
	flick(6000);
	pg.update(6100); pg.update(6116);
	a.tap(100, 200, 6120, 6180);
	const float stopped = list();
	CHECK(pg.dexSpecies() == sel, "the stopping tap picked nothing (%d)", pg.dexSpecies());
	CHECK(!pg.update(6300) && list() == stopped, "stopped by the tap");
	pg.render();
	CHECK(a.tap(100, 200) == Action::REDRAW && pg.dexSpecies() != sel, "the next tap picks a row");
	// a tab tapped while it flings: taken at once
	pg.render();
	flick(7000);
	pg.update(7100); pg.update(7116);
	pg.render();
	CHECK(a.tap(a.tabX(Page::PARTY), a.TAB_Y, 7120, 7170) == Action::REDRAW && pg.page() == Page::PARTY, "a tab right after a fast drag (page %d)",
		(int)pg.page());
}

// Gen V's season: the game's own isn't read (not found in RAM), so Here shows which season its odds are for (the
// handheld's month to begin with) and a tap picks the one the game shows (Black 2 loaded in summer on 2 November)
static void testSeasons(int width)
{
	Panel a(width);
	Pages& pg = a.pg;
	const std::string pre = OUT + "/" + std::to_string(a.w) + "x" + std::to_string(a.h) + "-dark-b2-here-";
	const Picture autumn = a.show(ndsfx::black2().data(), Page::HERE);
	CHECK(pg.season() == 2 && pg.seasonPick() < 0, "Here's odds for the handheld's season (%d)", pg.season());
	CHECK(a.save(pre + "season.png"), "season png");
	// the four seasons in a row at the top of the list (the first row: no notice here), Summer second
	a.tap(628 - 4 * 78 + 78 + 39, 78);
	const Picture summer = a.picture();
	CHECK(pg.season() == 1 && pg.seasonPick() == 1, "Summer picked (%d, %d)", pg.season(), pg.seasonPick());
	CHECK(summer != autumn, "the odds drawn again for summer");
	CHECK(a.save(pre + "summer.png"), "summer png");
	// a game without seasons (Platinum): no switch
	a.show(ndsfx::platinum().data(), Page::HERE);
	CHECK(pg.season() < 0, "no season in Gen IV (%d)", pg.season());
}

// a goal's name with its place: the place once (Platinum's Team page said "Rival Barry: Route 203, Route 203")
static void testGoalNames()
{
	Milestone m; m.name = "Rival Barry: Route 203"; m.place = "Route 203";
	CHECK(goalWithPlace(m) == "Rival Barry: Route 203", "%s", goalWithPlace(m).c_str());
	m.name = "Gardenia"; m.place = "Eterna City";
	CHECK(goalWithPlace(m) == "Gardenia, Eterna City", "%s", goalWithPlace(m).c_str());
	m.name = "Rival: Cheren at the gate"; m.place = "";
	CHECK(goalWithPlace(m) == "Rival: Cheren at the gate", "%s", goalWithPlace(m).c_str());
	m.name = "Team Plasma in the Dreamyard"; m.place = "dreamyard";
	CHECK(goalWithPlace(m) == "Team Plasma in the Dreamyard", "%s", goalWithPlace(m).c_str());
	// (a town's name without its "City": Black 2's Team page said "Plasma Sage Rood in Driftveil, Driftveil City")
	m.name = "Plasma Sage Rood in Driftveil"; m.place = "Driftveil City";
	CHECK(goalWithPlace(m) == "Plasma Sage Rood in Driftveil", "%s", goalWithPlace(m).c_str());
	m.name = "Lake Verity's legend"; m.place = "Lake Valor";
	CHECK(goalWithPlace(m) == "Lake Verity's legend, Lake Valor", "%s", goalWithPlace(m).c_str());
}

static void testGrowth()
{
	// the growth rates at level 100 (and medium fast at 10)
	CHECK(expForLevel(0, 10) == 1000 && expForLevel(0, 100) == 1000000, "medium fast");
	CHECK(expForLevel(1, 100) == 600000 && expForLevel(2, 100) == 1640000, "erratic, fluctuating");
	CHECK(expForLevel(3, 100) == 1059860 && expForLevel(4, 100) == 800000 && expForLevel(5, 100) == 1250000, "medium slow, fast, slow");
	CHECK(expForLevel(3, 1) == 0 && expForLevel(3, 2) == 9, "medium slow's start (%u)", expForLevel(3, 2));
}

// the pictures a theme names (the Glass themes' screens), as BananaOS decodes them
// the left stick (the app's own setting): held for some ms, a turn of the loop every 16, then let go
static void testStick()
{
	Panel a(640);
	Pages& pg = a.pg;
	double t = 1000;
	auto hold = [&](int x, int y, double ms)
	{
		bool drawn = false;
		for (const double end = t + ms; t < end; t += 16) { if (pg.stick(x, y, t) == Pages::Action::REDRAW) { drawn = true; pg.render(); } }
		pg.stick(0, 0, t);
		t += 16;
		return drawn;
	};
	pg.render();
	CHECK(!hold(1, 0, 50) && !hold(0, 1, 50), "nothing to turn without a game");
	ndsfx::Fixture pt = ndsfx::platinum();
	pg.setData(pt.data());
	// left and right: a tab a push, however long it is held, and round at the ends
	pg.show(Page::BATTLE); pg.render();
	CHECK(hold(-1, 0, 1000) && pg.page() == Page::LOG, "left of the first tab is the last (%d)", (int)pg.page());
	CHECK(hold(1, 0, 16) && pg.page() == Page::BATTLE, "and right of that the first (%d)", (int)pg.page());
	CHECK(!hold(0, 1, 300) && pg.page() == Page::BATTLE, "nothing to scroll on the Battle page");
	// Party: up and down pick, one a push, more when held, and stop at the ends
	CHECK(hold(1, 0, 16) && pg.page() == Page::PARTY && pg.partySel() == 0, "Party");
	CHECK(hold(0, 1, 200) && pg.partySel() == 1, "a push down: the second (%d)", pg.partySel());
	CHECK(hold(0, 1, 3000) && pg.partySel() == 5, "held: the last (%d)", pg.partySel());
	CHECK(!hold(0, 1, 100) && hold(0, -1, 16) && pg.partySel() == 4, "no further, and back up (%d)", pg.partySel());
	// right into the details, which up and down then scroll; left back to the list; a finger takes over
	const auto list = a.grab();
	CHECK(hold(1, 0, 16) && pg.page() == Page::PARTY && a.grab() != list, "into the details, and it shows");
	CHECK(hold(0, 1, 320) && pg.partySel() == 4 && pg.scrollOf(Page::PARTY) > 100 && pg.scrollOf(Page::PARTY) < 200, "they scroll (%.0f)", pg.scrollOf(Page::PARTY));
	CHECK(hold(0, 1, 5000) && pg.scrollOf(Page::PARTY) == pg.scrollMax(Page::PARTY), "to their end");
	CHECK(hold(-1, 0, 16) && pg.page() == Page::PARTY && hold(0, -1, 16) && pg.partySel() == 3 && pg.scrollOf(Page::PARTY) == 0, "and back to the list, the next one from its top");
	hold(1, 0, 16);
	pg.touchDown(620, 300, t); pg.touchUp(620, 300, t); pg.render();
	CHECK(hold(0, 1, 16) && pg.partySel() == 4, "a touch gives the list back (%d)", pg.partySel());
	hold(1, 0, 16);
	CHECK(hold(1, 0, 16) && pg.page() == Page::TEAM, "right again: the next tab (%d)", (int)pg.page());
	CHECK(hold(0, 1, 300) && pg.scrollOf(Page::TEAM) > 0, "a page without a list scrolls");
	// one way a push: rolled round to the side on its way, it stays what it began as
	const float was = pg.scrollOf(Page::TEAM);
	for (int i = 0; i < 5; i++, t += 16) pg.stick(0, -1, t);
	for (int i = 0; i < 5; i++, t += 16) pg.stick(1, -1, t);
	for (int i = 0; i < 5; i++, t += 16) pg.stick(1, 0, t);
	pg.stick(0, 0, t);
	CHECK(pg.page() == Page::TEAM && pg.scrollOf(Page::TEAM) < was, "a stick rolled to the side turned the page");
	// not under a finger
	pg.touchDown(300, 300, t);
	CHECK(!hold(1, 0, 16) && !hold(0, 1, 100) && pg.page() == Page::TEAM, "a finger on the page: the stick waits");
	pg.touchUp(300, 300, t);
	// closed by the pad's button under a finger, whose lift never came: opened again, nobody holds the page
	pg.touchDown(300, 300, t);
	pg.opened(t);
	pg.show(Page::TEAM);
	CHECK(hold(1, 0, 16) && pg.page() == Page::HERE, "the stick works again (%d)", (int)pg.page());
	// the Dex: through the list, which comes along, faster after a while; the ends hold
	pg.showSpecies(1); pg.render();
	CHECK(!hold(0, -1, 100) && pg.dexSpecies() == 1, "the first stays");
	for (int i = 0; i < 12; i++) hold(0, 1, 16);
	CHECK(pg.dexSpecies() == 13 && pg.scrollOf(Page::DEX, 0) >= 13 * 36 - 346, "twelve down, in sight (%d, %.0f)", pg.dexSpecies(), pg.scrollOf(Page::DEX, 0));
	hold(0, 1, 10000);
	CHECK(pg.dexSpecies() > 300, "ten seconds go a long way (%d)", pg.dexSpecies());
	hold(0, 1, 10000);
	CHECK(pg.dexSpecies() == 493, "to the last (%d)", pg.dexSpecies());
}

// the Dex in the region's own order: its two to pick from, its numbers and counts, and one it hasn't got
static void testRegionalDex(int width)
{
	Panel a(width);
	Pages& pg = a.pg;
	ndsfx::Fixture pt = ndsfx::platinum();
	pg.setData(pt.data());
	pg.showSpecies(63);
	const Picture national = a.picture();
	pg.setDexRegional(true);
	CHECK(a.picture() == national && pg.scrollOf(Page::DEX, 0) == 62 * 36 - 160, "a game without one: its list as ever");
	// a region of 120: the starters first, Abra its 100th, no Zubat
	std::vector<uint16_t> of(494, 0xffff);
	for (int i = 0; i < 99; i++) of[(size_t)(387 + i)] = (uint16_t)(i + 1);
	of[63] = 100;
	for (int i = 0; i < 20; i++) of[(size_t)(200 + i)] = (uint16_t)(101 + i);
	CHECK(!pt.rom->setRegional("Sinnoh", of, 1, 121) && !pt.rom->setRegional("Sinnoh", of, 0, 120) && pt.rom->regional.empty(), "a number missing: no region's");
	of[64] = 100;
	CHECK(!pt.rom->setRegional("Sinnoh", of, 1, 120), "a number there twice: neither");
	of[64] = 0xffff;
	CHECK(pt.rom->setRegional("Sinnoh", of, 1, 120) && pt.rom->regional[99] == 63, "the region's");
	pg.setDexRegional(false);
	pg.setData(pt.data());
	pg.showSpecies(63);
	const Picture both = a.picture();
	CHECK(both != national, "the two to pick from");
	CHECK(a.tap(60, 76) == Action::REDRAW && pg.dexRegional() && pg.dexSpecies() == 63, "the region's: the same one picked");
	CHECK(pg.scrollOf(Page::DEX, 0) == 99 * 36 - 160, "and in sight (%.0f)", pg.scrollOf(Page::DEX, 0));
	CHECK(a.picture() != both, "its own numbers");
	a.save(OUT + "/" + std::to_string(width) + "x" + std::to_string(width * 3 / 4) + "-dark-dex-regional.png");
	double t = 1000;
	auto push = [&](int y) { pg.stick(0, y, t += 16); pg.stick(0, 0, t += 16); };
	push(1);
	CHECK(pg.dexSpecies() == 200, "down: the next of the region (%d)", pg.dexSpecies());
	pg.showSpecies(41);
	a.picture();
	CHECK(pg.dexSpecies() == 41, "one it hasn't got still has its page");
	push(1);
	CHECK(pg.dexSpecies() == 387, "down from there: the region's first (%d)", pg.dexSpecies());
	CHECK(a.tap(150, 76) == Action::REDRAW && !pg.dexRegional() && pg.dexSpecies() == 387 && pg.scrollOf(Page::DEX, 0) == 386 * 36 - 160, "and the national one again");
	pg.showSpecies(41);
	a.picture();
	a.tap(60, 76);
	CHECK(pg.dexRegional() && pg.dexSpecies() == 387 && pg.scrollOf(Page::DEX, 0) == 0, "picked with one it hasn't got: its first");
}

// a tap on the town map: who lives there, as the Here page shows it, with the caves there to pick from
static void testMapPlaces(int width)
{
	using namespace ndsfx;
	Panel a(width);
	Pages& pg = a.pg;
	Fixture pt = platinum();
	FixtureRom& r = *pt.rom;
	r.locationNames = { "Eterna City", "Route 205" };
	RegionMap m;
	m.name = "Sinnoh"; m.w = 160; m.h = 144; m.gridW = 20; m.gridH = 18; m.cell = 8;
	m.cells.assign(20 * 18, 0xffff);
	m.cells[5 * 20 + 5] = 0;
	m.cells[5 * 20 + 4] = 1;
	r.regionMaps = { m };
	auto spot = [&](uint16_t z, float x, float y) { MapSpot& s = r.zones[z].spot; s.map = 0; s.x = x; s.y = y; s.w = s.h = 8; };
	spot(Z_ETERNA, 40, 40); spot(Z_R205, 32, 40); spot(Z_ETERNA_FOREST, 32, 40); spot(Z_R203, 100, 100);
	r.zones[900] = r.zones[Z_ETERNA_FOREST];	// (the forest's other part, with one more; and a third like the first)
	r.zones[900].encounters.push_back(enc(41, 5, 5, 1));
	r.zones[901] = r.zones[Z_ETERNA_FOREST];
	const std::vector<uint16_t> there = wildZones(r, 0, 36, 44);
	CHECK(there == (std::vector<uint16_t>{ Z_R205, Z_ETERNA_FOREST, 900 }), "the place first, then what is there, the same one once (%zu)", there.size());
	std::string name;
	CHECK(wildZones(r, 0, 44, 44, &name).empty() && name == "Eterna City" && wildZones(r, 1, 36, 44, &name).empty() && name.empty(), "nobody, and no such map");
	// a bent route's rectangle holds squares that aren't its
	r.zones[Z_R205].spot.w = r.zones[Z_R205].spot.h = 24;
	CHECK(wildZones(r, 0, 44, 44).empty() && wildZones(r, 0, 36, 60).empty(), "a town and an empty square in a route's bend");
	// a map in two layers, the caves on the second: both told by either
	r.regionMaps.push_back(m);
	r.regionMaps[1].cells.assign(20 * 18, 0xffff);
	for (uint16_t z : { (uint16_t)Z_ETERNA_FOREST, (uint16_t)900, (uint16_t)901 }) r.zones[z].spot.map = 1;
	CHECK(wildZones(r, 0, 36, 44, &name) == there && name == "Route 205" && wildZones(r, 1, 36, 44) == there, "two layers");
	r.regionMaps[1].name = "Kanto";
	CHECK(wildZones(r, 0, 36, 44).size() == 1 && wildZones(r, 1, 36, 44).size() == 2, "two maps");
	r.regionMaps.pop_back();
	for (uint16_t z : { (uint16_t)Z_ETERNA_FOREST, (uint16_t)900, (uint16_t)901 }) r.zones[z].spot.map = 0;
	// (the picture is drawn at twice its size on the small panel, from 160, 93)
	const float k = width == 640 ? 2 : std::floor(346 * a.s / 144) / a.s, ox = 12 + (616 - 160 * k) / 2, oy = 60 + (354 - 144 * k) / 2;
	auto tapMap = [&](float x, float y) { return a.tap(ox + x * k, oy + y * k); };
	a.show(pt.data(), Page::HERE);
	const Picture own = a.show(pt.data(), Page::HERE);	// (its notices are told once)
	a.show(pt.data(), Page::MAP);
	CHECK(tapMap(44, 44) == Action::REDRAW && pg.page() == Page::MAP && pg.placeShown() < 0, "a town without any is only named");
	a.picture();
	a.save(OUT + "/" + std::to_string(width) + "x" + std::to_string(width * 3 / 4) + "-dark-map-none.png");
	CHECK(tapMap(36, 44) == Action::REDRAW && pg.page() == Page::HERE && pg.placeShown() == Z_R205, "a route: who lives there");
	CHECK(a.picture() != own, "and not where the player is");
	a.save(OUT + "/" + std::to_string(width) + "x" + std::to_string(width * 3 / 4) + "-dark-map-place.png");
	// the chips: back to the map, the route, the forest's two
	bool forest = false, second = false;
	for (float x = 20; x < 628; x += 10) { a.tap(x, 74); forest |= pg.placeShown() == Z_ETERNA_FOREST; second |= pg.placeShown() == 900; if (pg.page() != Page::HERE) { pg.show(Page::MAP); pg.render(); tapMap(36, 44); } pg.render(); }
	CHECK(forest && second, "the forest's two parts to pick from");
	CHECK(a.tap(40, 74) == Action::REDRAW && pg.page() == Page::MAP, "back to the map");
	pg.render();
	tapMap(36, 44);
	pg.render();
	CHECK(a.tap(Panel::tabX(Page::HERE), Panel::TAB_Y) == Action::REDRAW && pg.placeShown() < 0 && a.picture() == own, "the Here tab: where the player is");
	// one long enough to scroll leaves the player's own page at its top
	for (int i = 0; i < 12; i++) r.zones[Z_R205].encounters.push_back(enc((uint16_t)(1 + i), 5, 5, 1));
	pg.show(Page::MAP);
	pg.render();
	tapMap(36, 44);
	pg.render();
	a.drag(300, 380, 100);
	CHECK(pg.scrollOf(Page::HERE) > 100, "scrolled (%.0f)", pg.scrollOf(Page::HERE));
	pg.show(Page::HERE);
	CHECK(pg.scrollOf(Page::HERE) == 0 && a.picture() == own, "the player's own from its top");
	// where the player is themself: that part first
	PageData d = with(pt, [](Live& l) { l.zone = 900; });
	a.show(d, Page::MAP);
	tapMap(36, 44);
	CHECK(pg.placeShown() == 900, "the part the player is in");
	// (a notice for the Here page isn't seen by looking at another place)
	pg.takeSeen();
	a.show(pt.data(), Page::MAP);
	pg.takeSeen();
	tapMap(36, 44);
	pg.render();
	CHECK(pg.takeSeen().empty(), "no notice seen");
}

static rnds::Bitmap stbLoad(const std::string& path)
{
	rnds::Bitmap b;
	int w, h, n;
	unsigned char* px = stbi_load(path.c_str(), &w, &h, &n, 4);
	if (!px) return b;
	b.w = w; b.h = h;
	b.px.assign(px, px + (size_t)w * h * 4);
	stbi_image_free(px);
	return b;
}

int main(int argc, char** argv)
{
	if (argc < 4) { fprintf(stderr, "FAIL usage: nds-pages-test <out dir> <rnds assets> <themes dir>\n"); return 2; }
	OUT = std::string(argv[1]) + "/nds-pages"; ASSETS = argv[2]; THEMES = argv[3];
	mkdir(OUT.c_str(), 0755);
	rnds::setDecoder(stbLoad);
	testGoalNames();
	testGrowth();
	applyTheme("dark", "yellow");
	testWarming();
	testStick();
	for (int w : { 640, 1024 })
	{
		testOpening(w);
		testParty(w);
		testDex(w);
		testDexBits(w);
		testRegionalDex(w);
		testMapPlaces(w);
		testStages(w);
		testGuidePages(w);
		testFrames(w);
		testFling(w);
		testSeasons(w);
		renderAll(w, "dark", false, true);
	}
	// the player's bigger font sizes: every page and state
	renderAll(640, "dark-large", false, true, TextSize::LARGE);
	renderAll(640, "dark-largest", false, true, TextSize::LARGEST);
	renderAll(1024, "dark-largest", false, true, TextSize::LARGEST);
	// the theme's palette and accent: light, a user theme (Ocean), another accent
	const bool light = applyTheme("light", "yellow") == "light";
	renderAll(1024, "light", light, false);
	renderAll(640, "light", light, false);
	auto theme = [&](int w, const char* name) { renderAll(w, name, applyTheme("file:" + THEMES + "/" + name + ".json", "yellow") == "light", false); };
	theme(1024, "ocean");
	// the Glass themes: the panels frosted glass over the theme's picture, in Inter (as their Settings)
	theme(640, "glass-dark");
	CHECK(glassLook.blur > 0, "Glass dark's panels are glass");
	theme(1024, "glass-light");
	// Plaza: its Settings' white (or slate) panels, in Nunito
	theme(640, "plaza-light");
	theme(640, "plaza-dark");
	applyTheme("dark", "pink");
	renderAll(640, "pink", false, false);
	return report("nds-pages-test");
}
