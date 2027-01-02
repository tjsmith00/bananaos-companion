// The GBA Pokémon games' ROM data for the DS companion (src/gba/gen3rom.cpp) on the player's own ROMs: known facts
// every one of the five must show, the timings, and a few sprites as PNGs for a look. Without the ROMs only the
// header checks run. The ROM hacks gba/hacks.h knows and this reads (the three Glazed releases, Gaia): their own facts,
// from a folder of them (searched one level down: hacks/<name>/<file>.gba), skipped when there is none.
//   gba-rom-test [roms-dir [png-dir [hacks-dir]]]   (or GBA_ROMS, GBA_HACKS)
#include "gba/gen3live.h"
#include "gba/gen3rom.h"
#include "gba/hacks.h"
#include "nds/guide.h"
#include "nds/rom.h"
#include "pictures.h"
#include "pokemon.h"
#include "test.h"
#include "nds-starters.h"
#include <cstring>
#include <thread>

using namespace banana;
using namespace banana::nds;

// the header alone: the five codes, anything else NONE (and a FireRed header with no tables behind it)
static void testHeaders()
{
	std::vector<uint8_t> h(0x200, 0);
	auto with = [&](const char* code, uint8_t rev) { memcpy(h.data() + 0xac, code, 4); h[0xbc] = rev; return gba::detectGame(h.data(), h.size()); };
	// (Ruby and Sapphire have no header tables: the code is enough; the others' hack check needs their tables)
	EQ(with("AXVE", 2).id, GameId::RUBY);
	EQ(with("AXPE", 2).gen, Gen::III);
	EQ(with("AXPE", 2).dexSize, 386);
	EQ(with("AXVE", 2).title, "Ruby");
	EQ(with("AXVE", 2).revision, 2);
	CHECK(!with("AXVE", 2).romHash.empty());
	EQ(with("AXVJ", 0).id, GameId::NONE);		// (Japanese)
	EQ(with("BPRE", 1).id, GameId::NONE);		// (no tables behind the header: not taken for FireRed)
	EQ(with("CPUE", 0).id, GameId::NONE);
	EQ(gba::detectGame(h.data(), 0x10).id, GameId::NONE);
	EQ(gba::itemToGen4(0), 0);
	EQ(gba::itemToGen4(1), 1);			// Master Ball
	EQ(gba::itemToGen4(13), 17);			// Potion
	EQ(gba::itemToGen4(68), 50);			// Rare Candy
	EQ(gba::itemToGen4(186), 220);		// Choice Band
	EQ(gba::itemToGen4(200), 234);		// Leftovers
	EQ(gba::itemToGen4(289), 328);		// TM01
	EQ(gba::itemToGen4(339), 420);		// HM01
	EQ(gba::itemToGen4(259), (gba::GEN3_ONLY + 259));	// Mach Bike
	EQ(gba::itemToGen4(5000), (gba::GEN3_ONLY + 5000));
}

static const Trainer* trainerNamed(const RomData& r, const char* nm, const char* cls)
{
	for (auto& t : r.trainers) if (t.second.name == nm && t.second.cls == cls && !t.second.team.empty()) return &t.second;
	return nullptr;
}

static const Location* zoneNamed(const RomData& r, const char* nm, EncounterKind k)
{
	for (auto& z : r.zones)
		if (z.second.name == nm)
			for (auto& e : z.second.encounters) if (e.kind == k) return &z.second;
	return nullptr;
}

static bool has(const Location* l, uint16_t species, EncounterKind k)
{
	if (!l) return false;
	for (auto& e : l->encounters) if (e.species == species && e.kind == k && e.percent > 0 && e.minLevel > 0) return true;
	return false;
}

// ---- what every one of the five must show -------------------------------------------------------------------------------
// species by national number
static void checkSpecies(const RomData& r)
{
	EQ(r.game.gen, Gen::III);
	EQ(r.game.dexSize, 386);
	EQ(r.species.size(), 387);
	EQ(r.moves.size(), 355);
	EQ(r.species[25].name, "Pikachu");
	EQ(r.species[25].types[0], ELECTRIC);
	EQ(r.species[386].name, "Deoxys");
	EQ(r.species[252].name, "Treecko");	// (internal 277: the national order, not the game's)
	EQ(r.species[1].types[0], GRASS);
	EQ(r.species[1].types[1], POISON);
	EQ(r.species[6].types[1], FLYING);
	EQ(r.species[197].types[0], DARK);		// (Gen III 17 -> 16)
	EQ(r.species[1].base[0], 45); EQ(r.species[1].base[3], 45); EQ(r.species[1].base[4], 65);
	EQ(r.species[150].base[4], 154);				// Mewtwo's Sp. Atk
	EQ(r.species[1].catchRate, 45);
	EQ(r.species[1].genderRatio, 31);
	EQ(r.species[1].baseFriendship, 70);
	EQ(r.species[1].growth, 3);
	EQ(r.species[1].baseExp, 64);
	EQ(r.species[1].evYield[4], 1);				// Bulbasaur: 1 Sp. Atk
	EQ(r.species[1].abilities[0], 65);			// Overgrow
	EQ(r.abilities.size() > 65 ? r.abilities[65] : "", "Overgrow");
	CHECK(r.abilityText.size() > 65 && !r.abilityText[65].empty());
	EQ(r.species[1].category, "Seed");
	EQ(r.species[1].height, 7); EQ(r.species[1].weight, 69);
	CHECK(r.species[1].dexText.size() > 40);
	CHECK(r.species[1].dexText.find('\n') == std::string::npos);
	// learnsets: Bulbasaur's Vine Whip at 10 in all five
	bool vine = false;
	for (auto& lm : r.species[1].learnset) if (lm.move == 22 && lm.level == 10) vine = true;
	CHECK(vine);
}

