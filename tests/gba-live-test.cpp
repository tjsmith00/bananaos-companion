// The GBA games' Snapshot as the DS companion's Live (src/gba/gen3live.cpp): types in nds order, species by national
// number, items through the map, the battle's kind, the bag's pockets, the place and the trainer.
#include "gba/gen3live.h"
#include "nds/pages.h"
#include "nds/guide.h"
#include "nds/logic.h"
#include "nds-fakerom.h"
#include "test.h"

using namespace banana;

// a guide of ours played through in a game of another language - its trainers' names match none of the guide's - from the
// save's flags alone, as the game sets them: each goal done moves the guide on, and after the League it isn't stuck on the
// Champion (whose trainer flags FireRed's Hall of Fame clears) nor on what the save can't show (BananaLinux #505)
static void playThrough(nds::GameId id, const char* code, int clear, std::vector<int> wiped)
{
	nds::Game g; g.id = id; g.gen = nds::Gen::III; g.code = code;
	nds::GuideResolver res;
	res.zones = [](const std::string&) { return std::vector<uint16_t>(); };
	res.trainers = [](const std::string&, const std::string&, int) { return std::vector<uint16_t>(); };
	nds::GuideData d;
	std::string why;
	const bool loaded = nds::loadGuide(g, d, &why, &res);
	CHECK(loaded, "%s: %s", code, why.c_str());
	if (!loaded) return;
	pkmn::Snapshot s;
	s.seen = true;
	pkmn::Mon m; m.species = 25; m.level = 5;
	s.badges = 0;
	s.flags.assign(0x12c, 0); s.trainersBeaten.assign(108, 0);
	s.party.push_back(m);
	// whether the save shows it done by itself. One of the story it can't (a talk with Steven) is the goal till a later one
	// is done; after the League nothing is later, and the goal must be one it can
	auto seesIt = [](const nds::Milestone& x)
	{
		return !x.trainerIds.empty() || !x.doneFlags.empty() || x.badge || x.doneWhen.rfind("flag:", 0) == 0 || x.doneWhen == "champion" || x.doneWhen == "party";
	};
	int shown = 0, unseen = 0;
	bool won = false;
	for (size_t i = 0; i < d.milestones.size(); i++)
	{
		const nds::Milestone& ms = d.milestones[i];
		const auto before = gba::toLive(s, nullptr, nullptr);
		const nds::Milestone* next = nds::nextMilestone(d, *before);
		const bool sees = seesIt(ms);
		if (next == &ms) shown++;
		else if (!nds::milestoneDone(ms, *before, d, i))
		{
			const bool skipped = sees && (won || !next || seesIt(*next));
			CHECK(!skipped, "%s: %s is the goal, not %s", d.game.c_str(), next ? next->id.c_str() : "nothing", ms.id.c_str());
			if (skipped) return;
			unseen++;
		}
		// done, as the game writes it down
		if (ms.badge) s.badges |= 1 << (ms.badge - 1);
		if (ms.kind != "champion") for (uint16_t t : ms.trainerIds) setBit(s.trainersBeaten, t);
		for (uint16_t f : ms.doneFlags) setBit(s.flags, f);
		if (ms.doneWhen.rfind("flag:", 0) == 0) setBit(s.flags, atoi(ms.doneWhen.c_str() + 5));
		if (ms.kind == "champion")
		{
			for (uint16_t t : ms.trainerIds) setBit(s.trainersBeaten, t);
			setBit(s.flags, clear);
			s.champion = won = true;
			for (int t : wiped) setBit(s.trainersBeaten, t, false);
		}
		const auto after = gba::toLive(s, nullptr, nullptr);
		const bool again = ms.id == "champion-rematch";		// (cleared at every Hall of Fame: the last goal, to be had again)
		if (!sees || again) continue;
		CHECK(nds::milestoneDone(ms, *after, d, i), "%s: %s stays undone", d.game.c_str(), ms.id.c_str());
		CHECK(nds::nextMilestone(d, *after) != &ms, "%s: stuck at %s", d.game.c_str(), ms.id.c_str());
	}
	CHECK(won && shown > 20, "%s: %d shown", code, shown);
	fprintf(stderr, "%s: %zu goals, %d shown one after another, %d the save can't show\n", d.game.c_str(), d.milestones.size(), shown, unseen);
}

static void testTypes()
{
	CHECK(gba::ndsType(0) == nds::NORMAL && gba::ndsType(8) == nds::STEEL && gba::ndsType(9) == nds::NO_TYPE);
	CHECK(gba::ndsType(10) == nds::FIRE && gba::ndsType(17) == nds::DARK && gba::ndsType(23) == nds::FAIRY);
}

