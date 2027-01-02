// banana-ui: the DS Pokémon companion's shared helpers (model.h): the game in a ROM header, the type chart of the DS
// games (Generations IV and V: no Fairy; Steel resists Ghost and Dark), a Pokémon's shininess and Hidden Power.
#include "nds/model.h"
#include <atomic>
#include <algorithm>
#include <cmath>
#include <set>
#include <iterator>
#include <cstring>
#include <tuple>

namespace banana::nds
{
	Game detectGame(const uint8_t* h, size_t n)
	{
		Game g;
		if (!h || n < 0x200) return g;
		g.code.assign((const char*)h + 0x0c, 4);
		g.revision = h[0x1e];
		g.dsiEnhanced = (h[0x12] & 0x02) != 0;	// unit code: 2 = DS + DSi
		static const struct { const char* c; GameId id; Gen gen; const char* t; } G[] = {
			{ "ADA", GameId::DIAMOND, Gen::IV, "Diamond" }, { "APA", GameId::PEARL, Gen::IV, "Pearl" },
			{ "CPU", GameId::PLATINUM, Gen::IV, "Platinum" }, { "IPK", GameId::HEARTGOLD, Gen::IV, "HeartGold" },
			{ "IPG", GameId::SOULSILVER, Gen::IV, "SoulSilver" }, { "IRB", GameId::BLACK, Gen::V, "Black" },
			{ "IRA", GameId::WHITE, Gen::V, "White" }, { "IRE", GameId::BLACK2, Gen::V, "Black 2" },
			{ "IRD", GameId::WHITE2, Gen::V, "White 2" } };
		// the game by its first three letters, any revision (header 0x1E: the RAM reader finds and checks its places,
		// ram.h); the language by the fourth, from the releases whose text banks the ROM reader was checked on. To add
		// one (D German, F French, I Italian, S Spanish, J Japanese, K Korean): check rom.cpp's text banks and names on
		// that ROM (tests/nds-rom-test), then list its letter here
		static const char CHECKED_LANGUAGES[] = {
			'E',	// USA, and the English European dumps that carry it
			'S',	// Spain (the Latin American fan translations keep its code)
			'O',	// Black 2/White 2's international English code
		};
		const char lang = g.code.size() == 4 ? g.code[3] : 0;
		if (std::find(std::begin(CHECKED_LANGUAGES), std::end(CHECKED_LANGUAGES), lang) == std::end(CHECKED_LANGUAGES)) return g;
		for (auto& e : G)
			if (!g.code.compare(0, 3, e.c))
			{
				g.id = e.id; g.gen = e.gen; g.title = e.t;
				g.dexSize = e.gen == Gen::IV ? 493 : 649;
				return g;
			}
		return g;
	}

	template <class T, size_t N> static bool same(const T (&a)[N], const T (&b)[N]) { return std::equal(a, a + N, b); }
	template <class T, class F> static bool same(const std::vector<T>& a, const std::vector<T>& b, F eq) { return std::equal(a.begin(), a.end(), b.begin(), b.end(), eq); }

	static bool sameMon(const Mon& a, const Mon& b)
	{
		auto t = [](const Mon& m)
		{
			return std::tie(m.pid, m.species, m.item, m.ability, m.form, m.level, m.friendship, m.pokerus, m.nick, m.otName, m.otId, m.otSecret, m.exp,
				m.hp, m.maxHp, m.status, m.metLocation, m.metLevel, m.ball, m.egg, m.female, m.nature);
		};
		return t(a) == t(b) && same(a.stats, b.stats) && same(a.ivs, b.ivs) && same(a.evs, b.evs) && same(a.moves, b.moves) && same(a.pp, b.pp) && same(a.ppUps, b.ppUps);
	}

	static bool sameBattle(const Battle& a, const Battle& b)
	{
		auto one = [](const Battler& x, const Battler& y) { return x.present == y.present && same(x.types, y.types) && same(x.stages, y.stages) && sameMon(x.mon, y.mon); };
		auto safari = [](const Battle::Safari& z) { return std::tie(z.on, z.balls, z.steps, z.caught, z.flee, z.angry, z.eating); };
		return a.kind == b.kind && safari(a.safari) == safari(b.safari) &&
			a.trainerId == b.trainerId && a.turn == b.turn && one(a.ours[0], b.ours[0]) && one(a.ours[1], b.ours[1]) &&
			one(a.foes[0], b.foes[0]) && one(a.foes[1], b.foes[1]) && same(a.foeParty, b.foeParty, sameMon);
	}