static void checkEvolutions(const RomData& r)
{
	// evolutions: Bulbasaur at 16; Eevee by stones (Gen IV item ids) and friendship
	CHECK(!r.species[1].evolutions.empty() && r.species[1].evolutions[0].into == 2 && r.species[1].evolutions[0].method == evo::LEVEL &&
		r.species[1].evolutions[0].param == 16 && r.species[1].evolutions[0].how == "Level 16");
	bool water = false, espeon = false, sil = false, nin = false;
	for (auto& e : r.species[133].evolutions)
	{
		if (e.into == 134 && e.method == evo::USE_ITEM && e.param < r.items.size() && r.items[e.param].name == "Water Stone") water = true;
		if (e.into == 196 && e.method == evo::FRIENDSHIP_DAY) espeon = true;
	}
	for (auto& e : r.species[265].evolutions) if (e.into == 266 && e.method == evo::LEVEL_PID_LOW && e.param == 7) sil = true;
	for (auto& e : r.species[290].evolutions) if (e.into == 292 && e.method == evo::LEVEL_SHEDINJA) nin = true;
	CHECK(water); CHECK(espeon); CHECK(sil); CHECK(nin);
	CHECK(!r.species[66].evolutions.empty() && r.species[67].evolutions.size() == 1 && r.species[67].evolutions[0].method == evo::TRADE);
}

static void checkMoves(const RomData& r)
{
	// TMs: Gen IV's numbering (HM01 = 93)
	EQ(r.tmMoves.size(), 100);
	EQ(r.tmMoves[0], 264);	// TM01 Focus Punch
	EQ(r.tmMoves[49], 315);	// TM50 Overheat
	EQ(r.tmMoves[92], 15);	// HM01 Cut
	EQ(r.tmMoves[99], 291);	// HM08 Dive
	auto learnsTm = [&](int sp, int tm) { auto& v = r.species[sp].tms; return std::find(v.begin(), v.end(), (uint16_t)tm) != v.end(); };
	CHECK(learnsTm(1, 6)); CHECK(learnsTm(1, 93)); CHECK(!learnsTm(1, 94));	// Bulbasaur: Toxic, Cut, not Fly
	EQ(r.species[151].tms.size(), 58);
	CHECK(r.species[129].tms.empty());	// Magikarp
	// moves
	EQ(r.moves[33].name, "Tackle");
	EQ(r.moves[33].power, 35); EQ(r.moves[33].type, NORMAL); EQ(r.moves[33].cat, MoveCategory::PHYSICAL);
	EQ(r.moves[33].accuracy, 95); EQ(r.moves[33].pp, 35);
	EQ(r.moves[52].cat, MoveCategory::SPECIAL);		// Ember (Fire: special in Gen III)
	EQ(r.moves[242].cat, MoveCategory::SPECIAL);	// Crunch (Dark: special in Gen III)
	EQ(r.moves[45].cat, MoveCategory::STATUS);		// Growl
	EQ(r.moves[98].priority, 1);							// Quick Attack
	EQ((int8_t)r.moves[68].priority, -5);					// Counter
	EQ(r.moves[174].type, NO_TYPE);					// Curse (???)
	EQ(r.moves[85].effectChance, 10);						// Thunderbolt
	CHECK(!r.moves[1].description.empty() && !r.moves[354].description.empty());
}

static void checkItems(const RomData& r)
{
	// items in Gen IV's numbering
	EQ(r.items[1].name, "Master Ball");
	EQ(r.items[1].pocket, POCKET_BALLS);
	EQ(r.items[17].name, "Potion");
	EQ(r.items[17].price, 300);
	EQ(r.items[17].pocket, POCKET_MEDICINE);
	CHECK(!r.items[17].description.empty());
	EQ(r.items[328].name, "TM01");
	EQ(r.items[328].pocket, POCKET_TMS);
	EQ(r.items[420].name, "HM01");
	EQ(r.items[234].name, "Leftovers");
	EQ(r.natures.size(), 25);
	if (!r.natures.empty()) { EQ(r.natures[0], "Hardy"); EQ(r.natures[24], "Quirky"); }
}

