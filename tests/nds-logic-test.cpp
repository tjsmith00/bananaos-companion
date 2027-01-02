// The DS Pokémon companion's advice (nds/logic.h) on a small made-up RomData: the damage formula against the worked
// examples of the games' mechanics (Bulbapedia's "Damage" and "Stat" pages), catch chances, milestones, the TM and
// evolution helpers, and the whole Advice for a battle and a team. And the Session (nds/session.h) that keeps a
// playthrough: its journey, its file on the card, challenge mode, its own thread.
#include "nds/logic.h"
#include "nds/session.h"
#include "emulator.h"
#include "nds-fakerom.h"
#include "test.h"
#include <cmath>
#include <csignal>
#include <cstring>
#include <sys/resource.h>
#include <unistd.h>

using namespace banana::nds;

static Species mk(const char* name, Type t1, Type t2, std::array<uint8_t, 6> base, uint8_t rate)
{
	Species s;
	s.name = name; s.types[0] = t1; s.types[1] = t2;
	for (int i = 0; i < 6; i++) s.base[i] = base[i];
	s.catchRate = rate;
	return s;
}
static MoveData mv(const char* n, Type t, MoveCategory c, int power, int prio = 0)
{
	MoveData m; m.name = n; m.type = t; m.cat = c; m.power = (uint8_t)power; m.priority = (uint8_t)(int8_t)prio; m.pp = 10;
	return m;
}

static FakeRom rom(Gen g)
{
	FakeRom r;
	r.game.gen = g;
	r.species.resize(650);
	r.species[25] = mk("Pikachu", ELECTRIC, ELECTRIC, { 35, 55, 30, 90, 50, 40 }, 190);
	r.species[74] = mk("Geodude", ROCK, GROUND, { 40, 80, 100, 20, 30, 30 }, 255);
	r.species[92] = mk("Gastly", GHOST, POISON, { 30, 35, 30, 80, 100, 35 }, 190);
	r.species[129] = mk("Magikarp", WATER, WATER, { 20, 10, 55, 80, 15, 20 }, 255);
	r.species[387] = mk("Turtwig", GRASS, GRASS, { 55, 68, 64, 31, 45, 55 }, 45);
	r.species[387].evolutions.push_back({ 4, 18, 388, "level 18" });
	r.species[387].tms = { 53 };
	r.species[388] = mk("Grotle", GRASS, GRASS, { 75, 89, 85, 36, 55, 65 }, 45);
	r.species[445] = mk("Garchomp", DRAGON, GROUND, { 108, 130, 95, 102, 80, 85 }, 45);
	r.species[471] = mk("Glaceon", ICE, ICE, { 65, 60, 110, 65, 130, 95 }, 45);
	r.moves.resize(600);
	r.moves[33] = mv("Tackle", NORMAL, MoveCategory::PHYSICAL, 35);
	r.moves[45] = mv("Growl", NORMAL, MoveCategory::STATUS, 0);
	r.moves[75] = mv("Razor Leaf", GRASS, MoveCategory::PHYSICAL, 55);
	r.moves[85] = mv("Thunderbolt", ELECTRIC, MoveCategory::SPECIAL, 95);
	r.moves[89] = mv("Earthquake", GROUND, MoveCategory::PHYSICAL, 100);
	r.moves[98] = mv("Quick Attack", NORMAL, MoveCategory::PHYSICAL, 40, 1);
	r.moves[423] = mv("Ice Fang", ICE, MoveCategory::PHYSICAL, 65);
	r.moves[202] = mv("Giga Drain", GRASS, MoveCategory::SPECIAL, 60);
	r.tmMoves.assign(100, 0);
	r.tmMoves[52] = 202;	// TM53 Giga Drain (in this made-up ROM)
	Trainer roark; roark.id = 7; roark.name = "Roark"; roark.cls = "Leader";
	roark.team = { { 74, 0, 12, { 33 } }, { 74, 0, 14, { 33 } } };
	r.trainers[7] = roark;
	Location rt; rt.id = 30; rt.name = "Route 30";
	rt.encounters = { { 129, 5, 10, 60, EncounterKind::SURF }, { 92, 10, 12, 20, EncounterKind::GRASS, TimeOfDay::NIGHT } };
	r.zones[30] = rt;
	return r;
}

static void testDamage()
{
	for (Gen g : { Gen::IV, Gen::V })
	{
		FakeRom r = rom(g);
		// the worked example: Lv 75 Glaceon (Atk 123) uses Ice Fang on Garchomp (Def 163): 168-196
		Fighter a, d;
		a.species = 471; a.level = 75; a.stats[0] = 123; a.types[0] = ICE; a.types[1] = NO_TYPE;
		d.species = 445; d.level = 75; d.stats[1] = 163; d.types[0] = DRAGON; d.types[1] = GROUND; d.hp = d.maxHp = 250;
		DamageRange x = damage(g, r.moves[423], a, d);
		CHECK(x.lo == 168 && x.hi == 196 && x.quarters == 16 && x.stab);
		// Earthquake on a Levitate foe; Tackle on a Ghost; Scrappy's Tackle does hit it
		Fighter lev = d; lev.ability = 26;
		CHECK(damage(g, r.moves[89], a, lev).quarters == 0);
		Fighter gh = d; gh.types[0] = GHOST; gh.types[1] = POISON;
		CHECK(damage(g, r.moves[33], a, gh).quarters == 0);
		Fighter scrappy = a; scrappy.ability = 113;
		CHECK(damage(g, r.moves[33], scrappy, gh).hi > 0);
		// a burn halves physical damage; status moves do none
		Fighter burnt = a; burnt.status = 0x10;
		const DamageRange b = damage(g, r.moves[423], burnt, d);
		CHECK(b.hi < x.hi * 6 / 10 && b.hi > x.hi * 4 / 10);
		CHECK(damage(g, r.moves[45], a, d).hi == 0);
		// stages: +2 Atk doubles it (about), -1 Def of the foe raises it
		Fighter up = a; up.stages[1] = 2;
		CHECK(std::abs(damage(g, r.moves[423], up, d).hi - 2 * x.hi) <= 8);
	}
	// speed: paralysis quarters it; priority beats speed
	Fighter f; f.stats[2] = 100; f.status = 0x40;
	CHECK(effectiveSpeed(f) == 25);
	f.status = 0; f.stages[3] = 1;
	CHECK(effectiveSpeed(f) == 150);
	FakeRom r = rom(Gen::IV);
	Fighter slow, fast; slow.stats[2] = 10; fast.stats[2] = 200;
	CHECK(movesFirst(r.moves[98], slow, r.moves[33], fast) == 1);
	CHECK(movesFirst(r.moves[33], slow, r.moves[33], fast) == -1);
	CHECK(movesFirst(r.moves[33], slow, r.moves[33], slow) == 0);
}

static void testCatch()
{
	FakeRom r4 = rom(Gen::IV), r5 = rom(Gen::V);
	Mon w; w.species = 387; w.level = 5; w.hp = w.maxHp = 20;
	CatchContext c;
	// catch rate 45 at full HP in a Poké Ball: about a / 255 = 15 / 255 in Gen IV, (15/255)^0.75 in Gen V
	CHECK(std::fabs(catchChance(Gen::IV, r4, w, 4, c) - 0.0625f) < 0.002f);
	CHECK(std::fabs(catchChance(Gen::V, r5, w, 4, c) - 0.1194f) < 0.003f);
	CHECK(catchChance(Gen::IV, r4, w, 1, c) == 1.0f);	// Master Ball
	// lower HP and sleep raise it; Ultra Ball doubles the rate
	Mon low = w; low.hp = 1; low.status = 2;
	CHECK(catchChance(Gen::IV, r4, low, 4, c) > 0.3f);
	CHECK(catchChance(Gen::IV, r4, w, 2, c) > catchChance(Gen::IV, r4, w, 3, c));
	// Net Ball on a Water type x3; Dusk Ball at night x3.5; Quick Ball only on the first turn
	Mon karp; karp.species = 129; karp.level = 5; karp.hp = karp.maxHp = 20;
	float m = 0;
	catchChance(Gen::IV, r4, karp, 6, c, &m); CHECK(m == 3);
	catchChance(Gen::IV, r4, w, 6, c, &m); CHECK(m == 1);
	c.time = TimeOfDay::NIGHT; catchChance(Gen::V, r5, w, 13, c, &m); CHECK(m == 3.5f);
	c.turn = 2; catchChance(Gen::V, r5, w, 15, c, &m); CHECK(m == 1);
	c.turn = 1; catchChance(Gen::V, r5, w, 15, c, &m); CHECK(m == 5);
	catchChance(Gen::IV, r4, w, 15, c, &m); CHECK(m == 4);
	c.turn = 11; catchChance(Gen::V, r5, w, 10, c, &m); CHECK(m == 4);
	catchChance(Gen::IV, r4, w, 8, c, &m); CHECK(std::fabs(m - 3.5f) < 0.01f);	// Nest Ball, Lv 5: (40-5)/10
}