	bool sameButClockAndPlace(const Live& a, const Live& b)
	{
		auto t = [](const Live& l)
		{
			return std::tie(l.valid, l.trainerName, l.gender, l.tid, l.sid, l.trainerKnown, l.zone, l.money, l.badges, l.dexSeen, l.dexCaught, l.timeOfDay,
				l.season, l.weekday, l.flags, l.trainersBeaten, l.champion);
		};
		auto item = [](const BagItem& x, const BagItem& y) { return x.item == y.item && x.count == y.count; };
		auto roamer = [](const Roamer& x, const Roamer& y) { return std::tie(x.species, x.zone, x.level, x.hp, x.active) == std::tie(y.species, y.zone, y.level, y.hp, y.active); };
		return t(a) == t(b) && same(a.party, b.party, sameMon) && same(a.roamers, b.roamers, roamer) && sameBattle(a.battle, b.battle) &&
			std::equal(a.bag.begin(), a.bag.end(), b.bag.begin(), b.bag.end(), [&](const auto& x, const auto& y) { return x.first == y.first && same(x.second, y.second, item); });
	}

	bool sameSteps(const Live& a, const Live& b)
	{
		return a.repelSteps == b.repelSteps && a.eggSteps == b.eggSteps && same(a.daycare, b.daycare, sameMon) && same(a.otherDaycare, b.otherDaycare, sameMon);
	}

	bool maybeRomHack(const uint8_t* h, size_t n)
	{
		return h && n >= 0x200 && detectGame(h, n).id == GameId::NONE && (!memcmp(h + 0x0c, "IPK", 3) || !memcmp(h + 0x0c, "IPG", 3));
	}