static void checkTrainers(const RomData& r, bool frlg)
{
	// trainers: the first gym's leader
	const Trainer* leader = trainerNamed(r, frlg ? "Brock" : "Roxanne", "Leader");
	CHECK(leader != nullptr);
	if (leader)
	{
		const TrainerMon& ace = leader->team.back();
		EQ(ace.species, (frlg ? 95 : 299));	// Onix / Nosepass
		EQ(ace.level, frlg ? 14 : 15);
		CHECK(ace.moves[0] != 0);
		fprintf(stderr, "  %s %s:", leader->cls.c_str(), leader->name.c_str());
		for (auto& m : leader->team) fprintf(stderr, " %s %d [%s %s %s %s]%s", r.species[m.species].name.c_str(), m.level,
			r.moves[m.moves[0]].name.c_str(), r.moves[m.moves[1]].name.c_str(), r.moves[m.moves[2]].name.c_str(), r.moves[m.moves[3]].name.c_str(),
			m.item ? (" @" + r.items[m.item].name).c_str() : "");
		fprintf(stderr, "\n");
	}
	bool doubles = false;
	for (auto& tr : r.trainers) doubles |= tr.second.doubleBattle;
	CHECK(doubles);
	CHECK(r.trainers.size() > 300);
}

static void checkPlaces(const RomData& r, bool frlg)
{
	// places: Route 101 / Route 1 grass
	const Location* route = zoneNamed(r, frlg ? "Route 1" : "Route 101", EncounterKind::GRASS);
	CHECK(route != nullptr);
	if (frlg) { CHECK(has(route, 16, EncounterKind::GRASS)); CHECK(has(route, 19, EncounterKind::GRASS)); }
	else { CHECK(has(route, 263, EncounterKind::GRASS)); CHECK(has(route, 265, EncounterKind::GRASS)); }
	if (route) { int sum = 0; for (auto& e : route->encounters) if (e.kind == EncounterKind::GRASS) sum += e.percent; EQ(sum, 100); }
	CHECK(route && (route->id >> 8) < 64);
	const Location* rod = zoneNamed(r, frlg ? "Route 4" : "Route 104", EncounterKind::OLD_ROD);
	CHECK(has(rod, 129, EncounterKind::OLD_ROD));	// Magikarp
	CHECK(zoneNamed(r, frlg ? "Rock Tunnel" : "Route 111", EncounterKind::ROCK_SMASH) != nullptr);
	EQ(r.locationNames.size() >= 256, true);
	EQ(r.locationNames[frlg ? 0x58 : 0], frlg ? "Pallet Town" : "Littleroot Town");
}

static void checkSprites(const RomData& r, bool emerald, const std::string& pngDir)
{
	auto t1 = std::chrono::steady_clock::now();
	auto s = r.sprite(25);
	double spriteMs = msSince(t1);
	CHECK(s != nullptr);
	if (s)
	{
		EQ(s->w, 64); EQ(s->h, 64);
		EQ(s->frames.size(), (emerald ? 2 : 1));
		EQ(s->anim.empty(), !emerald);
		CHECK(s->normal != s->shiny);
		int opaque = 0; for (uint8_t c : s->frames[0]) opaque += c != 0;
		CHECK(opaque > 500 && opaque < 4096);
	}
	if (auto dx = r.sprite(386)) { EQ(dx->frames.size(), 1); CHECK(dx->anim.empty()); }	// (the game's own form, still)
	CHECK(r.sprite(0) == nullptr);
	CHECK(r.sprite(387) == nullptr);
	auto u = r.sprite(201, false, 1), ua = r.sprite(201);
	CHECK(u && ua && u->frames[0] != ua->frames[0]);	// Unown B is not A
	// every species decodes
	t1 = std::chrono::steady_clock::now();
	int bad = 0;
	for (int d = 1; d <= 386; d++) { auto x = r.sprite((uint16_t)d); if (!x || x->frames.empty()) bad++; }
	double allMs = msSince(t1);
	EQ(bad, 0);
	fprintf(stderr, "  a sprite %.2f ms, all 386 %.0f ms\n", spriteMs, allMs);
	if (pngDir.empty()) return;
	for (uint16_t d : { 1, 6, 25, 150, 201, 252, 384, 386 })
	{
		auto x = r.sprite(d);
		if (!x) continue;
		const std::string base = pngDir + "/" + r.game.title + "-" + std::to_string(d);
		savePng(*x, false, base + ".png"); savePng(*x, true, base + "-shiny.png");
		if (x->frames.size() > 1) savePng(*x, false, base + "-f2.png", 1);
	}
}