// the catch chances in a battle: where the wild Pokémon was met and the turn, as far as the place's encounters and the PP
// it used tell (players' report, 2027-01-02: dark grass wasn't counted)
// the moves whose power, type or damage the game works out (moveUse)
static void testMovePowers()
{
	struct At { Mon m; Fighter a, d; FakeRom r; };
	auto use = [](Gen g, uint16_t id, const char* name, int stored, auto change, const char* hack = "")
	{
		At x{ Mon(), Fighter(), Fighter(), rom(g) };
		x.r.game.hack = hack; x.r.game.modern = *hack != 0;
		if (x.r.moves.size() <= id) x.r.moves.resize(id + 1u);
		MoveData& mv = x.r.moves[id];
		mv.name = name; mv.type = NORMAL; mv.cat = MoveCategory::PHYSICAL; mv.power = (uint8_t)stored;
		x.m.moves[0] = id; x.m.pp[0] = 5; x.m.species = 387; x.m.level = 50;
		for (Fighter* f : { &x.a, &x.d }) { f->level = 50; f->hp = f->maxHp = 100; for (auto& s : f->stats) s = 100; }
		x.a.species = 387; x.d.species = 129;
		x.r.species[387].weight = 1000; x.r.species[129].weight = 250;
		change(x);
		const MoveUse u = moveUse(x.r, x.m, 0, 200, x.a, x.d);
		return std::make_pair(u, damage(g, u, x.a, x.d));
	};
	auto same = [](At&) {};
	auto power = [&](Gen g, uint16_t id, auto change) { return (int)use(g, id, "Move", 1, change).first.move.power; };
	// by the foe's weight: 25.0 kg is over the step in Gen V and the GBA games, not in Gen IV
	EQ(power(Gen::V, 447, same), 60); EQ(power(Gen::IV, 447, same), 40); EQ(power(Gen::III, 67, same), 60);
	EQ(power(Gen::IV, 447, [](At& x) { x.r.species[129].weight = 2100; }), 120);
	EQ(power(Gen::IV, 447, [](At& x) { x.r.species[129].weight = 0; }), 1);		// (not known: as before)
	EQ(power(Gen::V, 484, same), 100); EQ(power(Gen::V, 535, [](At& x) { x.r.species[129].weight = 200; }), 120);
	// by Speed, with its stages
	EQ(power(Gen::IV, 360, [](At& x) { x.a.stats[2] = 50; }), 51);
	EQ(power(Gen::IV, 360, [](At& x) { x.a.stats[2] = 5; }), 150);
	EQ(power(Gen::IV, 360, [](At& x) { x.d.stages[3] = 2; }), 51);
	EQ(power(Gen::V, 486, [](At& x) { x.d.stats[2] = 30; }), 120);
	// by HP: ours (the bar's 64 steps in Gen IV, 48 in the others), the foe's
	EQ(power(Gen::IV, 175, [](At& x) { x.a.hp = 20; }), 100); EQ(power(Gen::V, 179, [](At& x) { x.a.hp = 20; }), 100);
	EQ(power(Gen::IV, 175, [](At& x) { x.a.hp = 9; }), 150); EQ(power(Gen::V, 175, same), 20);
	EQ(power(Gen::IV, 378, [](At& x) { x.d.hp = 50; }), 61); EQ(power(Gen::V, 462, [](At& x) { x.d.hp = 50; }), 60);
	EQ(use(Gen::IV, 284, "Eruption", 150, [](At& x) { x.a.hp = 50; }).first.move.power, 75);
	// by friendship, stages, the last PP
	EQ(power(Gen::IV, 216, same), 80); EQ(power(Gen::IV, 218, same), 22);
	EQ(power(Gen::IV, 386, [](At& x) { x.d.stages[1] = 2; x.d.stages[2] = -1; }), 100);
	EQ(power(Gen::IV, 376, [](At& x) { x.m.pp[0] = 1; }), 200); EQ(power(Gen::IV, 376, same), 40);
	// Hidden Power: the IVs' type and power, and in the GBA games the type's own category
	for (Gen g : { Gen::III, Gen::V })
	{
		auto hp = use(g, 237, "Hidden Power", 1, [](At& x) { for (auto& v : x.m.ivs) v = 30; x.r.moves[237].cat = MoveCategory::SPECIAL; });
		EQ(hp.first.move.type, FIGHTING); EQ(hp.first.move.power, 70);
		CHECK(hp.first.move.cat == (g == Gen::III ? MoveCategory::PHYSICAL : MoveCategory::SPECIAL));
	}
	// damage no stat changes; not on a type it can't touch
	auto hurts = [&](Gen g, uint16_t id, auto change) { const DamageRange r = use(g, id, "Move", 1, change).second; return std::make_pair(r.lo, r.hi); };
	CHECK(hurts(Gen::IV, 69, same) == std::make_pair(50, 50) && hurts(Gen::IV, 49, same) == std::make_pair(20, 20));
	CHECK(hurts(Gen::IV, 162, [](At& x) { x.d.hp = 31; }) == std::make_pair(15, 15) && hurts(Gen::IV, 149, same) == std::make_pair(25, 75));
	CHECK(hurts(Gen::V, 283, [](At& x) { x.a.hp = 30; }) == std::make_pair(70, 70) && hurts(Gen::V, 283, same).second == 0);
	CHECK(hurts(Gen::IV, 162, [](At& x) { x.d.types[0] = GHOST; }).second == 0);
	const DamageRange mag = use(Gen::IV, 222, "Magnitude", 1, same).second;
	CHECK(mag.lo > 0 && mag.hi > 5 * mag.lo);
	// one-hit KOs: the chance, or why not
	CHECK(use(Gen::IV, 12, "Guillotine", 1, [](At& x) { x.d.level = 40; }).second.note == "KO, 40% to hit");
	CHECK(use(Gen::IV, 12, "Guillotine", 1, [](At& x) { x.d.level = 51; }).second.note == "fails: its level is higher");
	// Explosion: half the Defence up to Gen IV, and in Glazed; not in Gen V or the newer hacks
	auto boom = [&](Gen g, const char* hack) { return use(g, 153, "Explosion", 250, same, hack).second.hi; };
	CHECK(boom(Gen::IV, "") > 3 * boom(Gen::V, "") / 2 && boom(Gen::III, "glazed-unofficial") > 3 * boom(Gen::III, "gaia") / 2);
	// a hack has its own numbers: the name tells (Unbound's 378 is Gunk Shot, its Gyro Ball 510)
	EQ(use(Gen::III, 378, "Gunk Shot", 120, same, "unbound").first.move.power, 120);
	EQ(use(Gen::III, 510, "Gyro Ball", 1, same, "unbound").first.move.power, 26);
	CHECK(use(Gen::III, 49, "SonicBoom", 65, same, "glazed").first.fixedLo < 0);	// (an ordinary move there)
}

// each game's balls, as its own code has them (the multipliers)
static void testBallRules()
{
	struct Ask { const char* hack; uint16_t ball; float want; };
	auto mult = [](Gen g, const char* hack, uint16_t ball, auto change)
	{
		auto r = std::make_shared<FakeRom>(rom(g));
		r->game.hack = hack; r->game.modern = *hack != 0;
		r->species[129].weight = 3500; r->species[129].types[0] = r->species[129].types[1] = WATER;
		Mon wild; wild.species = 129; wild.level = 25; wild.hp = wild.maxHp = 60;
		CatchContext c; c.turn = 3; c.caughtBefore = true; c.fishing = c.surfingOrFishing = true; c.time = TimeOfDay::NIGHT;
		change(*r, wild, c);
		float m = 0;
		const float p = catchChance(g, *r, wild, ball, c, &m);
		return std::make_pair(m, p);
	};
	auto same = [](RomData&, Mon&, CatchContext&) {};
	auto near = [](float a, float b) { return std::fabs(a - b) < 0.01f; };
	const Ask asks[] = {
		// Net, Dive, Nest (level 25), Repeat, Timer (2 turns done), Dusk (at night), Lure (fishing)
		{ "", 6, 3 }, { "", 7, 1 }, { "", 8, 1.5f }, { "", 9, 3 }, { "", 10, 1.2f },
		{ "glazed", 7, 1 }, { "gaia", 7, 1 }, { "gaia", 13, 1 },
		{ "unbound", 6, 3.5f }, { "unbound", 7, 3.5f }, { "unbound", 8, 1.6f }, { "unbound", 10, 1.6f }, { "unbound", 13, 3.5f },
		{ "heart-and-soul", 9, 3.5f }, { "heart-and-soul", 10, 1.2f }, { "heart-and-soul", 13, 3.5f }, { "heart-and-soul", 494, 4 },
		{ "seaglass", 13, 3 }, { "seaglass", 10, 1.6f }, { "seaglass", 494, 4 }, { "seaglass", 5, 1 },
		{ "lazarus", 13, 5 }, { "soulgold", 13, 3 }, { "soulgold", 5, 5 }, { "soulgold", 1026, 0.1f },
	};
	for (auto& a : asks)
	{
		const float m = mult(Gen::III, a.hack, a.ball, same).first;
		CHECK(near(m, a.want), "%s ball %d: x%g, not x%g", a.hack, a.ball, m, a.want);
	}
	auto first = [](RomData&, Mon&, CatchContext& c) { c.turn = 1; };
	CHECK(near(mult(Gen::III, "heart-and-soul", 15, first).first, 4) && near(mult(Gen::III, "lazarus", 15, first).first, 5));
	// the Moon Ball: a Moon Stone's, Lazarus's at night only
	auto stone = [](bool night) { return [=](RomData& r, Mon&, CatchContext& c)
	{
		if (r.items.size() < 82) r.items.resize(82);
		r.items[81].name = "Moon Stone";
		r.species[129].evolutions = { { 7, 81, 130, "Use Moon Stone" } };
		if (!night) c.time = TimeOfDay::DAY;
	}; };
	CHECK(near(mult(Gen::III, "lazarus", 498, stone(true)).first, 5) && near(mult(Gen::III, "lazarus", 498, stone(false)).first, 1));
	CHECK(near(mult(Gen::IV, "", 498, stone(false)).first, 4) && near(mult(Gen::IV, "", 498, same).first, 1));
	// the Heavy Ball adds to the catch rate: more for a heavy one, less for a light one
	auto light = [](RomData& r, Mon&, CatchContext&) { r.species[129].weight = 100; r.species[129].catchRate = 60; };
	auto heavy = [](RomData& r, Mon&, CatchContext&) { r.species[129].catchRate = 60; };
	CHECK(mult(Gen::IV, "", 495, heavy).second > mult(Gen::IV, "", 4, heavy).second);
	CHECK(mult(Gen::IV, "", 495, light).second < mult(Gen::IV, "", 4, light).second);
	// Gen V: no night indoors
	auto inside = [](RomData&, Mon&, CatchContext& c) { c.indoors = true; };
	CHECK(near(mult(Gen::V, "", 13, same).first, 3.5f) && near(mult(Gen::V, "", 13, inside).first, 1));
	// two hacks: harder above the level of the next badge, easier at a low level
	auto badges = [](int n, int level) { return [=](RomData& r, Mon& w, CatchContext& c) { r.species[129].catchRate = 60; c.badges = n; w.level = (uint8_t)level; }; };
	CHECK(mult(Gen::III, "soulgold", 4, badges(0, 40)).second < mult(Gen::III, "soulgold", 4, badges(8, 40)).second);
	EQ(mult(Gen::III, "seaglass", 4, badges(0, 40)).second, mult(Gen::III, "seaglass", 4, badges(8, 40)).second);
	CHECK(mult(Gen::III, "unbound", 4, badges(8, 5)).second > mult(Gen::III, "unbound", 4, badges(8, 40)).second);
}

