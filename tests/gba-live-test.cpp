// The GBA games' Snapshot as the DS companion's Live (src/gba/gen3live.cpp): types in nds order, species by national
// number, items through the map, the battle's kind, the bag's pockets, the place and the trainer.
#include "gba/gen3live.h"
#include "nds/guide.h"
#include "nds/logic.h"
#include <cstdio>
#include <cstdlib>

using namespace banana;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

struct FakeRom : nds::RomData
{
	std::shared_ptr<const nds::Sprite> sprite(uint16_t, bool, uint8_t) const override { return nullptr; }
};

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
	if (!nds::loadGuide(g, d, &why, &res)) { fprintf(stderr, "FAIL %s: no guide (%s)\n", code, why.c_str()); fails++; return; }
	pkmn::Snapshot s;
	s.seen = true;
	pkmn::Mon m; m.species = 25; m.level = 5;
	s.badges = 0;
	s.flags.assign(0x12c, 0); s.trainersBeaten.assign(108, 0);
	auto set = [](std::vector<uint8_t>& v, int n, bool on = true) { if (on) v[n >> 3] |= (uint8_t)(1 << (n & 7)); else v[n >> 3] &= (uint8_t)~(1 << (n & 7)); };
	s.party.push_back(m);
	// whether the save shows it done by itself. One of the story it can't (a talk with Steven) is the goal till a later one
	// is done; after the League nothing is later, and the goal must be one it can
	auto seesIt = [](const nds::Milestone& x) { return !x.trainerIds.empty() || !x.doneFlags.empty() || x.badge || x.doneWhen.rfind("flag:", 0) == 0 || x.doneWhen == "champion" || x.doneWhen == "party"; };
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
			if (sees && (won || !next || seesIt(*next))) { fprintf(stderr, "FAIL %s: %s is the goal, not %s\n", d.game.c_str(), next ? next->id.c_str() : "nothing", ms.id.c_str()); fails++; return; }
			unseen++;
		}
		// done, as the game writes it down
		if (ms.badge) s.badges |= 1 << (ms.badge - 1);
		if (ms.kind != "champion") for (uint16_t t : ms.trainerIds) set(s.trainersBeaten, t);
		for (uint16_t f : ms.doneFlags) set(s.flags, f);
		if (ms.doneWhen.rfind("flag:", 0) == 0) set(s.flags, atoi(ms.doneWhen.c_str() + 5));
		if (ms.kind == "champion")
		{
			for (uint16_t t : ms.trainerIds) set(s.trainersBeaten, t);
			set(s.flags, clear);
			s.champion = won = true;
			for (int t : wiped) set(s.trainersBeaten, t, false);
		}
		const auto after = gba::toLive(s, nullptr, nullptr);
		const bool again = ms.id == "champion-rematch";		// (cleared at every Hall of Fame: the last goal, to be had again)
		if (sees && !again && !nds::milestoneDone(ms, *after, d, i)) { fprintf(stderr, "FAIL %s: %s stays undone\n", d.game.c_str(), ms.id.c_str()); fails++; }
		if (sees && !again && nds::nextMilestone(d, *after) == &ms) { fprintf(stderr, "FAIL %s: stuck at %s\n", d.game.c_str(), ms.id.c_str()); fails++; }
	}
	CHECK(won && shown > 20);
	fprintf(stderr, "gba-live: %s: %zu goals, %d shown one after another, %d the save can't show\n", d.game.c_str(), d.milestones.size(), shown, unseen);
}

int main()
{
	if (getenv("BANANA_GBA_GUIDE"))
	{
		playThrough(nds::GameId::RUBY, "AXVS", 0x804, {});
		playThrough(nds::GameId::SAPPHIRE, "AXPS", 0x804, {});
		playThrough(nds::GameId::EMERALD, "BPES", 0x864, {});
		playThrough(nds::GameId::FIRERED, "BPRS", 0x82c, { 438, 439, 440, 739, 740, 741 });
		playThrough(nds::GameId::LEAFGREEN, "BPGS", 0x82c, { 438, 439, 440, 739, 740, 741 });
	}
	CHECK(gba::ndsType(0) == nds::NORMAL && gba::ndsType(8) == nds::STEEL && gba::ndsType(9) == nds::NO_TYPE);
	CHECK(gba::ndsType(10) == nds::FIRE && gba::ndsType(17) == nds::DARK && gba::ndsType(23) == nds::FAIRY);
	pkmn::RomTables t;
	t.natDex.assign(412, 0);
	t.natDex[25] = 25;
	t.natDex[277] = 252;	// (Treecko: internal 277, national 252)
	FakeRom rom;
	rom.species.resize(400);
	rom.species[252].abilities[0] = 65;	// Overgrow
	rom.species[25].abilities[0] = 9;	// Static
	pkmn::Snapshot s;
	CHECK(!gba::toLive(s, &t, &rom)->valid);
	s.seen = true;
	pkmn::Mon m;
	m.species = 277; m.level = 12; m.pid = 0x12345678; m.otId = 0xBEEF0102; m.item = 13; m.ppBonuses = 0b11100100;
	m.moves[0] = 1; m.pp[0] = 35; m.ivs[3] = 31; m.stats[2] = 20;
	s.party.push_back(m);
	s.player = "MAY"; s.tid = 258; s.sid = 48879; s.playSeconds = 3725;
	s.group = 0; s.num = 16; s.x = 5; s.y = 9; s.money = 3000; s.badges = 0b101;
	s.trainersBeaten = { 0x20 }; s.flags = { 0, 0, 0, 0, 0x04 }; s.champion = true;
	s.dexOwned = { 0x01 }; s.dexSeen = { 0x02 };
	s.bag = true;
	s.pockets[2].push_back({ 4, 10 });		// Poké Balls x10
	s.pockets[0].push_back({ 13, 2 });		// Potion (Gen III 13)
	auto item = [](uint16_t i) -> uint16_t { return i == 13 ? 17 : i; };	// (Gen IV's Potion is 17)
	auto l = gba::toLive(s, &t, &rom, item);
	CHECK(l->valid && l->trainerName == "MAY" && l->tid == 258 && l->sid == 48879 && l->playSeconds == 3725);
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
	s.trainerBattle = true; s.doubles = true;
	CHECK(gba::toLive(s, &t, &rom, item)->battle.kind == nds::BattleKind::DOUBLE_TRAINER);
	if (fails) { fprintf(stderr, "gba-live: %d FAILED\n", fails); return 1; }
	fprintf(stderr, "gba-live: all passed\n");
	return 0;
}