// the Safari Zone's addresses, by the code that sets them: the balls and the steps stored from addresses kept side by side
// (entering it), and the two factors after the catch rate's division by 1275 (a battle's start)
static void checkSafari(const RomBytes& b, const pkmn::GameProfile* p)
{
	CHECK(p && p->safari.balls && p->safari.battle);
	if (!p) return;
	const pkmn::SafariAt& z = p->safari;
	auto word = [&](size_t a) -> uint32_t
	{
		if (a + 4 > b.size()) return 0;
		const uint8_t* p4 = b.data() + a;
		return p4[0] | p4[1] << 8 | p4[2] << 16 | (uint32_t)p4[3] << 24;
	};
	bool entering = false, factors = false;
	for (size_t a = 0; a + 4 <= b.size() && a < 0x200000; a += 4)
	{
		entering = entering || (word(a) == z.balls && word(a + 4) == z.balls + 2);
		if (word(a) != 1275) continue;
		// (the function's pool has the struct's address, or, in Ruby and Sapphire, the factors' places in it)
		bool base = false, caught = false, flee = false;
		for (size_t k = a < 0x400 ? 0 : a - 0x400; k < a + 0x100; k += 2)
		{
			const uint32_t v = k % 4 ? 0 : word(k);
			const uint16_t i = (uint16_t)word(k);
			base = base || v == z.battle;
			flee = flee || (z.fixed ? v == (uint32_t)z.flee : (i & 0xf8ff) == (0x3000 | z.flee));	// adds r, #n
			caught = caught || (z.fixed ? v == (uint32_t)z.flee + 1 : (i & 0xf8ff) == (0x3000 | (z.flee + 1)));
		}
		factors = factors || (base && caught && flee);
	}
	CHECK(entering, "%s: no code sets the balls at %08x", p->name, z.balls);
	CHECK(factors, "%s: no battle starts with the factors at %x", p->name, (unsigned)z.flee);
}

static void testRom(const std::string& path, const std::string& pngDir)
{
	auto rom = std::make_shared<const RomBytes>(readFile(path));
	auto t0 = std::chrono::steady_clock::now();
	Game g = gba::detectGame(rom->data(), rom->size());
	double detectMs = msSince(t0);
	if (g.id == GameId::NONE || g.id == GameId::HACK) { fprintf(stderr, "%s: not one of the five, skipped\n", path.c_str()); return; }
	EQ(gba::detectGame(rom->data(), rom->size()).romHash, g.romHash);
	checkSafari(*rom, pkmn::detectGame(rom->data(), rom->size()));
	if (g.id != GameId::RUBY && g.id != GameId::SAPPHIRE)
	{
		// a ROM hack the list doesn't know isn't supported: its species names moved to a longer table (a CFRU FireRed, a
		// patched Emerald), or a type past Dark in the base stats
		std::vector<uint8_t> h(rom->data(), rom->data() + rom->size());
		uint32_t sp; memcpy(&sp, h.data() + 0x144, 4); sp += 11 * 100; memcpy(h.data() + 0x144, &sp, 4);
		EQ(gba::detectGame(h.data(), h.size()).id, GameId::NONE);
		h.assign(rom->data(), rom->data() + rom->size());
		uint32_t bs; memcpy(&bs, h.data() + 0x1bc, 4);
		h[bs - 0x08000000u + 28 * 35 + 7] = 23;	// (Clefairy)
		EQ(gba::detectGame(h.data(), h.size()).id, GameId::NONE);
	}
	t0 = std::chrono::steady_clock::now();
	pkmn::RomTables t = pkmn::findTables(rom->data(), rom->size());
	t.rom = rom;
	double tablesMs = msSince(t0);
	t0 = std::chrono::steady_clock::now();
	auto r = gba::readRomData(t, g, "");
	double readMs = msSince(t0);
	CHECK(r, "%s: no RomData", path.c_str());
	if (!r) return;
	const bool frlg = g.id == GameId::FIRERED || g.id == GameId::LEAFGREEN, emerald = g.id == GameId::EMERALD;
	checkSpecies(*r);
	// the region's own Pokédex: the national one's first 151 in Kanto, Treecko to Deoxys in Hoenn
	EQ(r->region, frlg ? "Kanto" : "Hoenn");
	EQ(r->regional.size(), frlg ? 151 : 202);
	if (!r->regional.empty()) { EQ(r->regional.front(), frlg ? 1 : 252); EQ(r->regional[9], frlg ? 10 : 261); EQ(r->regional.back(), frlg ? 151 : 386); }
	checkEvolutions(*r);
	checkMoves(*r);
	checkItems(*r);
	checkTrainers(*r, frlg);
	checkRivals(*r, frlg ? 1 : 252, frlg ? 9 : emerald ? 5 : 4);
	checkPlaces(*r, frlg);
	checkSprites(*r, emerald, pngDir);
	fprintf(stderr, "%s rev %d: detect %.1f ms, pkmn tables %.0f ms, RomData %.0f ms; %zu trainers, %zu zones, %zu items\n", g.title.c_str(),
		g.revision, detectMs, tablesMs, readMs, r->trainers.size(), r->zones.size(), r->items.size());
}