// the Safari Zone: the chances by the battle's own factors
static void testSafari()
{
	auto chances = [](const char* hack, Battle::Safari z)
	{
		auto r = std::make_shared<FakeRom>(rom(Gen::III));
		r->game.hack = hack; r->game.modern = *hack != 0;
		r->species[129].catchRate = 255;	// (the factor counts, not this)
		Live l; l.valid = true; l.badges = 0xff;
		l.battle.kind = BattleKind::WILD; l.battle.safari = z;
		Battler& foe = l.battle.foes[0];
		foe.present = true; foe.mon.species = 129; foe.mon.level = 25; foe.mon.hp = foe.mon.maxHp = 60;
		GuideData g; AdviceState st;
		const Advice a = computeAdvice(*r, l, &g, st);
		CHECK(a.catching.empty() && a.switches.empty() && a.moves[0][0].empty());
		return std::make_pair(a.safariCatch, a.safariFlee);
	};
	auto of = [](int caught, int flee, int angry = 0, int eating = 0) { return Battle::Safari{ true, 30, 500, caught, flee, angry, eating }; };
	// factor 3: 3 * 1275 / 100 = 38, x1.5 = 57, a third of it at full HP = 19. The fourth roots as the game takes them
	// (938 -> 30; 1048560 / 30 = 34952 of 65536, four times)
	CHECK(std::fabs(chances("", of(3, 3)).first - 8.09f) < 0.05f, "%g%%", chances("", of(3, 3)).first);
	CHECK(chances("", of(20, 3)).first > chances("", of(7, 3)).first);
	EQ(chances("", of(3, 3)).second, 15.0f);
	EQ(chances("", of(3, 20)).second, 100.0f);
	// FireRed and LeafGreen: angry twice as likely to run, to 100%; eating a quarter, 5% at the least
	EQ(chances("", of(3, 7, 2)).second, 70.0f); EQ(chances("", of(3, 15, 2)).second, 100.0f);
	EQ(chances("", of(3, 9, 0, 3)).second, 10.0f); EQ(chances("", of(3, 2, 0, 3)).second, 5.0f);
	// not read: not said
	CHECK(chances("", of(-1, -1)).first < 0 && chances("", of(-1, -1)).second < 0);
	// Unbound keeps what the division leaves over: 4 * 1275 = 5100, so nothing
	CHECK(chances("unbound", of(4, 3)).first < chances("unbound", of(1, 3)).first);
}

static void testCatchContext()
{
	auto odds = [](Gen gen, std::vector<Encounter> met, Ground ground, auto change)
	{
		auto r = std::make_shared<FakeRom>(rom(gen));
		r->zones[30].encounters = met; r->zones[30].ground = ground;
		r->moves[33].pp = 35;
		Live l; l.valid = true; l.zone = 30; l.timeOfDay = TimeOfDay::DAY;
		l.battle.kind = BattleKind::WILD;
		Battler& ours = l.battle.ours[0]; Battler& foe = l.battle.foes[0];
		ours.present = foe.present = true;
		ours.mon.species = 387; ours.mon.level = 20; ours.mon.hp = ours.mon.maxHp = 50;
		foe.mon.species = 129; foe.mon.level = 20; foe.mon.hp = foe.mon.maxHp = 40;
		foe.mon.moves[0] = 33; foe.mon.pp[0] = 35;
		l.bag[POCKET_KEY] = { { 445, 1 }, { 446, 1 }, { 447, 1 }, { 422, 1 } };
		for (uint16_t b : { 4, 13, 7, 15, 10 }) l.bag[POCKET_BALLS].push_back({ b, 1 });	// Poké, Dusk, Dive, Quick, Timer
		change(l, *r);
		GuideData g; AdviceState st;
		const Advice a = computeAdvice(*r, l, &g, st);
		std::map<uint16_t, float> by;
		for (auto& c : a.catching) by[c.ball] = c.percent;
		by[0] = (float)a.catchFoe;
		return by;
	};
	auto nothing = [](Live&, FakeRom&) {};
	auto enc = [](EncounterKind k, uint8_t lo, uint8_t hi) { Encounter e; e.species = 129; e.minLevel = lo; e.maxLevel = hi; e.percent = 10; e.kind = k; return e; };
	const Encounter grass = enc(EncounterKind::GRASS, 15, 25), surf = enc(EncounterKind::SURF, 15, 25), rod = enc(EncounterKind::SUPER_ROD, 15, 25);
	// caves: the Dusk Ball by day; on a cave's water not in Gen IV, whose battle is the water's
	for (Gen g : { Gen::IV, Gen::V })
	{
		auto open = odds(g, { grass }, Ground::OPEN, nothing), cave = odds(g, { grass }, Ground::CAVE, nothing), lake = odds(g, { surf }, Ground::CAVE, nothing);
		EQ(open[13], open[4]); CHECK(cave[13] > cave[4]);
		CHECK((lake[13] > lake[4]) == (g == Gen::V));
		// water: the Dive Ball where every way to meet it is on the water, not where the grass has it too
		auto sea = odds(g, { surf, rod }, Ground::OPEN, nothing), both = odds(g, { surf, grass }, Ground::OPEN, nothing);
		CHECK(sea[7] > sea[4]); EQ(both[7], both[4]);
	}
	{	// a swarm may be on: in the grass it may have come from there, a fishing one is fishing (Lure Ball 494)
		auto lure = [](Live& l, FakeRom&) { l.bag[POCKET_BALLS].push_back({ 494, 1 }); };
		Encounter inGrass = enc(EncounterKind::SWARM, 15, 25), fished = inGrass;
		fished.condition = 2;
		auto a = odds(Gen::IV, { rod, inGrass }, Ground::OPEN, lure), b = odds(Gen::IV, { rod, fished }, Ground::OPEN, lure);
		EQ(a[494], a[4]); CHECK(b[494] > b[4]);
	}
	// Gen III's own games: the Dive Ball under water only
	CHECK(odds(Gen::III, { surf }, Ground::UNDERWATER, nothing)[7] > odds(Gen::III, { surf }, Ground::OPEN, nothing)[7]);
	{	// the turn, by the PP the wild one used: no Quick Ball any more, a better Timer Ball; half of it under Pressure
		auto used = [](int n, int ability) { return [=](Live& l, FakeRom&) { l.battle.foes[0].mon.pp[0] = (uint8_t)(35 - n); l.battle.ours[0].mon.ability = (uint16_t)ability; }; };
		auto first = odds(Gen::IV, { grass }, Ground::OPEN, nothing), later = odds(Gen::IV, { grass }, Ground::OPEN, used(6, 0));
		CHECK(first[15] > first[4] && first[10] == first[4]);
		CHECK(later[15] == later[4] && later[10] > later[4]);
		auto pressed = odds(Gen::IV, { grass }, Ground::OPEN, used(12, 46));
		EQ(pressed[10], later[10]);
		// a Ditto that transformed: its copied moves' 5 PP aren't turns
		auto ditto = odds(Gen::IV, { grass }, Ground::OPEN, [](Live& l, FakeRom& r)
		{
			r.moves[98].pp = 30;
			Mon& m = l.battle.foes[0].mon;
			m.moves[1] = 98; m.pp[0] = m.pp[1] = 5;
		});
		CHECK(ditto[15] == ditto[4] && ditto[10] < later[10]);
		// the game's own where it is read
		auto read = odds(Gen::IV, { grass }, Ground::OPEN, [](Live& l, FakeRom&) { l.battle.turn = 7; });
		EQ(read[10], later[10]);
	}
	{	// Gen V's dark grass, by its own levels; not where the plain grass has it at this level; any two at once
		const Encounter dark = enc(EncounterKind::DARK_GRASS, 20, 22), low = enc(EncounterKind::GRASS, 15, 19);
		auto caught = [](int n) { return [n](Live& l, FakeRom&) { l.dexCaught.assign(82, 0); for (int i = 0; i < n; i++) l.dexCaught[i / 8] |= (uint8_t)(1 << (i % 8)); }; };
		auto plain = odds(Gen::V, { grass }, Ground::OPEN, caught(20)), inDark = odds(Gen::V, { low, dark }, Ground::OPEN, caught(20));
		CHECK(std::fabs(inDark[4] / plain[4] - std::pow(0.3, 0.75)) < 0.01);	// (x * 0.3, and no critical captures yet)
		EQ(odds(Gen::V, { grass, dark }, Ground::OPEN, caught(20))[4], plain[4]);
		EQ(odds(Gen::V, { low, dark }, Ground::OPEN, caught(601))[4], odds(Gen::V, { grass }, Ground::OPEN, caught(601))[4]);
		auto two = odds(Gen::V, { grass, dark }, Ground::OPEN, [&](Live& l, FakeRom& r)
		{
			caught(20)(l, r);
			l.battle.kind = BattleKind::DOUBLE_WILD;
			l.battle.foes[1] = l.battle.foes[0];
			l.battle.foes[0].mon.hp = 0;
		});
		EQ(two[4], inDark[4]);
		EQ(two[0], 1);		// (the one still standing)
	}
}

static void testGuide()
{
	GuideData g;
	Milestone m1; m1.id = "rival"; m1.name = "Rival"; m1.doneWhen = "later"; m1.reachableZones = { 1, 2 };
	Milestone m2; m2.id = "gym1"; m2.name = "Roark"; m2.doneWhen = "badge:1"; m2.reachableZones = { 30 }; m2.trainerIds = { 7 };
	m2.leader = "Roark"; m2.tips = "Bring Water or Grass.";
	Milestone m3; m3.id = "event"; m3.name = "Event"; m3.doneWhen = "flag:9"; m3.reachableZones = { 40 };
	g.milestones = { m1, m2, m3 };
	Live l; l.valid = true;
	CHECK(nextMilestone(g, l) == &g.milestones[0]);
	auto z = reachableZones(g, l);
	CHECK(z.count(1) && !z.count(30));
	l.badges = 1;
	CHECK(nextMilestone(g, l) == &g.milestones[2]);	// rival done "later", the gym by its badge
	CHECK(reachableZones(g, l).count(40));
	l.flags.assign(2, 0); l.flags[1] = 0x02;
	CHECK(nextMilestone(g, l) == nullptr);
}