	// attacker x defender in quarters (4 = normal); only the cells that differ from 4 are listed
	static const struct { Type a, d; uint8_t q; } CHART[] = {
		{ NORMAL, ROCK, 2 }, { NORMAL, GHOST, 0 }, { NORMAL, STEEL, 2 },
		{ FIGHTING, NORMAL, 8 }, { FIGHTING, FLYING, 2 }, { FIGHTING, POISON, 2 }, { FIGHTING, ROCK, 8 }, { FIGHTING, BUG, 2 },
		{ FIGHTING, GHOST, 0 }, { FIGHTING, STEEL, 8 }, { FIGHTING, PSYCHIC, 2 }, { FIGHTING, ICE, 8 }, { FIGHTING, DARK, 8 },
		{ FLYING, FIGHTING, 8 }, { FLYING, ROCK, 2 }, { FLYING, BUG, 8 }, { FLYING, STEEL, 2 }, { FLYING, GRASS, 8 }, { FLYING, ELECTRIC, 2 },
		{ POISON, POISON, 2 }, { POISON, GROUND, 2 }, { POISON, ROCK, 2 }, { POISON, GHOST, 2 }, { POISON, STEEL, 0 }, { POISON, GRASS, 8 },
		{ GROUND, FLYING, 0 }, { GROUND, POISON, 8 }, { GROUND, ROCK, 8 }, { GROUND, BUG, 2 }, { GROUND, STEEL, 8 }, { GROUND, FIRE, 8 },
		{ GROUND, GRASS, 2 }, { GROUND, ELECTRIC, 8 },
		{ ROCK, FIGHTING, 2 }, { ROCK, FLYING, 8 }, { ROCK, GROUND, 2 }, { ROCK, BUG, 8 }, { ROCK, STEEL, 2 }, { ROCK, FIRE, 8 }, { ROCK, ICE, 8 },
		{ BUG, FIGHTING, 2 }, { BUG, FLYING, 2 }, { BUG, POISON, 2 }, { BUG, GHOST, 2 }, { BUG, STEEL, 2 }, { BUG, FIRE, 2 }, { BUG, GRASS, 8 },
		{ BUG, PSYCHIC, 8 }, { BUG, DARK, 8 },
		{ GHOST, NORMAL, 0 }, { GHOST, GHOST, 8 }, { GHOST, STEEL, 2 }, { GHOST, PSYCHIC, 8 }, { GHOST, DARK, 2 },
		{ STEEL, ROCK, 8 }, { STEEL, STEEL, 2 }, { STEEL, FIRE, 2 }, { STEEL, WATER, 2 }, { STEEL, ELECTRIC, 2 }, { STEEL, ICE, 8 },
		{ FIRE, ROCK, 2 }, { FIRE, BUG, 8 }, { FIRE, STEEL, 8 }, { FIRE, FIRE, 2 }, { FIRE, WATER, 2 }, { FIRE, GRASS, 8 }, { FIRE, ICE, 8 },
		{ FIRE, DRAGON, 2 },
		{ WATER, GROUND, 8 }, { WATER, ROCK, 8 }, { WATER, FIRE, 8 }, { WATER, WATER, 2 }, { WATER, GRASS, 2 }, { WATER, DRAGON, 2 },
		{ GRASS, FLYING, 2 }, { GRASS, POISON, 2 }, { GRASS, GROUND, 8 }, { GRASS, ROCK, 8 }, { GRASS, BUG, 2 }, { GRASS, STEEL, 2 },
		{ GRASS, FIRE, 2 }, { GRASS, WATER, 8 }, { GRASS, GRASS, 2 }, { GRASS, DRAGON, 2 },
		{ ELECTRIC, FLYING, 8 }, { ELECTRIC, GROUND, 0 }, { ELECTRIC, WATER, 8 }, { ELECTRIC, GRASS, 2 }, { ELECTRIC, ELECTRIC, 2 },
		{ ELECTRIC, DRAGON, 2 },
		{ PSYCHIC, FIGHTING, 8 }, { PSYCHIC, POISON, 8 }, { PSYCHIC, STEEL, 2 }, { PSYCHIC, PSYCHIC, 2 }, { PSYCHIC, DARK, 0 },
		{ ICE, FLYING, 8 }, { ICE, GROUND, 8 }, { ICE, STEEL, 2 }, { ICE, FIRE, 2 }, { ICE, WATER, 2 }, { ICE, GRASS, 8 }, { ICE, ICE, 2 },
		{ ICE, DRAGON, 8 },
		{ DRAGON, STEEL, 2 }, { DRAGON, DRAGON, 8 },
		{ DARK, FIGHTING, 2 }, { DARK, GHOST, 8 }, { DARK, STEEL, 2 }, { DARK, PSYCHIC, 8 }, { DARK, DARK, 2 },
	};
	// Generation VI's changes: Fairy, and Steel no longer resisting Ghost and Dark
	static const struct { Type a, d; uint8_t q; } FAIRY_CHART[] = {
		{ FAIRY, FIGHTING, 8 }, { FAIRY, DRAGON, 8 }, { FAIRY, DARK, 8 }, { FAIRY, POISON, 2 }, { FAIRY, STEEL, 2 }, { FAIRY, FIRE, 2 },
		{ FIGHTING, FAIRY, 2 }, { BUG, FAIRY, 2 }, { DARK, FAIRY, 2 }, { DRAGON, FAIRY, 0 }, { POISON, FAIRY, 8 }, { STEEL, FAIRY, 8 },
	};
	static std::atomic<bool> modernChart{ false };
	void useModernTypeChart(bool on) { modernChart = on; }
	const char* typeName(Type t)
	{
		static const char* const NAMES[NUM_TYPES] = { "Normal", "Fighting", "Flying", "Poison", "Ground", "Rock", "Bug",
			"Ghost", "Steel", "Fire", "Water", "Grass", "Electric", "Psychic", "Ice", "Dragon", "Dark", "Fairy" };
		return t < NUM_TYPES ? NAMES[t] : "";
	}
	int numTypes() { return modernChart ? (int)NUM_TYPES : (int)FAIRY; }
	static int one(Type a, Type d)
	{
		const bool m = modernChart;
		if (a >= NUM_TYPES || d >= NUM_TYPES) return 4;
		if (a == FAIRY || d == FAIRY)
		{
			if (!m) return 4;
			for (auto& c : FAIRY_CHART) if (c.a == a && c.d == d) return c.q;
			return 4;
		}
		if (m && d == STEEL && (a == GHOST || a == DARK)) return 4;
		for (auto& c : CHART) if (c.a == a && c.d == d) return c.q;
		return 4;
	}
	int effectiveness(Type atk, Type d1, Type d2)
	{
		int q = one(atk, d1);
		if (d2 != NO_TYPE && d2 != d1) q = q * one(atk, d2) / 4;
		return q;
	}

	// shiny: (TID ^ SID ^ PID high ^ PID low) < 8 in Generations IV and V
	bool Mon::shiny() const { return ((otId ^ otSecret ^ (pid >> 16) ^ (pid & 0xffff)) & 0xffff) < 8; }