// ---- the ROM hacks ----------------------------------------------------------------------------------------------
static const Species* named(const RomData& r, const char* nm, uint16_t* at = nullptr)
{
	for (size_t i = 1; i < r.species.size(); i++) if (r.species[i].name == nm) { if (at) *at = (uint16_t)i; return &r.species[i]; }
	return nullptr;
}
static bool types(const Species* s, Type a, Type b) { return s && s->types[0] == a && s->types[1] == b; }
static const Location* placeNamed(const RomData& r, const char* nm)
{
	for (auto& z : r.zones) if (z.second.name == nm && !z.second.encounters.empty()) return &z.second;
	return nullptr;
}
static bool meets(const RomData& r, const Location* l, const char* species, EncounterKind k)
{
	if (!l) return false;
	for (auto& e : l->encounters) if (e.kind == k && e.species < r.species.size() && r.species[e.species].name == species && e.percent && e.minLevel) return true;
	return false;
}
// the first trainer of that class and name whose team is these species at these levels
static bool team(const RomData& r, const char* cls, const char* nm, std::initializer_list<std::pair<const char*, int>> want)
{
	for (auto& t : r.trainers)
	{
		if (t.second.cls != cls || t.second.name != nm || t.second.team.size() != want.size()) continue;
		size_t i = 0; bool ok = true;
		for (auto& w : want)
		{
			const TrainerMon& m = t.second.team[i++];
			ok = ok && m.species < r.species.size() && r.species[m.species].name == w.first && m.level == w.second;
		}
		if (ok) return true;
	}
	return false;
}

// Pokémon Unbound (CFRU, the Borrius region): Fairy, the newer generations, the split, its first town and gym
static void checkUnbound(const RomData& r)
{
	CHECK(types(named(r, "Clefairy"), FAIRY, FAIRY));
	CHECK(types(named(r, "Sylveon"), FAIRY, FAIRY));
	CHECK(types(named(r, "Deino"), DARK, DRAGON));
	CHECK(named(r, "Grookey") != nullptr);			// (Generation VIII)
	CHECK(r.moves.size() > 355);
	EQ(r.moves[242].cat, MoveCategory::PHYSICAL);	// Crunch
	EQ(r.moves[52].cat, MoveCategory::SPECIAL);		// Ember
	bool dresco = false;
	for (auto& z : r.zones) dresco |= z.second.name == "Dresco Town";
	CHECK(dresco);
	bool mirskle = false;
	for (auto& tr : r.trainers) mirskle |= tr.second.name == "Mirskle" && !tr.second.team.empty();
	CHECK(mirskle);
	uint16_t nat = 0; uint8_t form = 0;
	CHECK(gba::speciesOf(r, 1, nat, form) && nat == 1 && form == 0);
}

static void checkGaia(const RomData& r)
{
	EQ(r.species[387].name, "Turtwig");
	CHECK(types(&r.species[387], GRASS, GRASS));
	EQ(r.species[700].name, "Sylveon");
	CHECK(types(&r.species[700], FAIRY, FAIRY));
	CHECK(types(&r.species[35], FAIRY, FAIRY));		// Clefairy: Fairy since Generation VI
	EQ(r.species[721].name, "Volcanion");
	EQ(r.species[6].formCount, 3);			// Charizard and its two Mega Evolutions
	EQ(r.species[493].formCount, 18);		// Arceus's types
	bool shiny = false;
	for (auto& e : r.species[133].evolutions)
		shiny |= e.into == 700 && e.method == evo::USE_ITEM && e.param < r.items.size() && r.items[e.param].name == "Shiny Stone";
	CHECK(shiny);
	// moves past the 354, with their own categories
	EQ(r.moves.size(), 511);
	EQ(r.moves[356].name, "Inferno");
	EQ(r.moves[356].type, FIRE);
	EQ(r.moves[356].cat, MoveCategory::SPECIAL);
	CHECK(!r.moves[356].description.empty());
	EQ(r.moves[355].cat, MoveCategory::STATUS);		// Roost
	EQ(r.moves[242].cat, MoveCategory::PHYSICAL);	// Crunch: physical since Generation IV
	CHECK(r.abilities.size() > 150);
	// items: Gen IV's ids where they are Gen IV items (Dusk Ball 13), the rest past 1000 (the Mega Stones)
	EQ(r.items[13].name, "Dusk Ball");
	EQ(gba::itemId(r, 89), 13);
	CHECK(gba::itemId(r, 230) >= gba::GEN3_ONLY);				// Venusaurite
	// the first route and gym
	CHECK(meets(r, placeNamed(r, "Celanto Path"), "Bidoof", EncounterKind::GRASS));
	CHECK(meets(r, placeNamed(r, "Celanto Path"), "Zigzagoon", EncounterKind::GRASS));
	CHECK(team(r, "Leader", "Fernando", { { "Clefairy", 11 }, { "Ralts", 11 }, { "Jigglypuff", 13 } }));
	// the running game's species: the game's own index to the national number and form
	uint16_t nat = 0; uint8_t form = 0;
	CHECK(gba::speciesOf(r, 440, nat, form) && nat == 387 && form == 0);	// (Turtwig's slot)
}