// what done means for a goal that isn't a badge or a flag
static void testGoals()
{
	// "party": done once the player has a Pokémon (the starter); "none" (an optional fight, a legend) doesn't hold the
	// story up: done once a later one is, like "later" (found on the Plus: HeartGold on Route 30 with a Cyndaquil kept
	// "Choose your first partner" as the goal; Platinum's lake legends ("none") before Volkner would have stuck there)
	{
		GuideData h;
		Milestone p0; p0.id = "partner"; p0.doneWhen = "party";
		Milestone p1; p1.id = "legend"; p1.doneWhen = "none";
		Milestone p2; p2.id = "gym1"; p2.doneWhen = "badge:1";
		Milestone p3; p3.id = "post"; p3.doneWhen = "none";
		h.milestones = { p0, p1, p2, p3 };
		Live q; q.valid = true;
		CHECK(nextMilestone(h, q) == &h.milestones[0]);
		Mon egg; egg.species = 175; egg.egg = true;
		q.party = { egg };
		CHECK(nextMilestone(h, q) == &h.milestones[0]);	// (an egg isn't a partner yet)
		Mon cyn; cyn.species = 155; cyn.level = 5;
		q.party = { cyn };
		CHECK(nextMilestone(h, q) == &h.milestones[1]);
		q.badges = 1;
		CHECK(nextMilestone(h, q) == &h.milestones[3]);	// the legend before the gym passed, the one after stays
	}
	// a milestone's foe beaten (the GBA games' trainer flags): done then, not at the next badge; and the "later" ones
	// before it with it - but an optional fight ("none") beaten early says nothing of the story before it
	{
		GuideData h;
		Milestone r0; r0.id = "rival"; r0.doneWhen = "later"; r0.trainerIds = { 12 };
		Milestone a1; a1.id = "admin"; a1.doneWhen = "later"; a1.trainerIds = { 40, 41 };
		Milestone o2; o2.id = "optional"; o2.doneWhen = "none"; o2.trainerIds = { 90 };
		Milestone g3; g3.id = "gym2"; g3.doneWhen = "badge:2"; g3.trainerIds = { 70 };
		h.milestones = { r0, a1, o2, g3 };
		Live q; q.valid = true;
		auto beat = [&](size_t id) { setBit(q.trainersBeaten, id); };
		CHECK(nextMilestone(h, q) == &h.milestones[0]);
		beat(12);
		CHECK(nextMilestone(h, q) == &h.milestones[1]);	// (the rival beaten: no badge yet)
		beat(90);
		CHECK(nextMilestone(h, q) == &h.milestones[1]);	// (the optional fight beaten early: the admin still next)
		beat(41);
		CHECK(nextMilestone(h, q) == &h.milestones[3]);	// (either of the admin's teams; the optional one done already)
		Live r; r.valid = true; setBit(r.trainersBeaten, 70);
		CHECK(nextMilestone(h, r) == nullptr);			// (the gym's leader beaten: before the badge is read too)
	}
	// after the League (BananaLinux #505): the Champion by the game clear flag (its trainer flag is cleared at the Hall of
	// Fame), and a goal the save can't show done - no foe, no flag - isn't next for ever, nor ticked off
	{
		GuideData h;
		Milestone e0; e0.id = "e4"; e0.doneWhen = "later"; e0.trainerIds = { 10 };
		Milestone c1; c1.id = "champion"; c1.doneWhen = "champion"; c1.trainerIds = { 20 }; c1.reachableZones = { 1 };
		Milestone t2; t2.id = "tower"; t2.doneWhen = "none"; t2.reachableZones = { 1, 2 };
		Milestone l3; l3.id = "legend"; l3.doneWhen = "none"; l3.doneFlags = { 33, 34 }; l3.reachableZones = { 1, 2, 3 };
		Milestone r4; r4.id = "rematch"; r4.doneWhen = "none"; r4.trainerIds = { 30 };
		Milestone w5; w5.id = "roamer"; w5.doneWhen = "none";
		h.milestones = { e0, c1, t2, l3, r4, w5 };
		Live q; q.valid = true;
		q.trainersBeaten.assign(16, 0); q.flags.assign(16, 0);
		auto beat = [&](size_t id) { setBit(q.trainersBeaten, id); };
		auto flag = [&](size_t f) { setBit(q.flags, f); };
		CHECK(nextMilestone(h, q) == &h.milestones[0]);
		beat(10);
		CHECK(nextMilestone(h, q) == &h.milestones[1]);
		q.champion = true;
		CHECK(milestoneDone(h.milestones[1], q, h, 1));
		CHECK(nextMilestone(h, q) == &h.milestones[3]);		// (past the tower)
		CHECK(!milestoneDone(h.milestones[2], q, h, 2));	// (which isn't called done)
		CHECK(reachableZones(h, q).count(3));
		flag(33);
		CHECK(nextMilestone(h, q) == &h.milestones[3]);		// (one of its two flags)
		flag(34);
		CHECK(nextMilestone(h, q) == &h.milestones[4]);
		beat(30);
		CHECK(nextMilestone(h, q) == &h.milestones[2]);		// (nothing else left: the first of those not known)
		// the League won says the Elite Four are too, whatever their flags; without the save's flags the Champion waits as "later"
		Live r; r.valid = true; r.champion = true;
		CHECK(milestoneDone(h.milestones[0], r, h, 0));
		r.champion = false;
		CHECK(nextMilestone(h, r) == &h.milestones[0]);
	}
}

// a rival's team is the one for the player's starter
static void testRivalTeams()
{
	FakeRom r = rom(Gen::IV);
	auto add = [&](uint16_t id, const char* cls, const char* name, std::vector<uint16_t> team)
	{
		Trainer t; t.id = id; t.cls = cls; t.name = name;
		for (uint16_t s : team) { TrainerMon m; m.species = s; m.level = 9; t.team.push_back(m); }
		r.trainers[id] = t;
	};
	// (FireRed's: Squirtle's team first, for Charmander)
	add(20, "Rival", "Terry", { 16, 7 }); add(21, "Rival", "Terry", { 16, 1 }); add(22, "Rival", "Terry", { 16, 4 });
	add(23, "Rival", "Terry", { 18, 9 }); add(24, "Rival", "Terry", { 18, 3 }); add(25, "Rival", "Terry", { 18, 6 });
	add(30, "Trainer", "Bianca", { 506, 501 }); add(31, "Trainer", "Bianca", { 506, 495 }); add(32, "Trainer", "Bianca", { 506, 498 });
	add(40, "Leader", "A", { 3 }); add(41, "Leader", "B", { 6 }); add(42, "Leader", "C", { 9 });
	GuideData g;
	auto fight = [&](const char* id, const char* foe, std::vector<uint16_t> ids) { Milestone m; m.id = id; m.foeName = foe; m.doneWhen = "later"; m.trainerIds = ids; g.milestones.push_back(m); };
	fight("rival-1", "Terry", { 20, 21, 22 });
	fight("rival-2", "Terry", { 23, 24, 25 });
	fight("bianca", "Bianca", { 30, 31, 32 });
	fight("leaders", "A", { 40, 41, 42 });
	fight("two", "Terry", { 20, 21 });
	add(50, "Rival", "Gary", { 7 }); add(51, "Rival", "Gary", { 1 }); add(52, "Rival", "Gary", { 4 });
	g.milestones[0].trainerIds = { 20, 21, 22, 50, 51, 52 };	// (either of two rivals, as May and Brendan)
	Live l; l.valid = true;
	auto id = [&](size_t i) { const Trainer* t = foeOf(r, g, l, g.milestones[i]).full; return t ? (int)t->id : 0; };
	auto caught = [&](std::vector<int> species) { l.dexCaught.assign(82, 0); for (int s : species) setBit(l.dexCaught, (size_t)(s - 1)); };
	CHECK(id(0) == 0 && id(1) == 0, "no starter yet: not known");
	const Foe some = foeOf(r, g, l, g.milestones[0]);
	CHECK(some.byStarter && some.team() && some.team()->team.size() == 1 && some.team()->team[0].species == 16, "but what he has in any case");
	caught({ 7 });
	CHECK(id(0) == 21 && id(1) == 24, "Squirtle: he has Bulbasaur (%d, %d)", id(0), id(1));
	caught({ 4, 5, 16 });
	CHECK(id(0) == 20 && id(1) == 23, "Charmander: Squirtle (%d, %d)", id(0), id(1));
	caught({ 1, 152, 255 });
	CHECK(id(0) == 22, "Bulbasaur: Charmander; another region's says nothing (%d)", id(0));
	caught({ 495 });
	CHECK(id(2) == 30, "Bianca has the one ours beats: Oshawott for Snivy (%d)", id(2));
	CHECK(id(3) == 40 && id(4) == 20, "several trainers, or not a team for each starter: the first");
	// another one traded in: the rival beaten before tells, else the player's own in the party
	caught({ 7, 6 });
	CHECK(id(0) == 0, "two of them: not known");
	l.tid = 5; l.sid = 6;
	Mon own; own.species = 8; own.otId = 5; own.otSecret = 6; own.metLevel = 5;
	Mon traded; traded.species = 6; traded.otId = 9;
	l.party = { traded, own };
	CHECK(id(0) == 21, "the one that is the player's own (%d)", id(0));
	l.party[1].metLevel = 0;
	CHECK(id(0) == 0, "not one that hatched (%d)", id(0));
	l.party = { traded };
	l.daycare = { own };
	CHECK(id(0) == 21, "or in the Day Care (%d)", id(0));
	l.daycare.clear();
	l.party.clear();
	setBit(l.trainersBeaten, 21);
	CHECK(id(1) == 24, "his first team beaten (%d)", id(1));
	l.trainersBeaten.clear();
	setBit(l.trainersBeaten, 51);
	CHECK(id(1) == 24, "or the other rival's (%d)", id(1));
	CHECK(id(0) == 21, "the first rival, for a boy or when it isn't known (%d)", id(0));
	l.gender = 1;
	CHECK(id(0) == 51 && id(1) == 24, "the second for a girl, and the one rival there is (%d, %d)", id(0), id(1));
	r.game.hack = "soulgold";
	CHECK(id(0) == 0, "nine starters: not told");
	// the level is his team's, not the guide's for the strongest of the three
	r.game.hack = "";
	l.valid = true;
	l.gender = -1;
	l.trainersBeaten.clear();
	caught({ 7 });
	g.milestones.resize(1);
	g.milestones[0].levelCap = 11;
	Mon weak; weak.species = 7; weak.level = 8;
	l.party = { weak };
	auto said = [&] { std::string s; for (auto& x : computeAdvice(r, l, &g, AdviceState()).nextProblems) s += x + "|"; return s; };
	CHECK(said().find("ace is Lv 9") != std::string::npos, "%s", said().c_str());
}

static void testTmNumbers()
{
	CHECK(tmNumber(Gen::IV, 328) == 1 && tmNumber(Gen::IV, 420) == 93 && tmNumber(Gen::V, 618) == 93 && tmNumber(Gen::V, 420) == 96);
	CHECK(tmNumber(Gen::IV, 4) == 0);
}