	// Hidden Power from the IVs' lowest and second-lowest bits (HP, Atk, Def, Speed, SpA, SpD), Generations III-V:
	// type = (bits * 15 / 63) over Fighting..Dark (Normal never), power 30..70
	int Mon::hiddenPowerType() const
	{
		int a = 0;
		for (int i = 0; i < 6; i++) a |= (ivs[i] & 1) << i;
		static const Type T[16] = { FIGHTING, FLYING, POISON, GROUND, ROCK, BUG, GHOST, STEEL, FIRE, WATER, GRASS,
			ELECTRIC, PSYCHIC, ICE, DRAGON, DARK };
		return T[a * 15 / 63];
	}
	int Mon::hiddenPowerPower() const
	{
		int b = 0;
		for (int i = 0; i < 6; i++) b |= ((ivs[i] >> 1) & 1) << i;
		return b * 40 / 63 + 30;
	}

	bool RomData::setRegional(const char* name, const std::vector<uint16_t>& of, int first, int last)
	{
		if (last < first) return false;
		std::vector<uint16_t> order((size_t)(last - first) + 1, 0);
		for (size_t s = 1; s < of.size() && s <= (size_t)game.dexSize; s++)
		{
			if (of[s] < first || of[s] > last) continue;
			uint16_t& at = order[(size_t)(of[s] - first)];
			if (at) return false;
			at = (uint16_t)s;
		}
		if (std::find(order.begin(), order.end(), 0) != order.end()) return false;
		regional = std::move(order);
		regionalFirst = (uint8_t)first;
		region = name;
		return true;
	}

	std::vector<uint16_t> wildZones(const RomData& rom, int map, float x, float y, std::string* place)
	{
		if (place) place->clear();
		if (map < 0 || map >= (int)rom.regionMaps.size()) return {};
		auto layer = [&](int i) { return i >= 0 && i < (int)rom.regionMaps.size() && rom.regionMaps[(size_t)i].name == rom.regionMaps[(size_t)map].name; };
		std::vector<std::string> names;
		std::set<uint16_t> drawn;	// (the names that have squares of their own)
		for (int i = 0; i < (int)rom.regionMaps.size(); i++)
		{
			if (!layer(i)) continue;
			const RegionMap& m = rom.regionMaps[(size_t)i];
			const int cx = (int)std::floor((x - m.cellX) / std::max(1, m.cell)), cy = (int)std::floor((y - m.cellY) / std::max(1, m.cell));
			for (size_t c = 0; c < m.cells.size(); c++)
			{
				if (m.cells[c] >= rom.locationNames.size()) continue;
				drawn.insert(m.cells[c]);
				if (cx < 0 || cy < 0 || cx >= m.gridW || c != (size_t)cy * (size_t)m.gridW + (size_t)cx) continue;
				const std::string& n = rom.locationNames[m.cells[c]];
				if (!n.empty() && std::find(names.begin(), names.end(), n) == names.end()) names.push_back(n);
			}
		}
		if (place && !names.empty()) *place = names[0];
		// (one with squares is only at those: its spot is all of them in one rectangle, with a bent route's corner in it)
		auto hasSquares = [&](const std::string& n) { return std::any_of(drawn.begin(), drawn.end(), [&](uint16_t id) { return rom.locationNames[id] == n; }); };
		for (auto& z : rom.zones)
		{
			const MapSpot& s = z.second.spot;
			const std::string& n = z.second.name;
			if (layer(s.map) && x >= s.x && x < s.x + s.w && y >= s.y && y < s.y + s.h && !n.empty() && !z.second.encounters.empty() &&
				std::find(names.begin(), names.end(), n) == names.end() && !hasSquares(n)) names.push_back(n);
		}
		std::vector<uint16_t> v;
		for (auto& n : names)
		{
			const size_t first = v.size();
			for (auto& z : rom.zones)
				if (z.second.name == n && !z.second.encounters.empty() &&
					std::none_of(v.begin() + first, v.end(), [&](uint16_t o) { return rom.zones.at(o).encounters == z.second.encounters; })) v.push_back(z.first);
		}
		return v;
	}

	bool sameArea(const RomData* rom, uint16_t a, uint16_t b)
	{
		if (a == b) return true;
		if (!rom || !a || !b) return false;
		auto x = rom->zones.find(a), y = rom->zones.find(b);
		return x != rom->zones.end() && y != rom->zones.end() && !x->second.name.empty() && x->second.name == y->second.name;
	}
}