// the three Glazed releases
static void checkGlazed(const RomData& r, const pkmn::RomTables& t, bool glazed, bool golden)
{
	uint16_t at = 0;
	if (!golden) CHECK(types(named(r, "Clefairy"), FAIRY, FAIRY));	// (Golden Glazed has Cutiefly in its place)
	if (!golden) CHECK(types(named(r, "Jigglypuff"), NORMAL, FAIRY));
	if (golden) CHECK(types(named(r, "Cutiefly"), BUG, FAIRY));	// (Generation VII)
	EQ(r.moves.size(), 355);
	EQ(r.moves[52].cat, MoveCategory::SPECIAL);		// Ember
	EQ(r.moves[33].cat, MoveCategory::PHYSICAL);	// Tackle
	EQ(r.moves[45].cat, MoveCategory::STATUS);		// Growl
	if (golden) { EQ(r.moves[2].name, "Earth Power"); EQ(r.moves[2].cat, MoveCategory::SPECIAL); }
	// a Mega Evolution: Venusaur's form, named so
	const Species* v = named(r, "Venusaur", &at);
	CHECK(v && v->formCount == 2 && v->formsAt > 386 && v->formsAt < r.species.size() && r.species[v->formsAt].name == "Mega Venusaur");
	CHECK(named(r, "Timburr") || golden);		// (a species past the Pokédex: after it)
	// items: Park Ball for Safari Ball's slot, a donut for a berry's: not Gen IV's Liechi Berry
	EQ(r.items[gba::itemId(r, 5)].name, "Park Ball");
	CHECK(gba::itemId(r, 168) >= gba::GEN3_ONLY);
	EQ(gba::itemId(r, 13), 17);			// Potion
	// the first route and gym
	CHECK(meets(r, placeNamed(r, "Forest Pass"), "Taillow", EncounterKind::GRASS));
	CHECK(team(r, "Leader", "Sparky", { { "Shinx", glazed ? 14 : 13 }, { "Flaaffy", glazed ? 14 : 13 }, { "Jolteon", glazed ? 17 : 15 } }));
	uint16_t nat = 0; uint8_t form = 0;
	CHECK(gba::speciesOf(r, 269, nat, form) && nat == at && form == 1);	// (Mega Venusaur's slot)
	CHECK(!t.mapImages.empty());		// the region map's picture
	// a battler of type 9: the Fairy type here
	pkmn::Snapshot s;
	s.seen = true; s.inBattle = true;
	pkmn::Mon m; m.species = 35; m.level = 5; m.hp = 10; m.maxHp = 10; m.types[0] = m.types[1] = 9;
	s.party.push_back(m); s.lead = m; s.foes.push_back(m);
	auto l = gba::toLive(s, &t, &r, [&](uint16_t i) { return gba::itemId(r, i); },
		[&](uint16_t sp, uint16_t& n, uint8_t& fm) { return gba::speciesOf(r, sp, n, fm); });
	EQ(l->battle.foes[0].types[0], FAIRY);
	EQ(r.species[l->party[0].species].name, golden ? "Cutiefly" : "Clefairy");
}