static void testAdvice()
{
	FakeRom r = rom(Gen::IV);
	GuideData g;
	Milestone gym; gym.id = "gym1"; gym.name = "Oreburgh Gym"; gym.leader = "Roark"; gym.doneWhen = "badge:1";
	gym.trainerIds = { 7 }; gym.reachableZones = { 30 }; gym.tips = "Rock types.";
	g.milestones = { gym };
	Secret s; s.id = "hidden1"; s.zone = 30; g.secrets = { s };
	Live l; l.valid = true; l.zone = 30; l.timeOfDay = TimeOfDay::NIGHT;
	Mon pika; pika.species = 25; pika.nick = "PIKA"; pika.level = 10; pika.hp = pika.maxHp = 30; pika.pid = 1;
	pika.stats[0] = 15; pika.stats[1] = 12; pika.stats[2] = 30; pika.stats[3] = 20; pika.stats[4] = 15;
	pika.moves[0] = 85; pika.pp[0] = 10; pika.moves[1] = 33; pika.pp[1] = 10;
	Mon twig; twig.species = 387; twig.nick = "TWIG"; twig.level = 17; twig.hp = twig.maxHp = 50; twig.pid = 2;
	twig.moves[0] = 33; twig.pp[0] = 10;
	l.party = { pika, twig };
	l.bag[POCKET_BALLS] = { { 4, 5 }, { 13, 2 } };
	l.bag[POCKET_TMS] = { { (uint16_t)(327 + 53), 1 }, { 422, 1 } };	// TM53, HM03 (Surf: the surfing encounters count)
	l.dexCaught.assign(62, 0);
	// a wild Geodude battle
	l.battle.kind = BattleKind::WILD;
	l.battle.ours[0].present = true; l.battle.ours[0].mon = pika;
	l.battle.ours[0].types[0] = ELECTRIC; l.battle.ours[0].types[1] = ELECTRIC;
	Mon geo; geo.species = 74; geo.level = 8; geo.hp = geo.maxHp = 25; geo.stats[1] = 20; geo.stats[4] = 10; geo.stats[2] = 5;
	geo.moves[0] = 33;
	l.battle.foes[0].present = true; l.battle.foes[0].mon = geo; l.battle.foes[0].types[0] = ROCK; l.battle.foes[0].types[1] = GROUND;
	AdviceState st;
	Advice a = computeAdvice(r, l, &g, st);
	CHECK(a.moves[0][0].size() == 2);
	CHECK(a.moves[0][0][0].quarters == 0 && a.moves[0][0][0].dmgHi == 0);		// Thunderbolt on Rock/Ground
	CHECK(a.moves[0][0][1].quarters == 2 && a.moves[0][0][1].best && a.moves[0][0][1].movesFirst);	// Tackle, resisted, but the only one
	CHECK(a.catching.size() == 2 && a.catching[0].ball == 13);	// Dusk Ball at night first
	{	// a double battle: each of ours against each foe, and a move that hits both is weaker while both stand
		Live q = l;
		q.battle.kind = BattleKind::DOUBLE_TRAINER;
		q.battle.foes[1] = q.battle.foes[0];
		q.battle.foes[1].types[0] = q.battle.foes[1].types[1] = NORMAL;
		r.moves[33].reach = Reach::FOES;
		Advice b = computeAdvice(r, q, &g, st);
		CHECK(b.moves[0][0].size() == 2 && b.moves[0][1].size() == 2 && b.moves[1][0].empty());
		CHECK(b.moves[0][0][0].quarters == 0 && b.moves[0][1][0].quarters == 4);
		const float two = b.moves[0][1][1].dmgHi;
		q.battle.foes[0].mon.hp = 0;
		b = computeAdvice(r, q, &g, st);
		CHECK(b.moves[0][1][1].dmgHi > two, "%g with both there, %g with one", two, b.moves[0][1][1].dmgHi);
		// half in the GBA games' own engine, three quarters after; for one that hits its ally too, all of it there
		auto share = [&](const char* hack, bool modern, Reach reach)
		{
			FakeRom gba = rom(Gen::III);
			gba.game.hack = hack; gba.game.modern = modern; gba.moves[33].reach = reach; gba.moves[33].power = 200;
			Live w = q;
			for (auto& f : w.battle.foes) f.mon.hp = f.mon.maxHp;
			w.battle.ours[1] = w.battle.ours[0];
			w.battle.ours[0].mon.stats[0] = 300;
			const float shared = computeAdvice(gba, w, &g, st).moves[0][1][1].dmgHi;
			gba.moves[33].reach = Reach::ONE;
			return shared / computeAdvice(gba, w, &g, st).moves[0][1][1].dmgHi;
		};
		auto about = [](float a, float b) { return std::fabs(a - b) < 0.05f; };
		CHECK(about(share("", false, Reach::FOES), 0.5f) && about(share("", false, Reach::ALL), 1));
		CHECK(about(share("glazed-unofficial", true, Reach::FOES), 0.5f) && about(share("gaia", true, Reach::FOES), 0.75f));
		CHECK(about(share("gaia", true, Reach::ALL), 1) && about(share("unbound", true, Reach::ALL), 0.75f));
		// the GBA games say so themselves: the fallen one isn't there
		q.battle.foes[0].present = false;
		CHECK(computeAdvice(r, q, &g, st).moves[0][1].size() == 2);
		r.moves[33].reach = Reach::ONE;
	}
	{	// whom to switch to: not the one fighting, not a fainted one
		CHECK(a.switches.size() == 1 && a.switches[0].party == 1 && a.switches[0].best);
		Live q = l;
		for (auto& s : q.party[1].stats) s = 30;
		for (auto& s : q.battle.foes[0].mon.stats) s = 20;
		const Advice b = computeAdvice(r, q, &g, st);
		const SwitchVerdict& v = b.switches[0];
		CHECK(v.move == 33 && v.quarters == 2 && v.dmgHi > 0 && v.theirMove == 33 && v.takesHi > 0 && !v.mayFall && v.faster);
		{	// a Ditto that transformed is still the one fighting; a foe's move that can't be counted isn't "no damage"
			Live t = q;
			t.battle.ours[0].mon.species = 74;
			CHECK(computeAdvice(r, t, &g, st).switches.size() == 1);
			t.battle.foes[0].mon.moves[0] = 68;
			r.moves[68] = mv("Counter", FIGHTING, MoveCategory::PHYSICAL, 1);
			const SwitchVerdict c = computeAdvice(r, t, &g, st).switches[0];
			CHECK(c.theirsUnsure && !c.theirMove);
		}
		{	// Explosion is never the best, however hard it hits
			Live t = q;
			r.moves[153] = mv("Explosion", NORMAL, MoveCategory::PHYSICAL, 250);
			t.battle.ours[0].mon.moves[2] = 153; t.battle.ours[0].mon.pp[2] = 5;
			const auto m = computeAdvice(r, t, &g, st).moves[0][0];
			CHECK(m.size() == 3 && m[1].best && !m[2].best && m[2].dmgHi > m[1].dmgHi);
		}
		q.party[1].hp = 1;
		CHECK(computeAdvice(r, q, &g, st).switches[0].mayFall);
		q.party[1].hp = 0;
		CHECK(computeAdvice(r, q, &g, st).switches.empty());
	}
	{	// a foe whose first attack has priority (Quick Attack) doesn't make the much faster lead "slower": speed is
		// weighed against its first ordinary attack (Black 2: Krookodile, Speed 117, "slower" than a Tranquill)
		Live q = l;
		q.battle.foes[0].mon.moves[0] = 98; q.battle.foes[0].mon.moves[1] = 33;
		Advice b = computeAdvice(r, q, &g, st);
		CHECK(b.moves[0][0].size() == 2 && b.moves[0][0][1].movesFirst);
	}
	CHECK(a.next == &g.milestones[0]);
	CHECK(a.scoreParts.size() == 4 && a.teamScore == a.scoreParts[0].score + a.scoreParts[1].score + a.scoreParts[2].score + a.scoreParts[3].score);
	CHECK(a.scoreParts[2].score == 22);	// the best (here: both) average Lv 13 against an ace of 14: -3
	bool electricProblem = false;
	for (auto& p : a.nextProblems) if (p.find("Electric") != std::string::npos) electricProblem = true;
	CHECK(electricProblem);				// Electric moves can't touch Geodudes
	// catch now on Route 30: Gastly at night adds a new type; Magikarp (Water) beats both Geodudes
	CHECK(!a.catchNow.empty() && a.catchNow[0].species == 129 && a.catchNow[0].where == "Route 30");
	{	// without Surf the Magikarp on the water is out of reach
		Live noSurf = l;
		noSurf.bag[POCKET_TMS] = { { (uint16_t)(327 + 53), 1 } };
		Advice b = computeAdvice(r, noSurf, &g, st);
		for (auto& c : b.catchNow) CHECK(c.species != 129);
	}
	{	// nor what the water's ripples hide, without Surf or the rod (Black's Dratini was there to catch from the start)
		auto& wild = r.zones[30].encounters;
		const auto kept = wild;
		auto listed = [&](EncounterKind k, uint16_t item)
		{
			wild = kept;
			for (auto& e : wild) if (e.species == 129) e.kind = k;
			Live with = l;
			with.bag[POCKET_TMS] = { { (uint16_t)(327 + 53), 1 } };
			with.bag[POCKET_KEY] = { { item, 1 } };
			const Advice b = computeAdvice(r, with, &g, st);
			return std::any_of(b.catchNow.begin(), b.catchNow.end(), [](const auto& c) { return c.species == 129; });
		};
		CHECK(!listed(EncounterKind::RIPPLE_FISH, 0) && listed(EncounterKind::RIPPLE_FISH, 447));
		CHECK(!listed(EncounterKind::RIPPLE_SURF, 0) && listed(EncounterKind::RIPPLE_SURF, 422));
		CHECK(!listed(EncounterKind::NIGHT_FISH, 445) && listed(EncounterKind::NIGHT_FISH, 446));
		CHECK(!listed(EncounterKind::HOENN_SOUND, 0) && !listed(EncounterKind::SINNOH_SOUND, 0));	// (the radio's)
		wild = kept;
	}
	// TM53 (Giga Drain) for Turtwig: Grass against the Rock/Ground team
	CHECK(a.tmPlan.size() == 1 && a.tmPlan[0].first == 380 && a.tmPlan[0].second.find("TWIG") == 0);
	// notices: the next goal, the catch here, the secret here; seen ones stay away
	bool next = false, here = false, secret = false;
	for (auto& n : a.notices)
	{
		next |= n.id == "next:gym1"; here |= n.id == "catch:30:129"; secret |= n.id == "secrets:30";
	}
	CHECK(next && here && secret);
	st.seen = { "next:gym1", "catch:30:129" };
	a = computeAdvice(r, l, &g, st);
	CHECK(a.notices.size() == 1 && a.notices[0].id == "secrets:30");
	{	// a secret with a condition ("after Red", "after Oak's Kanto starter") can't be told reachable: no badge for it
		// (HeartGold on the Plus: the post-game Blue Orb raised "1 secret here" on Route 30 at 0 badges)
		GuideData g2 = g;
		g2.secrets[0].condition = "after the Champion";
		Advice c = computeAdvice(r, l, &g2, st);
		CHECK(c.notices.empty());
	}
	// evolution watch: Turtwig at Lv 17 of 18
	auto ev = evolutionWatch(Gen::IV, twig, r, l, &g);
	CHECK(ev.size() == 1 && ev[0].into == 388 && ev[0].levelsToGo == 1 && !ev[0].ready);
	twig.level = 18;
	ev = evolutionWatch(Gen::IV, twig, r, l, &g);
	CHECK(ev[0].ready);
	{	// roamer: and evolve: notices are not verified on a running game yet: off unless asked for (AdviceState), the
		// rest as before
		Live r2 = l;
		r2.party[1].level = 18;
		Roamer mesprit; mesprit.species = 481; mesprit.zone = 30; mesprit.level = 50; mesprit.active = true;
		r2.roamers = { mesprit };
		auto has = [](const Advice& a, const char* pre) { for (auto& n : a.notices) if (n.id.rfind(pre, 0) == 0) return true; return false; };
		AdviceState off;
		Advice a1 = computeAdvice(r, r2, &g, off);
		CHECK(!has(a1, "evolve:") && !has(a1, "roamer:") && has(a1, "next:") && has(a1, "secrets:"));
		AdviceState on; on.unverifiedNotices = true;
		Advice a2 = computeAdvice(r, r2, &g, on);
		CHECK(has(a2, "evolve:2:388") && has(a2, "roamer:481:30"));
	}
	// no battle: no move verdicts, no catching
	l.battle = Battle{};
	a = computeAdvice(r, l, &g, AdviceState{});
	CHECK(a.moves[0][0].empty() && a.catching.empty());
}