static void testLive()
{
	pkmn::RomTables t;
	t.natDex.assign(412, 0);
	t.natDex[25] = 25;
	t.natDex[277] = 252;	// (Treecko: internal 277, national 252)
	FakeRom rom;
	rom.species.resize(400);
	rom.species[252].abilities[0] = 65;	// Overgrow
	rom.species[25].abilities[0] = 9;	// Static
	rom.abilities.resize(78);
	pkmn::Snapshot s;
	CHECK(!gba::toLive(s, &t, &rom)->valid);
	s.seen = true;
	pkmn::Mon m;
	m.species = 277; m.level = 12; m.pid = 0x12345678; m.otId = 0xBEEF0102; m.item = 13; m.ppBonuses = 0b11100100;
	m.moves[0] = 1; m.pp[0] = 35; m.ivs[3] = 31; m.stats[2] = 20;
	s.party.push_back(m);
	s.player = "MAY"; s.gender = 1; s.tid = 258; s.sid = 48879; s.playSeconds = 3725;
	s.group = 0; s.num = 16; s.x = 5; s.y = 9; s.money = 3000; s.badges = 0b101;
	s.trainersBeaten = { 0x20 }; s.flags = { 0, 0, 0, 0, 0x04 }; s.champion = true;
	s.dexOwned = { 0x01 }; s.dexSeen = { 0x02 };
	s.bag = true;
	s.pockets[2].push_back({ 4, 10 });		// Poké Balls x10
	s.pockets[0].push_back({ 13, 2 });		// Potion (Gen III 13)
	auto item = [](uint16_t i) -> uint16_t { return i == 13 ? 17 : i; };	// (Gen IV's Potion is 17)
	auto l = gba::toLive(s, &t, &rom, item);
	CHECK(l->valid && l->trainerName == "MAY" && l->gender == 1 && l->tid == 258 && l->sid == 48879 && l->playSeconds == 3725);
	CHECK(l->party.size() == 1);
	const nds::Mon& p = l->party[0];
	CHECK(p.species == 252 && p.level == 12 && p.item == 17 && p.ability == 65 && p.nature == 0x12345678 % 25);
	CHECK(p.otId == 0x0102 && p.otSecret == 0xBEEF);
	CHECK(p.ppUps[0] == 0 && p.ppUps[1] == 1 && p.ppUps[2] == 2 && p.ppUps[3] == 3);
	CHECK(p.moves[0] == 1 && p.pp[0] == 35 && p.ivs[3] == 31 && p.stats[2] == 20);
	CHECK(l->zone == 16 && l->mapX == 5 && l->mapY == 9 && l->money == 3000 && l->badges == 5);
	CHECK(l->trainersBeaten == s.trainersBeaten && l->flags == s.flags && l->champion);
	CHECK(l->dexCaught.size() == 1 && l->dexSeen[0] == 0x03);	// (caught is seen)
	CHECK(l->bag[nds::POCKET_BALLS].size() == 1 && l->bag[nds::POCKET_BALLS][0].item == 4 && l->bag[nds::POCKET_BALLS][0].count == 10);
	CHECK(l->bag[nds::POCKET_ITEMS][0].item == 17);
	CHECK(l->battle.kind == nds::BattleKind::NONE);
	// a wild battle: the lead and the foe with the battle copy's types
	s.inBattle = true;
	s.lead = m; s.lead.hp = 30; s.lead.types[0] = 12; s.lead.types[1] = 12;	// Grass
	pkmn::Mon f; f.species = 25; f.level = 5; f.hp = 19; f.types[0] = 13; f.types[1] = 13;	// Electric
	s.foes.push_back(f);
	l = gba::toLive(s, &t, &rom, item);
	CHECK(l->battle.kind == nds::BattleKind::WILD);
	CHECK(l->battle.ours[0].present && l->battle.ours[0].types[0] == nds::GRASS && l->battle.ours[0].mon.species == 252);
	CHECK(l->battle.foes[0].present && l->battle.foes[0].types[0] == nds::ELECTRIC && l->battle.foes[0].mon.ability == 9);
	CHECK(!l->battle.foes[1].present);
	CHECK(l->battle.turn == 0);		// (not read: the page says no turn then)
	// no foe read yet (the last battle's is still there): no battle
	{ pkmn::Snapshot s0 = s; s0.foes.clear(); CHECK(gba::toLive(s0, &t, &rom, item)->battle.kind == nds::BattleKind::NONE); }
	// the turns done, and the foe's own ability (Skill Swap, or its species' second) instead of its species' first
	s.turn = 0; s.foes[0].ability = 31;
	l = gba::toLive(s, &t, &rom, item);
	CHECK(l->battle.turn == 1 && l->battle.foes[0].mon.ability == 31);
	s.foes[0].ability = 999;		// (not an ability: the species')
	CHECK(gba::toLive(s, &t, &rom, item)->battle.foes[0].mon.ability == 9);
	s.foes[0].ability = 0;
	// the Here page: the Day Care's level worked out from the experience, the roaming Pokémon, the Repel, the time of day
	CHECK(l->daycare.empty() && l->roamers.empty() && !l->repelSteps && l->timeOfDay == nds::TimeOfDay::DAY);
	s.dayCare.push_back(f);
	s.dayCare[0].level = 0; s.dayCare[0].exp = nds::expForLevel(rom.species[25].growth, 21) - 1;
	s.route5.push_back(s.dayCare[0]);
	s.eggSteps = 12; s.repel = 90; s.time = pkmn::Snapshot::Time::NIGHT;
	s.roamer = { 25, 60, 40, 3, 21 };
	l = gba::toLive(s, &t, &rom, item);
	CHECK(l->daycare.size() == 1 && l->daycare[0].level == 20 && l->eggSteps == 12 && l->repelSteps == 90);
	CHECK(l->otherDaycare.size() == 1 && l->otherDaycare[0].level == 20);
	CHECK(l->timeOfDay == nds::TimeOfDay::NIGHT);
	CHECK(l->roamers.size() == 1 && l->roamers[0].active && l->roamers[0].species == 25 && l->roamers[0].zone == (3 << 8 | 21) && l->roamers[0].level == 40);
	s.trainerBattle = true; s.doubles = true;
	// a double battle: the one beside the lead, the stat stages, and the trainer when the foe's party is theirs
	s.mate = f; s.mate.hp = 12; s.mate.stages[3] = -2;
	s.foes[0].stages[1] = 1;
	s.foeParty = { f, m };
	nds::Trainer tr;
	tr.id = 9; tr.name = "Tester"; tr.team.resize(2);
	tr.team[0].species = 25; tr.team[1].species = 252;
	rom.trainers[9] = tr;
	s.opponent = 9;
	l = gba::toLive(s, &t, &rom, item);
	CHECK(l->battle.kind == nds::BattleKind::DOUBLE_TRAINER && l->battle.trainerId == 9);
	CHECK(l->battle.ours[1].present && l->battle.ours[1].mon.species == 25 && l->battle.ours[1].stages[3] == -2);
	CHECK(l->battle.foes[0].stages[1] == 1 && l->battle.ours[0].stages[1] == 0);
	s.foeParty.push_back(f);	// (two trainers at once: the second one's after the first's)
	CHECK(gba::toLive(s, &t, &rom, item)->battle.trainerId == 9);
	s.doubles = false;			// (one trainer: the whole party has to be theirs)
	l = gba::toLive(s, &t, &rom, item);
	CHECK(l->battle.trainerId == 0 && !l->battle.ours[1].present);
	s.foeParty = { m, f };		// (another's party: the id is an old one)
	CHECK(gba::toLive(s, &t, &rom, item)->battle.trainerId == 0);
	s.foeParty = { f, m };
	CHECK(gba::toLive(s, &t, &rom, item)->battle.trainerId == 9);
	s.trainerBattle = false;
	CHECK(gba::toLive(s, &t, &rom, item)->battle.trainerId == 0);
	// the Safari Zone: a battle with nobody of ours, and the wild one's item
	s.lead = pkmn::Mon(); s.opponent = 0; s.foeParty = { f };
	CHECK(gba::toLive(s, &t, &rom, item)->battle.kind == nds::BattleKind::NONE);
	s.safari = { true, 28, 500, 7, 12, 2, 0 };
	s.foes[0].item = 13;
	l = gba::toLive(s, &t, &rom, item);
	const nds::Battle::Safari& z = l->battle.safari;
	CHECK(l->battle.kind == nds::BattleKind::WILD && !l->battle.ours[0].present && l->battle.foes[0].present);
	CHECK(l->battle.foes[0].mon.item == 17);
	CHECK(z.on && z.balls == 28 && z.steps == 500 && z.flee == 7 && z.caught == 12 && z.angry == 2 && z.eating == 0);
}

int main()
{
	// (the guides' folder: loadGuide's)
	if (getenv("BANANA_GBA_GUIDE"))
	{
		playThrough(nds::GameId::RUBY, "AXVS", 0x804, {});
		playThrough(nds::GameId::SAPPHIRE, "AXPS", 0x804, {});
		playThrough(nds::GameId::EMERALD, "BPES", 0x864, {});
		playThrough(nds::GameId::FIRERED, "BPRS", 0x82c, { 438, 439, 440, 739, 740, 741 });
		playThrough(nds::GameId::LEAFGREEN, "BPGS", 0x82c, { 438, 439, 440, 739, 740, 741 });
	}
	else fprintf(stderr, "no BANANA_GBA_GUIDE: the guides not played through\n");
	testTypes();
	testLive();
	return report("gba-live-test");
}