static void testHack(const std::string& path, const std::string& pngDir)
{
	auto rom = std::make_shared<const RomBytes>(readFile(path));
	auto t0 = std::chrono::steady_clock::now();
	const uint32_t crc = gba::romCrc32(rom->data(), rom->size());
	const double crcMs = msSince(t0);
	const gba::HackInfo* hi = gba::hackByCrc(crc);
	// (a hack the owner plays that the pages must read - 2026-11-04: Pokémon Unbound had only the old views)
	CHECK(hi || path.find("Unbound") == std::string::npos, "%s: not a hack the companion knows", path.c_str());
	if (!hi) return;
	const std::string key = hi->key;
	const bool glazed = key == "glazed", golden = key == "golden-glazed", unoff = key == "glazed-unofficial", gaia = key == "gaia";
	const bool unbound = key == "unbound";
	if (!glazed && !golden && !unoff && !gaia && !unbound)
	{
		fprintf(stderr, "%s: %s is read elsewhere (its engine), skipped\n", path.c_str(), hi->title);
		return;
	}
	t0 = std::chrono::steady_clock::now();
	Game g = gba::detectGame(rom->data(), rom->size(), crc);
	const double detectMs = msSince(t0);
	EQ(g.id, GameId::HACK);
	EQ(g.hack, key);
	EQ(g.title, hi->title);
	EQ(g.gen, Gen::III);
	CHECK(g.modern);
	if (!unbound) EQ(g.dexSize, gaia ? 721 : 386);
	else CHECK(g.dexSize > 721);	// (Unbound: Pokémon up to Generation VIII)
	EQ(gba::detectGame(rom->data(), rom->size()).hack, key);	// (the CRC-32 worked out there)
	t0 = std::chrono::steady_clock::now();
	pkmn::RomTables t = pkmn::findTables(rom->data(), rom->size(), pkmn::detectGame(rom->data(), rom->size()));
	t.rom = rom; t.crc = crc;
	const double tablesMs = msSince(t0);
	EQ(t.has.fairyType, gaia || unbound ? (int)pkmn::FAIRY : (int)pkmn::MYSTERY);
	t0 = std::chrono::steady_clock::now();
	auto r = gba::readRomData(t, g, "");
	const double readMs = msSince(t0);
	CHECK(r != nullptr);
	if (!r) return;
	EQ(r->game.dexSize, g.dexSize);
	// species: by the hack's own national numbers, names in the DS games' case, Fairy, the newer generations
	EQ(r->species[1].name, "Bulbasaur");
	CHECK(types(&r->species[1], GRASS, POISON));
	CHECK(types(named(*r, "Deino"), DARK, DRAGON));		// (Generation V)
	CHECK(r->species[1].dexText.size() > 40);
	EQ(r->species[1].category, "Seed");
	CHECK(r->species[1].learnset.size() > 5 && r->species[1].learnset[0].level == 1);
	CHECK(!r->species[1].tms.empty());
	CHECK(!r->species[1].evolutions.empty() && r->species[1].evolutions[0].into == 2);
	EQ(r->natures.size(), 25);
	if (!r->natures.empty()) EQ(r->natures[0], "Hardy");
	if (unbound) checkUnbound(*r);
	else if (gaia) checkGaia(*r);
	else checkGlazed(*r, t, glazed, golden);
	// sprites: every species and form decodes, normal and shiny
	// (a form past the Pokédex may share its palettes: Glazed's second Pikachu. Minior's Meteor Form is the same shiny: its
	// core differs, which the games show only out of the shell)
	for (size_t d = 1; d < r->species.size(); d++)
	{
		const std::string& name = r->species[d].name;
		if (name.empty()) continue;
		auto x = r->sprite((uint16_t)d);
		const bool drawn = x && !x->frames.empty(), alike = d > (size_t)r->game.dexSize || name == "Minior";
		CHECK(drawn, "%s: %s has no picture", hi->title, name.c_str());
		if (drawn && !alike) CHECK(x->normal != x->shiny, "%s: %s's shiny palette is its normal one", hi->title, name.c_str());
	}
	uint16_t at = 0;
	auto deino = named(*r, "Deino", &at) ? r->sprite(at) : nullptr;
	CHECK(deino != nullptr);
	if (!pngDir.empty())
	{
		std::vector<uint16_t> pics = { 1, 25 };
		for (const char* nm : { "Deino", "Sylveon", "Turtwig", "Mega Venusaur", "Cutiefly", "Timburr" }) if (named(*r, nm, &at)) pics.push_back(at);
		for (uint16_t d : pics)
			if (auto x = r->sprite(d))
			{
				const std::string b = pngDir + "/" + key + "-" + std::to_string(d);
				savePng(*x, false, b + ".png"); savePng(*x, true, b + "-shiny.png");
			}
		if (!t.mapImages.empty())
		{
			auto& im = t.mapImages[0];
			stbi_write_png((pngDir + "/" + key + "-map.png").c_str(), im.w, im.h, 4, im.rgba.data(), im.w * 4);
		}
	}
	fprintf(stderr, "%s: CRC-32 %.1f ms, detect %.1f ms, pkmn tables %.0f ms, RomData %.0f ms; %zu species (%d in its Pokédex), "
		"%zu moves, %zu trainers, %zu zones, %zu items\n", hi->title, crcMs, detectMs, tablesMs, readMs, r->species.size() - 1, r->game.dexSize,
		r->moves.size() - 1, r->trainers.size(), r->zones.size(), r->items.size());
}