// how a species new in the Pokédex came: caught in a wild battle (on, or just over), from an evolution or a hatch in
// the party (logged as that), else received (gifts, trades, events)
static void testNewEntries()
{
	Live was, now;
	was.valid = now.valid = true;
	was.playSeconds = 100; now.playSeconds = 101;
	Mon a; a.pid = 7; a.species = 387; a.nick = "TWIG";
	was.party = { a };
	now.party = { a };
	LogKind k = LogKind::NOTE;
	CHECK(newEntryKind(was, now, 25, false, k) && k == LogKind::GIFT);
	CHECK(newEntryKind(was, now, 25, true, k) && k == LogKind::CATCH);		// (a wild battle ended a moment ago)
	Live inBattle = now; inBattle.battle.kind = BattleKind::WILD;
	CHECK(newEntryKind(was, inBattle, 25, false, k) && k == LogKind::CATCH);
	Live trainer = now; trainer.battle.kind = BattleKind::TRAINER;
	CHECK(newEntryKind(was, trainer, 25, false, k) && k == LogKind::GIFT);	// (no catching in a trainer battle)
	Live evolved = now; evolved.party[0].species = 388;
	CHECK(!newEntryKind(was, evolved, 388, true, k));
	Live egg = was; egg.party[0].egg = true; egg.party[0].species = 175;
	Live hatched = now; hatched.party[0].species = 175;
	CHECK(!newEntryKind(egg, hatched, 175, false, k));
}

// a Session fed its Live (the GBA host's way, gba/host.cpp: no RAM reader of its own), challenge mode on: a wild
// battle's first encounter on a route is recorded and a fainted party Pokémon counts as lost. The journey compared
// each reading with the RAM reader's (empty for a fed Session), so nothing was ever recorded for the GBA games (seen on
// the RG DS Plus 2026-11-04: Emerald, wild Wurmple on Route 101, "0 routes")
static void testFedSession()
{
	const TempDir card;
	auto r = std::make_shared<FakeRom>(rom(Gen::III));
	r->game.code = "BPEE";
	Session s(r, std::make_shared<GuideData>(), card.path);
	s.setChallenge(true);
	auto mk = [&](bool wild, uint16_t hp)
	{
		auto l = std::make_shared<Live>();
		l->valid = true; l->tid = 4242; l->sid = 1; l->zone = 0x0010; l->playSeconds = 100;
		Mon m; m.species = 255; m.pid = 77; m.hp = hp; m.maxHp = 20; m.level = 6; m.nick = "TORCHIC";
		l->party = { m };
		if (wild) { l->battle.kind = BattleKind::WILD; l->battle.foes[0].present = true; l->battle.foes[0].mon.species = 265; }
		return std::shared_ptr<const Live>(l);
	};
	double t = 0;
	// (the GBA reader has the party before the save's trainer id: that reading names no playthrough - it named the card
	// file BPEE-00000-00000 for every Emerald-coded game, RG DS Plus 2026-11-04)
	{
		auto early = std::make_shared<Live>(*mk(false, 20));
		early->tid = 0; early->sid = 0; early->trainerKnown = false;
		s.feed(early, t += 300, 1761999999);
		CHECK(s.stateFile().empty());
	}
	s.feed(mk(false, 20), t += 300, 1762000000);
	CHECK(s.stateFile().find("BPEE-04242-00001") != std::string::npos);
	s.feed(mk(true, 20), t += 300, 1762000001);
	CHECK(s.journey() && s.journey()->routes.size() == 1);
	if (s.journey() && !s.journey()->routes.empty()) CHECK(s.journey()->routes[0].species == 265);
	s.feed(mk(true, 0), t += 300, 1762000002);
	CHECK(s.journey() && s.journey()->lost.size() == 1);
}

// a Platinum being played, for a Session: its RAM, and a link that answers from it
struct Handheld
{
	static constexpr uint32_t S = 0x0227E118, B = S + 0x14;		// (the save, its body)
	std::shared_ptr<FakeRom> r = std::make_shared<FakeRom>(rom(Gen::IV));
	std::shared_ptr<GuideData> g = std::make_shared<GuideData>();
	std::vector<uint8_t> ram = std::vector<uint8_t>(0x400000);
	std::string asked;
	TempDir card;

	uint8_t* at(uint32_t a) { return ram.data() + (a - 0x02000000); }
	// its one Pokémon, by species
	void party(uint16_t species)
	{
		uint8_t plain[236] = {};
		put32(plain, 0x1234); put16(plain + 8, species); plain[0x8C] = 17; put16(plain + 0x8E, 40); put16(plain + 0x90, 50);
		for (int i = 0; i < 11; i++) put16(plain + 0x48 + 2 * i, 0xFFFF);
		encryptMon(plain, 236, at(B + 0xA0));
	}
	// a species caught, in the Pokédex
	void caught(int species) { at(B + 0x1328 + 4)[(species - 1) / 8] |= (uint8_t)(1 << ((species - 1) % 8)); }
	Handheld()
	{
		r->game.id = GameId::PLATINUM; r->game.code = "CPUE";
		Milestone gym; gym.id = "gym1"; gym.name = "Roark"; gym.doneWhen = "badge:1"; gym.trainerIds = { 7 }; gym.reachableZones = { 30 };
		g->milestones = { gym };
		put32(at(0x02101D40), S); put32(at(B + 0x98), 6); put32(at(B + 0x9C), 1);
		party(387);
		put16(at(B + 0x78), 111); put16(at(B + 0x7A), 222); put32(at(B + 0x1280), 30);
		caught(387);
	}
	std::unique_ptr<Session> session()
	{
		auto s = std::make_unique<Session>(r, g, card.path);
		link(*s);
		return s;
	}
	// send stores what is asked, receive answers it
	void link(Session& s)
	{
		s.send = [this](const std::string& q) { asked = q; return true; };
		s.receive = [this]
		{
			const std::string q = std::move(asked);
			asked.clear();
			return answerReads(q, [&](uint32_t a, size_t n) { return std::vector<uint8_t>(at(a), at(a) + n); });
		};
	}
};

// how many entries of a kind the journey has, of a species (0: any), their text beginning like that. (The journey is held
// while its log is read: journey() hands back a fresh copy, which a range-for over s.journey()->log would outlive)
static size_t logged(const Session& s, LogKind kind, uint16_t species = 0, const char* text = "")
{
	const auto j = s.journey();
	size_t n = 0;
	for (auto& e : j->log) n += e.kind == kind && (!species || e.species == species) && e.text.rfind(text, 0) == 0;
	return n;
}