// every game the companion supports (the five, the hacks gba/hacks.h lists) is read by the pages; another release of a
// listed hack isn't supported (the panel says so, nothing more: 2026-11-06, the owner)
static void testPagesRead(const std::string& path)
{
	pkmn::Companion c;
	if (!c.open(path)) return;
	std::shared_ptr<const pkmn::RomTables> t;
	for (int i = 0; i < 600 && !(t = c.tables()); i++) std::this_thread::sleep_for(std::chrono::milliseconds(50));
	CHECK(t && t->rom);
	if (!t || !t->rom) return;
	Game g;
	bool unsupported = true;
	auto r = gba::readGame(*t, &g, &unsupported);
	CHECK(g.id != GameId::NONE);
	CHECK(!unsupported);
	CHECK(!g.title.empty());
	CHECK(r, "%s: the companion opens it (%s), the pages don't read it", path.c_str(), c.game()->name);
	if (!r) return;
	CHECK(r->species.size() > 386);
	if (g.id == GameId::HACK)
	{
		// (another release of it - a CRC-32 not in the list: not supported)
		pkmn::RomTables other = *t;
		other.crc ^= 1;
		Game none;
		bool no = false;
		CHECK(gba::readGame(other, &none, &no) == nullptr);
		CHECK(no);
		EQ(none.id, GameId::NONE);
	}
	fprintf(stderr, "%s: the pages read it as %s (%s, %zu species)\n", path.c_str(), g.title.c_str(), g.hack.c_str(), r->species.size());
	// the caves and the sea floor (the Dusk and the Dive Ball's), and not the routes
	{
		int cave = 0, route = 0;
		for (auto& z : r->zones)
		{
			const Location& l = z.second;
			if (l.encounters.empty()) continue;
			cave += l.ground == Ground::CAVE;
			// (Unbound's routes have sea floors)
			route += !l.name.compare(0, 6, "Route ") && l.ground == Ground::CAVE;
		}
		CHECK(cave >= 5, "%s: %d caves with wild Pokémon", g.title.c_str(), cave);
		CHECK(route * 10 <= cave, "%s: %d routes read as caves", g.title.c_str(), route);
	}
	// its guide (the repository's, BANANA_GBA_GUIDE): every place a zone of this ROM, every milestone's foe a trainer
	// in it (the save's trainer flags tick a milestone off by them)
	if (!getenv("BANANA_GBA_GUIDE")) return;
	GuideData gd;
	const GuideResolver res = guideResolver(*r);
	std::string why;
	const bool guided = loadGuide(r->game, gd, &why, &res);
	CHECK(guided, "%s: every supported game has a guide: %s", g.title.c_str(), why.c_str());
	if (!guided) return;
	int foes = 0, found = 0;
	std::string missing;
	for (auto& m : gd.milestones)
	{
		if (m.foeName.empty()) continue;
		foes++;
		if (!m.trainerIds.empty()) found++;
		else missing += " " + m.id;
	}
	fprintf(stderr, "%s guide: %zu milestones, %d foes found in the ROM of %d,%s %zu steps, %zu secrets, %zu notes, %zu unresolved places%s\n",
		g.title.c_str(), gd.milestones.size(), found, foes, missing.empty() ? "" : (" not:" + missing + ",").c_str(), gd.steps.size(), gd.secrets.size(),
		gd.notes.size(), gd.unresolved.size(), why.empty() ? "" : (" (" + why + ")").c_str());
	EQ(found, foes);
	// the numbers a hack's guide has by hand (all it has without the ROM's names): its first foe is the first of them
	// (Lazarus's and Seaglass's were one too low)
	GuideData byHand;
	if (!g.hack.empty() && loadGuide(r->game, byHand))
		for (auto& m : byHand.milestones)
		{
			if (m.trainerIds.empty()) continue;
			const auto tr = r->trainers.find(m.trainerIds[0]);
			CHECK(tr != r->trainers.end() && tr->second.name == m.foeName && tr->second.cls == m.foeClass, "%s: trainer %d isn't %s %s",
				m.id.c_str(), m.trainerIds[0], m.foeClass.c_str(), m.foeName.c_str());
		}
	CHECK(gd.unresolved.empty());
}

int main(int argc, char** argv)
{
	testHeaders();
	const std::string roms = folderOf(argc, argv, 1, "GBA_ROMS"), pngDir = argc > 2 ? argv[2] : "", hacks = folderOf(argc, argv, 3, "GBA_HACKS");
	const auto games = gamesIn(roms, ".gba"), hackGames = gamesIn(hacks, ".gba", 1);
	if (games.empty()) fprintf(stderr, "no ROMs (the first argument or GBA_ROMS: a folder of .gba files): header checks only\n");
	for (auto& f : games) { testRom(f, pngDir); testPagesRead(f); }
	if (hackGames.empty()) fprintf(stderr, "no ROM hacks (the third argument or GBA_HACKS, each in it or one folder down): skipped\n");
	for (auto& f : hackGames) { testHack(f, pngDir); testPagesRead(f); }
	return report("gba-rom-test");
}