// the game reset to an earlier save, and a badge missing for a moment (players' reports, 2027-01-02: a hunt for a shiny
// Torchic filled the log with Torchics, FireRed's had a badge twice)
static void testResets(Gen gen, const char* code)
{
	const TempDir card;
	auto r = std::make_shared<FakeRom>(rom(gen));
	r->game.code = code;
	double t = 0;
	int64_t wall = 1762000000;
	auto read = [&](Session& s, uint32_t play, uint16_t badges, std::vector<int> caught, int times = 2, int seconds = 1,
		bool wild = false)
	{
		for (int i = 0; i < times; i++)
		{
			auto l = std::make_shared<Live>();
			l->valid = true; l->tid = 4242; l->sid = 1; l->zone = 0x0010; l->playSeconds = play; l->badges = badges;
			Mon m; m.species = 387; m.pid = 77; m.hp = m.maxHp = 20; m.level = 6;
			l->party = { m };
			l->dexCaught.assign(64, 0);
			if (wild) { l->battle.kind = BattleKind::WILD; l->battle.foes[0].present = true; l->battle.foes[0].mon.species = 129; }
			for (int c : caught) l->dexCaught[(c - 1) / 8] |= (uint8_t)(1 << ((c - 1) % 8));
			s.feed(l, t += 300, wall += seconds);
		}
	};
	{
		Session s(r, std::make_shared<GuideData>(), card.path);
		read(s, 500, 1, {});
		// four resets to the save at 600 s, its Pokémon received at 660 s each time
		for (int i = 0; i < 5; i++)
		{
			read(s, 600 + i % 2, 1, {});
			read(s, 660, 1, { 133 }, 2, 60);
		}
		EQ(logged(s, LogKind::GIFT, 133), 1u);
		EQ(s.journey()->resets, 4);
		// the title screen, its save not in memory yet: nothing is taken out, nothing counted
		read(s, 0, 0, {}, 4);
		EQ(logged(s, LogKind::GIFT, 133), 1u);
		EQ(s.journey()->resets, 4);
		// one reading that goes back isn't believed
		read(s, 300, 1, { 133 }, 1);
		read(s, 661, 1, { 133 });
		EQ(logged(s, LogKind::GIFT, 133), 1u);
		EQ(s.journey()->resets, 4);
		// a wild battle that a reset undid doesn't make the gift after it a catch
		read(s, 690, 1, { 133 }, 2, 60, true);
		read(s, 600, 1, {});
		read(s, 660, 1, { 133 }, 2, 60);
		EQ(logged(s, LogKind::GIFT, 133), 1u);
		EQ(logged(s, LogKind::CATCH, 133), 0u);
		// a badge, missing for one reading
		read(s, 700, 3, { 133 }, 2, 60);
		read(s, 701, 1, { 133 }, 1);
		read(s, 702, 3, { 133 });
		EQ(logged(s, LogKind::BADGE), 1u);
		const int resets = s.journey()->resets;
		EQ(resets, 5);
		// an older state, then the newer one again: what it took out is back
		read(s, 600, 1, {});
		EQ(s.journey()->log.size(), 0u);
		read(s, 1700, 3, { 133 });
		EQ(logged(s, LogKind::BADGE), 1u);
		EQ(logged(s, LogKind::GIFT, 133), 1u);
	}
	{	// the card keeps the count, and a reset while the app was off is seen too
		Session s(r, std::make_shared<GuideData>(), card.path);
		read(s, 1701, 3, { 133 });
		EQ(s.journey()->resets, 6);
		EQ(s.journey()->log.size(), 2u);
		read(s, 680, 1, { 133 });
		EQ(logged(s, LogKind::BADGE), 0u);
		EQ(logged(s, LogKind::GIFT, 133), 1u);
	}
}

// the same read from a DS's memory: Platinum reset to its save, its Eevee received again
static void testResetInRam()
{
	Handheld h;
	auto sp = h.session();
	Session& s = *sp;
	double t = 0;
	int64_t wall = 1762000000;
	auto at = [&](int minute, int second, bool eevee)
	{
		h.at(Handheld::B + 0x8A + 2)[0] = (uint8_t)minute;
		uint8_t& dex = h.at(Handheld::B + 0x1328 + 4)[(133 - 1) / 8];
		const uint8_t bit = (uint8_t)(1 << ((133 - 1) % 8));
		dex = (uint8_t)(eevee ? dex | bit : dex & ~bit);
		// (its clock runs on: the same bytes again are no new reading)
		for (int i = 0; i < 8; i++, t += 300)
		{
			h.at(Handheld::B + 0x8A + 2)[1] = (uint8_t)(second + i / 4);
			s.tick(t, wall += 10);
		}
	};
	at(10, 0, false);
	for (int i = 0; i < 3; i++) { at(11, 0, true); at(10, i, false); }
	EQ(logged(s, LogKind::GIFT, 133), 0u);
	EQ(s.journey()->resets, 3);
	at(11, 0, true);
	EQ(logged(s, LogKind::GIFT, 133), 1u);
}

// the session over a made-up link answering from a Platinum RAM image: Live, Advice, the journey, seen notices kept
static void testSession()
{
	Handheld h;
	double t = 0;
	auto ticks = [&](Session& s, int n, int64_t when) { for (int i = 0; i < n; i++, t += 300) s.tick(t, when); };
	{
		auto sp = h.session();
		Session& s = *sp;
		ticks(s, 10, 1762000000);
		CHECK(s.live()->valid && s.live()->party.size() == 1 && s.live()->party[0].species == 387);
		CHECK(s.advice()->next && s.advice()->next->id == "gym1");
		CHECK(s.unseen() >= 1);
		// an evolution: the journey has it, and the Pokédex entry it brings is not a catch
		h.caught(388);
		h.party(388);
		ticks(s, 4, 1762000100);
		CHECK(logged(s, LogKind::CATCH, 388) == 0 && logged(s, LogKind::EVOLVE, 388) == 1);
		// a new Pokédex entry with no wild battle about: a gift (White's Tepig was logged "Caught" at 0h00m)
		h.caught(133);
		ticks(s, 4, 1762000120);
		CHECK(logged(s, LogKind::GIFT, 133, "Received ") == 1);
		// a whole Pokédex turning up in one step (a save that has just loaded) is not a run of catches
		const size_t catches = logged(s, LogKind::CATCH);
		for (int i = 9; i <= 72; i++) h.caught(i);
		ticks(s, 4, 1762000150);
		CHECK(logged(s, LogKind::CATCH) == catches);
		// Gen V's season as the player picked it on the Here page (the game's own isn't read): Live carries it, so the
		// logic's catch-now goes by the same season as the page
		const uint8_t monthSeason = s.live()->season;
		s.setSeason((monthSeason + 1) % 4);
		ticks(s, 2, 1762000160);
		CHECK(s.live()->season == (monthSeason + 1) % 4);
		s.setSeason(-1);
		ticks(s, 2, 1762000170);
		CHECK(s.live()->season == monthSeason);
		const int before = s.unseen();
		s.markSeen({ "next:gym1" });
		CHECK(s.unseen() == before - 1);
		CHECK(!s.stateFile().empty());
	}	// (saved when it ends)
	{
		auto sp = h.session();
		Session& s = *sp;
		ticks(s, 6, 1762000200);
		auto sl = s.seenList();
		CHECK(sl.size() == 1 && sl[0] == "next:gym1");
		CHECK(s.journey()->log.size() >= 2);
		CHECK(!s.journey()->challenge);
	}
	{	// Challenge mode switched on in Settings for a playthrough the card already knows: the setting wins over the
		// card's "challenge 0" (it was read after the setting and switched it back off)
		auto sp = h.session();
		Session& s = *sp;
		s.setChallenge(true);
		ticks(s, 6, 1762000300);
		CHECK(s.live()->valid && s.journey()->challenge);
	}
	{	// and off again
		auto sp = h.session();
		Session& s = *sp;
		s.setChallenge(false);
		ticks(s, 6, 1762000400);
		CHECK(s.live()->valid && !s.journey()->challenge);
	}
}

// a Session on its own thread, as the companion runs it
static void testSessionThread()
{
	Handheld h;
	{	// on its own thread (the companion's paint loop takes snapshots): the same Live and advice come through take(),
		// what the pages saw goes back, and it stops (saving) when it goes
		SessionThread st(h.session(), 5);
		SessionThread::Snapshot sn;
		bool got = false;
		for (int i = 0; i < 300 && !got; i++)
		{
			usleep(10000);
			got = st.take(sn) && sn.live && sn.live->valid;
		}
		CHECK(got && sn.live->party.size() == 1 && sn.advice && sn.journey);
		CHECK(!st.take(sn));	// (nothing new since: the RAM image didn't change)
		st.markSeen({ "x:test" });
		h.caught(161);	// a new Pokédex entry: the next poll changes Live
		bool seen = false;
		for (int i = 0; i < 300 && !seen; i++)
		{
			usleep(10000);
			if (st.take(sn)) seen = std::find(sn.seen.begin(), sn.seen.end(), "x:test") != sn.seen.end();
		}
		CHECK(seen);
	}
	{	// what its thread sleeps by: nothing to do between an answer and the next set, 250 ms after the last one
		Session s(h.r, h.g, h.card.path);
		CHECK(s.idleFor(0) >= 1000);		// (nothing to ask with)
		h.link(s);
		CHECK(s.idleFor(0) == 0);
		s.tick(1000, 1762000500);			// (sent)
		CHECK(s.idleFor(1001) == 0);
		s.tick(1010, 1762000500);			// (answered)
		CHECK(s.idleFor(1010) == 240);
		CHECK(s.idleFor(1249.5) == 1 && s.idleFor(1250) == 0 && s.idleFor(9000) == 0);
	}
	{	// with another reader feeding it, its thread sleeps until it's handed something: a reading and a new season come
		// back at once, not at its next look
		auto warm = h.session();
		for (int i = 0; i < 6; i++) warm->tick(300 * i, 1762000600);
		SessionThread st(std::make_unique<Session>(h.r, h.g, h.card.path));
		SessionThread::Snapshot sn;
		auto within = [&](int ms) { for (; ms > 0; ms -= 5) { if (st.take(sn)) return true; usleep(5000); } return false; };
		usleep(50000);
		CHECK(!st.take(sn));
		st.feed(warm->live());
		CHECK(within(500) && sn.live->party.size() == 1);
		usleep(50000);
		st.setSeason((sn.live->season + 1) % 4);
		CHECK(within(500));
		CHECK(!within(100));
	}
}

// challenge mode's areas: a cave's floors (one place name, several zones) are one area; other names and unknown zones not
static void testAreas()
{
	FakeRom r;
	r.zones[0x1807] = { 0x1807, "Granite Cave", {}, {} };
	r.zones[0x1808] = { 0x1808, "Granite Cave", {}, {} };
	r.zones[0x0010] = { 0x0010, "Route 106", {}, {} };
	r.zones[0x0011] = { 0x0011, "", {}, {} };
	r.zones[0x0012] = { 0x0012, "", {}, {} };
	CHECK(sameArea(&r, 0x1807, 0x1808));
	CHECK(sameArea(&r, 0x0010, 0x0010));
	CHECK(!sameArea(&r, 0x1807, 0x0010));
	CHECK(!sameArea(&r, 0x0011, 0x0012));		// (no names: zone by zone)
	CHECK(!sameArea(&r, 0x1807, 0x4444));		// (not in the ROM's zones)
	CHECK(!sameArea(nullptr, 0x1807, 0x1808));
}

// an hg-engine hack's party keeps each Pokémon's ability slot where Gen IV keeps the ability (Origin HeartGold's,
// 2026-11-04: its Party page showed no ability): the Session hands on the species' ability in that slot; a retail
// game's ability number stays as read
static void testHackAbilities()
{
	const TempDir card;
	for (bool hack : { false, true })
	{
		auto r = std::make_shared<FakeRom>(rom(Gen::IV));
		r->game.code = hack ? "IPKJ" : "IPKE";
		if (hack) r->game.hack = "origin-heartgold";
		r->species[25].abilities[0] = 9; r->species[25].abilities[1] = 0; r->species[25].abilities[2] = 31;	// Static / - / Lightning Rod
		r->species[74].abilities[0] = 69; r->species[74].abilities[1] = 5;									// Rock Head / Sturdy
		Session s(r, std::make_shared<GuideData>(), card.path);
		auto l = std::make_shared<Live>();
		l->valid = true; l->tid = 1; l->sid = 2; l->zone = 1;
		Mon a; a.species = 25; a.level = 5; a.ability = 1;	// (slot 1 empty: the first)
		Mon b; b.species = 74; b.level = 5; b.ability = 1;
		Mon c; c.species = 25; c.level = 5; c.ability = 2;	// (the hidden one)
		l->party = { a, b, c };
		s.feed(l, 1000, 1762000000);
		auto o = s.live();
		CHECK(o && o->party.size() == 3);
		if (!o || o->party.size() != 3) continue;
		if (hack) CHECK(o->party[0].ability == 9 && o->party[1].ability == 5 && o->party[2].ability == 31);
		else CHECK(o->party[0].ability == 1 && o->party[1].ability == 1 && o->party[2].ability == 2);
	}
}

// Gen V's battle has no types beside its Pokémon (ram.cpp leaves NO_TYPE): the Session hands on the species', which the
// Battle page's cards and Matchups draw (both were empty in Black, White, Black 2 and White 2). Types the game gave stay
static void testBattleTypes()
{
	const TempDir card;
	auto r = std::make_shared<FakeRom>(rom(Gen::V));
	r->game.code = "IREO";
	r->species[74].types[0] = ROCK; r->species[74].types[1] = GROUND;
	r->species[25].types[0] = r->species[25].types[1] = ELECTRIC;
	Session s(r, std::make_shared<GuideData>(), card.path);
	auto l = std::make_shared<Live>();
	l->valid = true; l->tid = 1; l->sid = 2; l->zone = 1;
	l->battle.kind = BattleKind::WILD;
	auto fighter = [](Battler& b, uint16_t species, Type t) { b.present = true; b.mon.species = species; b.mon.level = 5; b.types[0] = b.types[1] = t; };
	fighter(l->battle.ours[0], 25, NO_TYPE);
	fighter(l->battle.foes[0], 74, NO_TYPE);
	fighter(l->battle.foes[1], 74, WATER);	// (Soak: the battle's own types)
	s.feed(l, 1000, 1762000000);
	const Battle& b = s.live()->battle;
	CHECK(b.ours[0].types[0] == ELECTRIC && b.ours[0].types[1] == ELECTRIC);
	CHECK(b.foes[0].types[0] == ROCK && b.foes[0].types[1] == GROUND);
	CHECK(b.foes[1].types[0] == WATER && b.foes[1].types[1] == WATER);
}

// two playthroughs in one run (a new game, or another save's state): each has its own file, journey and seen notices. The
// second went on in the first one's
static void testTwoPlaythroughs()
{
	const TempDir card;
	auto r = std::make_shared<FakeRom>(rom(Gen::III));
	r->game.code = "BPEE";
	auto mk = [](uint16_t tid, uint16_t badges, uint32_t played)
	{
		auto l = std::make_shared<Live>();
		l->valid = true; l->tid = tid; l->sid = tid ? 7 : 0; l->zone = 0x0010; l->playSeconds = played; l->badges = badges;
		return std::shared_ptr<const Live>(l);
	};
	const std::string a = card.path + "/BPEE-00100-00007.tsv", b = card.path + "/BPEE-00200-00007.tsv";
	double t = 0;
	auto feed = [&](Session& s, std::shared_ptr<const Live> l) { s.feed(l, t += 300, 1762000000); };
	{
		Session s(r, std::make_shared<GuideData>(), card.path);
		feed(s, mk(100, 1, 5000)); feed(s, mk(100, 3, 5010));	// (the second badge)
		s.markSeen({ "x:first" });
		CHECK(s.stateFile() == a && s.journey()->log.size() == 1);
		feed(s, mk(0, 0, 0));									// the game starts over: no save in memory yet
		CHECK(s.stateFile() == a && s.journey()->log.size() == 1);
		feed(s, mk(200, 0, 60)); feed(s, mk(200, 1, 90));		// the other trainer's first
		CHECK(s.stateFile() == b && s.journey()->log.size() == 1 && s.journey()->log[0].text == "Badge 1");
		CHECK(s.seenList().empty());
		feed(s, mk(100, 3, 5020));								// and back
		CHECK(s.stateFile() == a && s.journey()->log.size() == 1 && s.journey()->log[0].text == "Badge 2");
		CHECK(s.seenList().size() == 1);
	}
	CHECK(readText(a).find("Badge 2") != std::string::npos && readText(a).find("Badge 1") == std::string::npos);
	CHECK(readText(b).find("Badge 1") != std::string::npos && readText(b).find("x:first") == std::string::npos);
	CHECK(access((card.path + "/BPEE-00000-00000.tsv").c_str(), F_OK) != 0);
}

// a full card (a file size limit stands in for it): the journey kept before stays whole, and the next save that fits has
// it all. What fitted of the new one took its place
static void testFullCard()
{
	const TempDir card;
	auto r = std::make_shared<FakeRom>(rom(Gen::III));
	r->game.code = "BPEE";
	Session s(r, std::make_shared<GuideData>(), card.path);
	auto mk = [](uint16_t badges)
	{
		auto l = std::make_shared<Live>();
		l->valid = true; l->tid = 100; l->sid = 7; l->zone = 0x0010; l->playSeconds = 5000 + badges; l->badges = badges;
		return std::shared_ptr<const Live>(l);
	};
	s.feed(mk(0), 1000, 1762000000);
	std::vector<std::string> ids;
	for (int i = 0; i < 40; i++) ids.push_back("x:" + std::to_string(i));
	s.markSeen(ids);
	s.feed(mk(1), 10000, 1762000000);
	const std::string good = readText(s.stateFile());
	CHECK(good.find("x:39") != std::string::npos && good.find("Badge 1") != std::string::npos);
	rlimit was {}, full {};
	getrlimit(RLIMIT_FSIZE, &was);
	full = was; full.rlim_cur = 100;
	auto sig = signal(SIGXFSZ, SIG_IGN);
	setrlimit(RLIMIT_FSIZE, &full);
	s.feed(mk(3), 20000, 1762000000);
	setrlimit(RLIMIT_FSIZE, &was);
	signal(SIGXFSZ, sig);
	CHECK(readText(s.stateFile()) == good);
	CHECK(access((s.stateFile() + ".tmp").c_str(), F_OK) != 0);
	s.feed(mk(3), 30000, 1762000000);
	CHECK(readText(s.stateFile()).find("Badge 2") != std::string::npos);
}

// challenge mode's first encounter on a route, and what came of it: caught also when the Pokédex entry or the party shows
// it only after the battle (it was a miss for good), or when the species was caught before, which brings no new entry (it
// stayed "not caught yet" for good)
static void testRoutes()
{
	const TempDir card;
	auto r = std::make_shared<FakeRom>(rom(Gen::III));
	r->game.code = "BPEE";
	const uint16_t WILD = 265;
	int n = 0;
	struct Step { bool battle; int hp; bool entry; bool joined; };
	auto outcome = [&](size_t party, bool before, std::vector<Step> steps) -> int
	{
		Session s(r, std::make_shared<GuideData>(), card.path + "/" + std::to_string(n++));
		s.setChallenge(true);
		double t = 0;
		uint32_t played = 1000;
		steps.insert(steps.begin(), Step{ false, 0, false, false });
		for (const Step& x : steps)
		{
			auto l = std::make_shared<Live>();
			l->valid = true; l->tid = 100; l->sid = 7; l->zone = 0x0010; l->playSeconds = played += 5;
			for (size_t i = 0; i < party; i++) { Mon m; m.species = (uint16_t)(1 + i); m.pid = 50 + (uint32_t)i; m.hp = m.maxHp = 20; m.level = 9; l->party.push_back(m); }
			if (x.joined) { Mon m; m.species = WILD; m.pid = 999; m.hp = m.maxHp = 12; m.level = 3; l->party.push_back(m); }
			l->dexCaught.assign(52, 0);
			if (before || x.entry) setBit(l->dexCaught, WILD - 1);
			if (x.battle) { Battler& f = l->battle.foes[0]; l->battle.kind = BattleKind::WILD; f.present = true; f.mon.species = WILD; f.mon.hp = (uint16_t)x.hp; f.mon.maxHp = 12; }
			s.feed(l, t += 300, 1762000000);
		}
		auto j = s.journey();
		return j->routes.size() == 1 ? (int)j->routes[0].outcome : -1;
	};
	const int OPEN = RouteRecord::OPEN, CAUGHT = RouteRecord::CAUGHT, MISSED = RouteRecord::MISSED;
	const Step fight{ true, 12, false, false }, ko{ true, 0, false, false }, over{ false, 0, false, false };
	// a species new to the player
	CHECK(outcome(1, false, { fight }) == OPEN);
	CHECK(outcome(1, false, { fight, ko, over, over }) == MISSED);
	CHECK(outcome(1, false, { fight, { true, 3, true, false }, { false, 0, true, true } }) == CAUGHT);
	CHECK(outcome(1, false, { fight, over, { false, 0, true, true } }) == CAUGHT);			// the entry after the battle
	CHECK(outcome(6, false, { fight, over, { false, 0, true, false } }) == CAUGHT);			// (sent to a box)
	CHECK(outcome(1, false, { fight, over, fight, { false, 0, true, true } }) == MISSED);	// the second one met there: no
	// one caught before
	CHECK(outcome(1, true, { fight, ko, over, over }) == MISSED);
	CHECK(outcome(1, true, { fight, over, { false, 0, false, true } }) == CAUGHT);
	CHECK(outcome(1, true, { fight, { false, 0, false, true } }) == CAUGHT);
	CHECK(outcome(6, true, { fight, ko, over }) == MISSED);
	CHECK(outcome(6, true, { fight, over }) == OPEN);										// (a box, or it fled: not known)
}

int main()
{
	testAreas();
	testNewEntries();
	testDamage();
	testCatch();
	testSafari();
	testCatchContext();
	testBallRules();
	testMovePowers();
	testGuide();
	testGoals();
	testRivalTeams();
	testTmNumbers();
	testAdvice();
	testSession();
	testSessionThread();
	testFedSession();
	testResets(Gen::III, "BPRE");
	testResets(Gen::IV, "IPKE");
	testResets(Gen::V, "IRBO");
	testResetInRam();
	testHackAbilities();
	testBattleTypes();
	testTwoPlaythroughs();
	testFullCard();
	testRoutes();
	return report("nds-logic-test");
}
