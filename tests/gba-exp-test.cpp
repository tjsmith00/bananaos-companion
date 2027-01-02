// The pokeemerald-expansion ROM hacks (src/gba/expansion.cpp) on the player's own ROMs: what each build's tables and
// RAM addresses turned out to be, facts every one must show, the times, and a few sprites as PNGs for a look. A ROM
// that isn't there is skipped (the smol decoder's own check runs always).
//   gba-exp-test [hacks-dir [png-dir]]   (or GBA_HACKS)
//   DUMP=1 prints every layout field and check.
#include "gba/expansion.h"
#include "gba/gen3live.h"
#include "gba/gen3rom.h"
#include "gba/hacks.h"
#include "nds/rom.h"
#include "pictures.h"
#include "test.h"
#include <cstring>
#include <sys/mman.h>
#include <unistd.h>

using namespace banana;
using namespace banana::nds;

// what one hack must show
struct Expect
{
	const char* dir; const char* file; const char* key;
	int major, minor;
	const char* fairyName; int fairyIndex;		// a Fairy species by its RomData index
	uint32_t party, partyCount, battleFlags, battleMons, gMain, sb1, sb2;	// the RAM found (by hand from the code, 2026-11-03)
	int monSize, battlerSize;
	const char* firstLeader;					// the first gym leader's name in the trainer table
	int leaderId;								// its number, by the ROM's battle scripts (the Johto hacks': their Violet Gym's Abe, and the table)
	bool pikachuEvolves;
	uint32_t opponent;							// (0: not looked up by hand)
	uint32_t turn, clock, dayCare, roamer, roamerAt; int night;		// (the same; the roaming Pokémon: 0 none of the engine's own)
	uint32_t safariBalls, battleStruct; int safariFlee;				// (the same, 2027-01-02)
	const char* also;							// another name its file goes by
};
static const Expect HACKS[] = {
	{ "heart&soul (v2.0.6)", "heart&soul (v2.0.6).gba", "heart-and-soul", 1, 15, "Clefairy", 35,
	  0x02034764, 0x020342a4, 0x020000ac, 0x02000420, 0x03005bd8, 0x030041d8, 0x030041d4, 100, 0x88, "Falkner", 402, true, 0x02000852,
	  0x03002f95, 0x03006090, 0x3750, 0, 0, 19, 0x02038160, 0x020000b4, 0x105, "Pokémon Heart and Soul (v2.0.6).gba" },
	{ "lazarus-v2", "lazarus-v2.gba", "lazarus", 1, 9, "", 0,
	  0x0201b960, 0x0201b95d, 0x020002c0, 0x02000360, 0x030014b8, 0x03003664, 0x03003668, 100, 0x60, "Polymnia", 8, true, 0x020008d6,
	  0x0300229d, 0x030039a8, 0x30ac, 0x3258, 0x0201cf88, 20, 0x0201cfac, 0x0200082c, 0x5c, "" },
	{ "seaglass v3.0", "seaglass v3.0.gba", "seaglass", 1, 9, "", 0,
	  0x02019c20, 0x02019c1d, 0x020002c0, 0x02000360, 0x030014b4, 0x030051b8, 0x030051bc, 100, 0x60, "Roxanne", 265, true, 0x020008ce,
	  0x03002299, 0x030054b4, 0x2700, 0x28ac, 0x0201b218, 20, 0x0201b23c, 0x02000824, 0x5c, "" },
	{ "Soulgold (v1.1.4)", "Soulgold (v1.1.4).gba", "soulgold", 1, 15, "Clefairy", 35,
	  0x0203901c, 0x02038dd5, 0x02001ab4, 0x02001ecc, 0x030055c0, 0x030040c4, 0x030040c0, 96, 0x98, "Falkner", 19, true, 0,
	  0, 0, 0, 0, 0, 20, 0, 0, 0, "" },
	{ "Soulgold (v1.2.1)", "Soulgold (v1.2.1).gba", "soulgold", 1, 15, "Clefairy", 35,
	  0x02038e68, 0x02038c1d, 0x02001ab4, 0x02001ecc, 0x030055c0, 0x030040c4, 0x030040c0, 96, 0x98, "Falkner", 19, true, 0,
	  0, 0, 0, 0, 0, 20, 0x02039348, 0x02001abc, 0x135, "" },
};

// every layout field (DUMP=1)
static void dump(const gba::ExpansionLayout& L)
{
	fprintf(stderr, "  %d.%d.%d moves %d species %d abilities %d items %d\n", L.major, L.minor, L.patch, L.numMoves, L.numSpecies, L.numAbilities, L.numItems);
	fprintf(stderr, "  species %lx stride %x name %x cat %x nat %x h %x desc %x front %x pal %x shiny %x learn %x teach %x egg %x evo %x (%d) slots %d\n",
		L.species, L.spStride, L.spName, L.spCategory, L.spNatDex, L.spHeight, L.spDesc, L.spFront, L.spPal, L.spShiny, L.spLearn, L.spTeach, L.spEgg, L.spEvo, L.evoStride, L.abilitySlots);
	fprintf(stderr, "  moves %lx stride %x | items %lx stride %x namePtr %d pocket byte %x >>%d | abilities %lx stride %x\n",
		L.moves, L.mvStride, L.items, L.itStride, (int)L.itNamePtr, L.itPocketByte, L.itPocketShift, L.abilities, L.abStride);
	fprintf(stderr, "  trainers %lx stride %x n %d mon %x | classes %lx n %d | wild %lx stride %d times %d kinds %d\n",
		L.trainers, L.trStride, L.numTrainers, L.tmonStride, L.classes, L.numClasses, L.wild, L.wildStride, L.wildTimes, L.wildKinds);
	fprintf(stderr, "  save: flags %x dex %x/%u pc %x bag %d %d %d %d %d clear %x badge %x\n", L.flagsOffset, L.dexSeenOffset, L.dexCount,
		L.pcItemsOffset, L.bagCount[0], L.bagCount[1], L.bagCount[2], L.bagCount[3], L.bagCount[4], L.gameClearFlag, L.badgeFlag);
	fprintf(stderr, "  ram: party %x count %x enemy %x size %d | battle mons %x size %x | flags %x | main %x | sb1 %x sb2 %x pos %d\n",
		L.party, L.partyCount, L.enemyParty, L.monSize, L.battleMons, L.battlerSize, L.battleFlags, L.gMain, L.sb1, L.sb2, L.sb1Pos);
}

// SoulGold 1.1.4's 0x98-byte battlers as read from its RAM (0x2001ecc) in Crystal's first battle on the RG DS Plus
// 2026-11-04: the nickname 2 bytes on, the OT name/experience/personality/status 4 bytes on. Chespin Lv 5 135 exp
// and Marill Lv 4 51 exp, neither with a status (a misread showed "ë Chespin" and Sleep on both)
static void checkSoulGoldBattlers(const pkmn::MonLayout& form)
{
	pkmn::Mon m;
	static const uint8_t sg[2][0x58] = {
		{ 0x8a,0x02,0x0c,0x00,0x0c,0x00,0x09,0x00,0x0b,0x00,0x09,0x00,0x21,0x00,0x2d,0x00, 0x00,0x00,0x00,0x00,0x46,0x63,0xc6,0x01,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,
		  0x41,0x00,0x0d,0x0d,0x0a,0x23,0x28,0x00,0x00,0x0e,0x14,0x00,0x05,0x32,0x14,0x00, 0x00,0x00,0x1d,0x00,0xbd,0xdc,0xd9,0xe7,0xe4,0xdd,0xe2,0xff,0x3f,0x00,0x00,0x00,
		  0x02,0x00,0xbb,0xd5,0xff,0xff,0xff,0xff,0xff,0xff,0x24,0x08,0x87,0x00,0x00,0x00, 0x6c,0x84,0x6d,0x5d,0x00,0x00,0x00,0x00 },
		{ 0xb7,0x00,0x06,0x00,0x09,0x00,0x08,0x00,0x06,0x00,0x09,0x00,0x01,0x00,0x27,0x00, 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x06,0x06,0x06,0x06,0x06,0x06,0x06,0x06,
		  0x2f,0x00,0x0c,0x13,0x0a,0x23,0x1e,0x00,0x00,0x0e,0x13,0x00,0x04,0x00,0x13,0x00, 0x00,0x00,0x7a,0x00,0xc7,0xd5,0xe6,0xdd,0xe0,0xe0,0xff,0x00,0x3f,0x00,0x00,0x00,
		  0x02,0x00,0xbb,0xd5,0xff,0xff,0xff,0xff,0xff,0xff,0x24,0x08,0x33,0x00,0x00,0x00, 0xbc,0xc7,0xec,0xf2,0x00,0x00,0x00,0x00 } };
	const char* names[2] = { "Chespin", "Marill" };
	const int lvs[2] = { 5, 4 }, exps[2] = { 135, 51 }, hps[2] = { 20, 19 };
	for (int k = 0; k < 2; k++)
	{
		std::vector<uint8_t> c(0x98, 0);
		memcpy(c.data(), sg[k], sizeof sg[k]);
		CHECK(pkmn::decodeBattler(c.data(), m, 2000, form.battler));
		EQ(m.level, lvs[k]); EQ(m.hp, hps[k]); EQ(m.exp, exps[k]); EQ(m.status, 0); EQ(m.nick, names[k]); EQ(m.ppBonuses, 0);
	}
}

// a party Pokémon as this build keeps it (made here from the layouts in expansion.cpp's notes), and a battler
static void checkMon(const Expect& x, const pkmn::MonLayout& form)
{
	std::vector<uint8_t> p((size_t)x.monSize, 0);
	const uint32_t pid = 0x12345679u, ot = 0xabcd1234u;		// (pid % 24 = 17: an order other than the first)
	const uint32_t ivs = 31 | 30u << 5 | 1u << 25;
	put32(&p[0], pid); put32(&p[4], ot);
	const uint8_t nick[5] = { 0xbb, 0xbc, 0xbd, 0xbe, 0xff };	// "ABCD"
	memcpy(p.data() + 8, nick, 5);
	const int species = 1300, item = 600, lv = 37;
	const uint16_t moves[4] = { 33, 45, 585, 802 };
	if (x.monSize == 100)
	{
		uint8_t part[4][12] = {};
		put16(&p[0x50], 0); p[0x54] = lv; put16(&p[0x56], 77); put16(&p[0x58], 99);
		put16(part[0], species); put16(part[0] + 2, item); put32(part[0] + 4, 10000); part[0][9] = 200;	// (experience, friendship)
		for (int i = 0; i < 4; i++) { put16(part[1] + 2 * i, moves[i]); part[1][8 + i] = (uint8_t)(10 + i); }
		part[2][0] = 252;
		put32(part[3] + 4, ivs);
		part[3][11] = 0x40;		// (ability number 2: bits 29-30 of the third word)
		int order[4] = { 0, 1, 2, 3 };
		for (uint32_t k = pid % 24; k > 0; k--) std::next_permutation(order, order + 4);
		uint16_t sum = 0;
		for (int pos = 0; pos < 4; pos++)
			for (int i = 0; i < 12; i += 4)
			{
				const uint8_t* d = part[order[pos]] + i;
				const uint32_t v = d[0] | d[1] << 8 | d[2] << 16 | (uint32_t)d[3] << 24;
				sum = (uint16_t)(sum + v + (v >> 16));
				put32(&p[0x20 + 12 * pos + i], v ^ pid ^ ot);
			}
		put16(&p[0x1c], sum);
	}
	else
	{
		put16(&p[0x20], species); put16(&p[0x22], item); put32(&p[0x24], 10000); p[0x2b] = 200;
		for (int i = 0; i < 4; i++) { put16(&p[0x2c + 2 * i], moves[i]); p[0x34 + i] = (uint8_t)(10 + i); }
		p[0x38] = 252; put32(&p[0x48], ivs); p[0x33] |= 2 << 4;
		p[0x50] = lv; put16(&p[0x52], 77); put16(&p[0x54], 99);
	}
	pkmn::Mon m;
	CHECK(pkmn::decodeParty(p.data(), m, form));
	EQ(m.species, species); EQ(m.item, item); EQ(m.level, lv); EQ(m.hp, 77); EQ(m.maxHp, 99);
	EQ(m.moves[2], 585); EQ(m.moves[3], 802); EQ(m.pp[3], 13); EQ(m.exp, 10000); EQ(m.friendship, 200);
	EQ(m.ivs[0], 31); EQ(m.ivs[1], 30); EQ(m.ivs[5], 1); EQ(m.evs[0], 252); EQ(m.abilitySlot, 2); CHECK(!m.egg);
	EQ(m.nick, "ABCD");
	// the same one in the Day Care: no level there, and what follows it in the save isn't read as one
	std::vector<uint8_t> boxed(p.begin(), p.end() - 20);
	boxed.resize(p.size(), 0xff);
	CHECK(pkmn::decodeBoxed(boxed.data(), m, form));
	EQ(m.species, species); EQ(m.exp, 10000); EQ(m.level, 0);
	std::fill(boxed.begin(), boxed.end(), 0);
	CHECK(!pkmn::decodeBoxed(boxed.data(), m, form));
	if (x.monSize == 100) { p[0x30] ^= 1; CHECK(!pkmn::decodeParty(p.data(), m, form)); }	// (a bad checksum: not taken)
	std::vector<uint8_t> bt((size_t)x.battlerSize, 0);
	put16(&bt[0], species);
	bt[0x0c] = 33; bt[0x22] = 19; bt[0x23] = 14; bt[0x25] = 35; bt[0x2a] = 50; bt[0x2c] = lv; bt[0x2e] = 60;
	CHECK(pkmn::decodeBattler(bt.data(), m, 2000, form.battler));
	EQ(m.types[0], pkmn::FAIRY); EQ(m.types[1], pkmn::ELECTRIC); EQ(m.hp, 50); EQ(m.maxHp, 60); EQ(m.level, lv);
	// the fields after the item where the build keeps them (vanilla 1.9/1.15 layout): the experience, personality,
	// status and nickname
	{
		std::vector<uint8_t> c = bt;
		const uint8_t nick[] = { 0xbd, 0xdc, 0xd9, 0xe7, 0xe4, 0xdd, 0xe2, 0xff };	// "Chespin"
		memcpy(c.data() + 0x32, nick, sizeof nick);
		for (int i = 0; i < 8; i++) c[0x40 + i] = i ? 0xff : 0xbb;		// (the OT name "A")
		c[0x2c] = 5; put32(&c[0x48], 135); put32(&c[0x4c], 0x5e880f10u); put32(&c[0x50], 0);
		CHECK(pkmn::decodeBattler(c.data(), m, 2000, form.battler));
		EQ(m.exp, 135); EQ(m.pid, 0x5e880f10u); EQ(m.status, 0); EQ(m.nick, "Chespin");
	}
	if (x.battlerSize == 0x98) checkSoulGoldBattlers(form);
}

// pkmn::Companion on the file: nothing asked for until the thread has made the build's profile, then this build's addresses
// (the party at the one found, the battle flags at gMain + 0x439)
static void checkCompanion(const std::string& path, const Expect& x)
{
	pkmn::Companion c;
	c.wantExt(true);	// (the save's data asked for too, as the pages do)
	CHECK(c.open(path));
	std::string req;
	for (int i = 0; i < 400 && req.empty(); i++) { req = c.requests(1e9 + i * 300.0); if (req.empty()) usleep(20000); }
	char want[64];
	snprintf(want, sizeof want, "READ_CORE_MEMORY %x %d\n", x.party, 6 * x.monSize);
	CHECK(req.find(want) != std::string::npos, "%s asked: %s", want, req.c_str());
	snprintf(want, sizeof want, "READ_CORE_MEMORY %x 1\n", x.gMain + 0x439);
	CHECK(req.find(want) != std::string::npos, "%s asked: %s", want, req.c_str());
	CHECK(c.game() && c.game()->party == x.party);
	// (the badges and the game clear flag within the flags read: Heart & Soul's badges are at 0x880, SoulGold's at 0x993)
	CHECK(c.game() && c.game()->save.flagBytes * 8 > c.game()->save.badge0 + 7 && c.game()->save.flagBytes * 8 > c.game()->save.clear && c.game()->save.trainers >= 864);
	// (both save block pointers in one read from the lower: Heart & Soul keeps SaveBlock2's before SaveBlock1's)
	const uint32_t lo = std::min(x.sb1, x.sb2), d = x.sb1 > x.sb2 ? x.sb1 - x.sb2 : x.sb2 - x.sb1;
	if (d <= 0x40)
	{
		snprintf(want, sizeof want, "READ_CORE_MEMORY %x %u\n", lo, d + 4);
		CHECK(req.find(want) != std::string::npos, "asked: %s", req.c_str());
	}
}

static void checkSpecies(const RomData& r, const Expect& x)
{
	// species: Pikachu is Electric in every one of them (its RomData index is the game's own Pokédex number: 25, but
	// Seaglass's regional dex); its evolution (Lazarus: none - the hack's own)
	CHECK(r.species.size() > 400);
	size_t pika = 0;
	for (size_t i = 1; i < r.species.size() && !pika; i++) if (r.species[i].name == "Pikachu") pika = i;
	CHECK(pika != 0);
	if (pika)
	{
		EQ(r.species[pika].types[0], ELECTRIC);
		CHECK(!r.species[pika].learnset.empty());
		CHECK(x.pikachuEvolves == !r.species[pika].evolutions.empty());
		if (!r.species[pika].evolutions.empty()) EQ(r.species[pika].evolutions[0].method, evo::USE_ITEM);
		CHECK(!r.species[pika].dexText.empty());
		CHECK(r.species[pika].height > 0);
		fprintf(stderr, "  Pikachu: %s / %s, %d/%d/%d, ability %s, %zu level moves, %zu TMs, evolves: %s; \"%.50s\"\n", r.species[pika].category.c_str(),
			std::to_string((int)r.species[pika].types[0]).c_str(), r.species[pika].base[0], r.species[pika].base[1], r.species[pika].base[5],
			r.species[pika].abilities[0] < r.abilities.size() ? r.abilities[r.species[pika].abilities[0]].c_str() : "?", r.species[pika].learnset.size(),
			r.species[pika].tms.size(), r.species[pika].evolutions.empty() ? "-" : r.species[pika].evolutions[0].how.c_str(), r.species[pika].dexText.c_str());
	}
	// a Fairy
	int fairies = 0;
	for (auto& s : r.species) fairies += s.types[0] == FAIRY || s.types[1] == FAIRY;
	CHECK(fairies > 5);
	if (*x.fairyName && (size_t)x.fairyIndex < r.species.size())
	{
		EQ(r.species[(size_t)x.fairyIndex].name, x.fairyName);
		EQ(r.species[(size_t)x.fairyIndex].types[0], FAIRY);
	}
}

static void checkMovesAndItems(const RomData& r)
{
	// moves and their own categories (the split): Pound physical, Ember special, Growl status, Moonblast Fairy
	if (r.moves.size() > 585)
	{
		EQ(r.moves[1].name, "Pound"); EQ(r.moves[1].cat, MoveCategory::PHYSICAL); EQ(r.moves[1].power, 40);
		EQ(r.moves[52].name, "Ember"); EQ(r.moves[52].cat, MoveCategory::SPECIAL); EQ(r.moves[52].type, FIRE);
		EQ(r.moves[45].name, "Growl"); EQ(r.moves[45].cat, MoveCategory::STATUS);
		EQ(r.moves[98].name, "Quick Attack"); EQ((int8_t)r.moves[98].priority, 1);
		EQ(r.moves[585].type, FAIRY); EQ(r.moves[585].cat, MoveCategory::SPECIAL);
		EQ(r.moves[7].name, "Fire Punch"); EQ(r.moves[7].cat, MoveCategory::PHYSICAL);	// (Gen III: special by type)
		CHECK(!r.moves[1].description.empty());
	}
	// items in Gen IV's numbering where the names match
	CHECK(r.items.size() > 50 && r.items[4].name == "Poké Ball");
	CHECK(r.items.size() > 17 && r.items[17].name == "Potion");
	CHECK(r.items.size() > 328 && r.items[328].name.compare(0, 4, "TM01") == 0);
	CHECK(r.items.size() > 270 && r.items[270].name == "Life Orb");
	if (r.items.size() > 4) EQ(r.items[4].pocket, POCKET_BALLS);
	if (r.items.size() > 328) EQ(r.items[328].pocket, POCKET_TMS);
	CHECK(r.tmMoves[0] != 0);
	// abilities
	CHECK(r.abilities.size() > 250);
	if (r.abilities.size() > 2) { EQ(r.abilities[1], "Stench"); CHECK(!r.abilityText[1].empty()); }
	EQ(r.natures.size(), 25);
}

// places and the first wild zone with grass encounters
static void checkPlaces(const RomData& r)
{
	int named = 0, withWild = 0;
	const Location* first = nullptr;
	for (auto& z : r.zones) { named += !z.second.name.empty(); if (!z.second.encounters.empty()) { withWild++; if (!first) first = &z.second; } }
	CHECK(named > 20); CHECK(withWild > 10);
	if (first)
	{
		fprintf(stderr, "  first wild zone %04x \"%s\":", first->id, first->name.c_str());
		for (auto& e : first->encounters) if (e.species < r.species.size()) fprintf(stderr, " %s %d-%d %d%%", r.species[e.species].name.c_str(), e.minLevel, e.maxLevel, e.percent);
		fprintf(stderr, "\n");
		for (auto& e : first->encounters) CHECK(e.species && e.species < r.species.size() && !r.species[e.species].name.empty() && e.minLevel >= 1 && e.maxLevel <= 100);
	}
}

// the Map page: the game's picture (Lazarus, Seaglass kept Emerald's format) or the squares of its places, a map a region
// (the Johto builds: Johto, then Kanto), and the starting town's place on its map
static void checkMap(const RomData& r, const std::string& k)
{
	const bool johto = k != "lazarus" && k != "seaglass";
	const char* home = k == "lazarus" ? "Acrisia City" : k == "seaglass" ? "Littleroot Town" : "New Bark Town";
	CHECK(!r.regionMaps.empty());
	if (!r.regionMaps.empty())
	{
		const RegionMap& m0 = r.regionMaps[0];
		for (auto& m : r.regionMaps) CHECK(m.rgba.size() == (size_t)m.w * m.h, "%s: no picture", m.name.c_str());
		if (johto) EQ(m0.name, "Johto");
		if (k == "heart-and-soul") { EQ(r.regionMaps.size(), 2); if (r.regionMaps.size() > 1) EQ(r.regionMaps[1].name, "Kanto"); }
		// (a town over the tower in it: Ecruteak City's cell names the city, not the Burned Tower)
		if (johto)
		{
			int city = -1;
			for (size_t i = 0; i < r.locationNames.size(); i++) if (r.locationNames[i] == "Ecruteak City") city = (int)i;
			bool named = false;
			for (uint16_t c : m0.cells) named = named || c == city;
			CHECK(named);
		}
		for (auto& m : r.regionMaps) { CHECK(m.w > 0 && m.h > 0); EQ(m.cells.size(), m.gridW * m.gridH); }
	}
	const Location* town = nullptr;
	int onMap = 0;
	for (auto& z : r.zones) { onMap += z.second.spot.map >= 0; if (!town && z.second.name == home && z.second.spot.map >= 0) town = &z.second; }
	CHECK(town != nullptr);
	CHECK(onMap > 150);
	if (town && (size_t)town->spot.map < r.regionMaps.size())
	{
		const RegionMap& m = r.regionMaps[(size_t)town->spot.map];
		const MapSpot& s = town->spot;
		EQ(s.map, 0);
		CHECK(s.w >= 8 && s.h >= 8 && s.x >= 0 && s.y >= 0 && s.x + s.w <= m.w && s.y + s.h <= m.h);
		CHECK(s.tilesW > 0 && s.tilesH > 0);
		// (the cell under the spot names the town: a tap there says its name)
		const int cx = (int)((s.x - m.cellX) / m.cell), cy = (int)((s.y - m.cellY) / m.cell);
		CHECK(cx >= 0 && cy >= 0 && cx < m.gridW && cy < m.gridH);
		if (cx >= 0 && cy >= 0 && cx < m.gridW && cy < m.gridH)
		{
			const uint16_t id = m.cells[(size_t)cy * m.gridW + cx];
			CHECK(id < r.locationNames.size() && r.locationNames[id] == home);
		}
		fprintf(stderr, "  map: %zu region map(s), %s on \"%s\" at %.0f,%.0f (%dx%d tiles); %d zones on a map\n", r.regionMaps.size(), home,
			m.name.c_str(), s.x, s.y, s.tilesW, s.tilesH, onMap);
	}
}

// trainers: the first gym leader
static void checkLeader(const RomData& r, const char* name, int id)
{
	// (by its number: the flag the save has for a beaten trainer is counted from it. Seaglass's were one too low)
	const auto it = r.trainers.find((uint16_t)id);
	const Trainer* leader = it == r.trainers.end() ? nullptr : &it->second;
	CHECK(leader != nullptr);
	if (leader)
	{
		fprintf(stderr, "  %s %s (#%d):", leader->cls.c_str(), leader->name.c_str(), leader->id);
		for (auto& m : leader->team) fprintf(stderr, " %s L%d [%s]", m.species < r.species.size() ? r.species[m.species].name.c_str() : "?", m.level,
			m.moves[0] < r.moves.size() ? r.moves[m.moves[0]].name.c_str() : "?");
		fprintf(stderr, "\n");
		CHECK(leader->name == name);
		CHECK(!leader->team.empty());
		// (every one a species with a name, its level 2-100; one without allowed: a record the hack left empty)
		int unnamed = 0;
		for (auto& m : leader->team)
		{
			CHECK(m.species < r.species.size() && m.level >= 2 && m.level <= 100);
			unnamed += !m.species || (m.species < r.species.size() && r.species[m.species].name.empty());
		}
		CHECK(unnamed <= 1);
	}
}

static void checkSprites(const RomData& r, const std::string& key, const std::string& pngDir)
{
	const auto t0 = std::chrono::steady_clock::now();
	int pics = 0, tried = 0;
	for (size_t s = 1; s < r.species.size() && s < 1100; s++)
	{
		if (r.species[s].name.empty()) continue;
		tried++;
		auto sp = r.sprite((uint16_t)s);
		if (sp && sp->w == 64 && !sp->frames.empty()) pics++;
	}
	fprintf(stderr, "  sprites: %d of %d decoded in %.0f ms\n", pics, tried, msSince(t0));
	CHECK(pics * 10 >= tried * 9);
	if (pngDir.empty()) return;
	for (size_t s : { 1, 4, 25, 35, 150, 152, 252, 387 })
	{
		auto sp = s < r.species.size() ? r.sprite((uint16_t)s) : nullptr;
		if (!sp) continue;
		const std::string base = pngDir + "/" + key + "-" + std::to_string(s);
		savePng(*sp, false, base + ".png"); savePng(*sp, true, base + "-shiny.png");
	}
}

// every trainer fought with the party the ROM gives them: told by it (a form in it too)
static void checkFights(const std::vector<uint8_t>& b, const gba::ExpansionLayout& L, const pkmn::RomTables& t, const RomData& r)
{
	int fights = 0, told = 0;
	for (auto& tr : r.trainers)
	{
		const size_t a = (size_t)L.trainers + (size_t)L.trStride * tr.first;
		if (tr.second.team.empty()) continue;
		const size_t p = (b[a + L.trParty] | b[a + L.trParty + 1] << 8 | b[a + L.trParty + 2] << 16);
		pkmn::Snapshot s;
		s.seen = s.inBattle = s.trainerBattle = true;
		s.opponent = tr.first;
		s.lead.species = 1; s.lead.hp = 1;
		s.party.push_back(s.lead);
		const size_t from = p + ((size_t)(b[a + L.trParty + 3] & 1) << 24);
		for (size_t k = 0; k < tr.second.team.size(); k++)
		{
			const uint8_t* e = &b[from + L.tmonStride * k + L.tmonSpecies];
			pkmn::Mon m;
			m.species = (uint16_t)(e[0] | e[1] << 8); m.hp = 1;
			s.foeParty.push_back(m);
		}
		s.foes.push_back(s.foeParty[0]);	// (none out yet: no battle)
		fights++;
		told += gba::toLive(s, &t, &r, gba::expansionItemMap(&r))->battle.trainerId == tr.first;
	}
	fprintf(stderr, "  trainers told by their party: %d of %d\n", told, fights);
	CHECK(fights > 300 && told == fights);
}

static void testHack(const std::string& dir, const Expect& x, const std::string& pngDir)
{
	// (in the folder or one down, by either name)
	std::string path = dir + "/" + x.dir + "/" + x.file;
	for (auto& f : gamesIn(dir, ".gba", 1))
	{
		const std::string name = f.substr(f.rfind('/') + 1);
		if (name == x.file || name == x.also) { path = f; break; }
	}
	const std::vector<uint8_t> b = readFile(path);
	if (b.empty()) { fprintf(stderr, "skip %s (not found)\n", path.c_str()); return; }
	fprintf(stderr, "== %s\n", x.key);
	auto t0 = std::chrono::steady_clock::now();
	gba::ExpansionLayout L;
	const bool ok = gba::findExpansion(b.data(), b.size(), L);
	const double tFind = msSince(t0);
	CHECK(ok, "%s", L.why.c_str());
	if (!ok) return;
	EQ(L.major, x.major); EQ(L.minor, x.minor);
	if (getenv("DUMP")) dump(L);
	for (auto& c : L.checks) fprintf(stderr, "  check: %s\n", c.c_str());
	fprintf(stderr, "  times: %s\n", L.times.c_str());
	// the RAM: as found by hand from the code (dis.py on each ROM: HealPlayerParty, Cmd_end, the 0x439 reads...)
	EQ(L.party, x.party); EQ(L.partyCount, x.partyCount); EQ(L.enemyParty, x.party + 6u * (uint32_t)x.monSize);
	EQ(L.monSize, x.monSize); EQ(L.battleFlags, x.battleFlags); EQ(L.battleMons, x.battleMons); EQ(L.battlerSize, x.battlerSize);
	EQ(L.gMain, x.gMain); EQ(L.sb1, x.sb1); EQ(L.sb2, x.sb2);
	if (x.opponent) EQ(L.opponent, x.opponent); else CHECK(L.opponent != 0);
	if (x.turn) { EQ(L.turn, x.turn); EQ(L.clock, x.clock); EQ(L.dayCare, x.dayCare); }
	else CHECK(L.turn && L.clock && L.dayCare);
	EQ(L.roamer, x.roamer); EQ(L.roamerAt, x.roamerAt);
	if (x.safariBalls) { EQ(L.safariBalls, x.safariBalls); EQ(L.battleStruct, x.battleStruct); EQ(L.safariFlee, x.safariFlee); }
	else CHECK(L.safariBalls && L.battleStruct && L.safariFlee);
	EQ(L.morningFrom, 6); EQ(L.dayFrom, 10); EQ(L.nightFrom, x.night);

	// the companion's side
	t0 = std::chrono::steady_clock::now();
	std::shared_ptr<const pkmn::GameProfile> prof;
	pkmn::RomTables t;
	CHECK(gba::expansionProfile(b.data(), b.size(), prof, t));
	const double tProfile = msSince(t0);
	if (!prof) return;
	EQ(prof->party, x.party); EQ(prof->mon.size, x.monSize); EQ(prof->mon.battler.size, x.battlerSize);
	CHECK((bool)prof->mon.decode);
	checkMon(x, prof->mon);
	// the profile's save layout: the bag after the PC's items, the Pokédex in SaveBlock1
	EQ(prof->save.pocket[0], L.pcItemsOffset + 4u * L.pcItemsCount);
	EQ(prof->save.dexSb1, L.dexSeenOffset);
	EQ(prof->mainFlags, x.gMain + 0x439); EQ(prof->opponent, L.opponent);
	t.rom = std::make_shared<const RomBytes>(b);

	checkCompanion(path, x);

	// the pages' RomData
	t0 = std::chrono::steady_clock::now();
	nds::Game g;
	g.id = GameId::HACK; g.gen = Gen::III; g.code = "BPEE"; g.hack = x.key; g.title = x.key; g.modern = true;
	auto rd = gba::readExpansionRomData(t, g);
	const double tRom = msSince(t0);
	CHECK(rd != nullptr);
	if (!rd) return;
	const RomData& r = *rd;
	fprintf(stderr, "  read: layout %.0f ms, profile+tables %.0f ms, RomData %.0f ms; %zu species (dex %d), %zu moves, %zu items, %zu abilities, %zu zones, %zu trainers, %zu place names\n",
		tFind, tProfile, tRom, r.species.size(), r.game.dexSize, r.moves.size(), r.items.size(), r.abilities.size(), r.zones.size(), r.trainers.size(), r.locationNames.size());
	CHECK(r.game.modern);
	checkSpecies(r, x);
	checkMovesAndItems(r);
	checkPlaces(r);
	checkMap(r, x.key);
	checkLeader(r, x.firstLeader, x.leaderId);
	checkFights(b, L, t, r);
	checkSprites(r, x.key, pngDir);
	// the item map Live uses
	auto im = gba::expansionItemMap(rd.get());
	CHECK((bool)im);
	if (im) EQ(im(1), 4);		// (expansion: Poké Ball is item 1)
}

// a pokeemerald-expansion ROM cut short (a copy that ended early): its header says 500 items, the file ends after the
// third. Not a game it reads, and nothing past its end is touched, where there is no memory here (it crashed at the start)
static void testCutShort()
{
	const size_t N = 0x80000;
	std::vector<uint8_t> r(N, 0);
	auto p16 = [&](size_t a, uint32_t v) { put16(&r[a], (uint16_t)v); };
	auto ptr = [&](size_t a, size_t to) { put32(&r[a], 0x08000000u + (uint32_t)to); };
	auto say = [&](size_t a, const char* s) { for (; *s; s++) r[a++] = *s >= 'A' && *s <= 'Z' ? 0xbb + *s - 'A' : *s >= 'a' && *s <= 'z' ? 0xd5 + *s - 'a' : 0; r[a] = 0xff; };
	memcpy(&r[0xac], "BPEE", 4);
	memcpy(&r[0x200], "RHHEXP", 6); r[0x206] = 1; r[0x207] = 9;
	p16(0x20a, 300); p16(0x20c, 100); p16(0x20e, 10); ptr(0x210, 0x40000); p16(0x214, 500);	// moves, species, abilities, items
	say(0x8000, "A description");
	// a picture: 0x800 bytes of nothing, LZ77
	{
		size_t a = 0x9000;
		r[a++] = 0x10; p16(a, 0x800); a += 3;
		for (int left = 0x800, k = 0; left > 0;)
		{
			const size_t flags = a++;
			for (int b = 0; b < 8 && left > 0; b++, k++)
			{
				if (!k) { r[a++] = 0; left--; continue; }
				const int run = std::min(left, 18);
				r[flags] |= (uint8_t)(0x80 >> b); r[a++] = (uint8_t)((run - 3) << 4); r[a++] = 0; left -= run;
			}
		}
	}
	p16(0xa000, 33); p16(0xa002, 1); p16(0xa004, 0xffff);										// a level-up list
	const size_t SP = 0x10000, S = 0x80, MV = 0x20000, IT = N - 3 * 0x40;
	ptr(0x1bc, SP); ptr(0x1cc, MV); ptr(0x1c8, IT);
	memset(&r[SP + 28], 0xac, 10); r[SP + 38] = 0xff;
	for (size_t i = 1; i < 100; i++)
	{
		const size_t a = SP + S * i;
		r[a] = 45; say(a + 28, "Mon"); p16(a + 38, 256); ptr(a + 44, 0x8000);
		ptr(a + 48, 0x9000); ptr(a + 52, 0x9000); ptr(a + 56, 0x8000); ptr(a + 60, 0x8000); ptr(a + 64, 0xa000);
	}
	auto move = [&](size_t i, int type, int power, int pp) { p16(MV + 0x20 * i + 0xa, (uint32_t)(type | power << 7)); r[MV + 0x20 * i + 0xc] = 100; r[MV + 0x20 * i + 0xe] = (uint8_t)pp; };
	move(1, 1, 40, 35); move(2, 2, 50, 25);
	say(0x40020, "Stench"); say(0x40040, "Drizzle");
	memset(&r[IT], 0xac, 8); r[IT + 8] = 0xff; say(IT + 0x40, "Poke Ball"); say(IT + 0x80, "Great Ball");
	const size_t page = (size_t)sysconf(_SC_PAGESIZE);
	uint8_t* m = (uint8_t*)mmap(nullptr, N + page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	CHECK(m != MAP_FAILED);
	if (m == MAP_FAILED) return;
	memcpy(m, r.data(), N);
	mprotect(m + N, page, PROT_NONE);
	gba::ExpansionLayout L;
	CHECK(!gba::findExpansion(m, N, L));
	EQ(L.why, "the items run past the ROM's end");
	munmap(m, N + page);
}

// smol: a made-up BASE_ONLY stream (no entropy coding): symbols 1, 2; instructions "1 symbol x3", "2 literal symbols"
static void testSmol()
{
	std::vector<uint8_t> s(64, 0);
	// header: mode 1, imageSize (bytes / 4) 8 (32 bytes), symSize 3, initial 0, bitstream 0, loSize 4
	uint32_t w0 = 1 | 8u << 4 | 3u << 18, w1 = 4u << 19;
	memcpy(s.data(), &w0, 4); memcpy(s.data() + 4, &w1, 4);
	const uint16_t syms[3] = { 0x1111, 0x2222, 0x3333 };
	memcpy(s.data() + 8, syms, 6);
	const uint8_t lo[4] = { 13, 1, 0, 2 };		// (length 13, offset 1: the symbol then 13 copies; length 0, offset 2: two symbols)
	memcpy(s.data() + 14, lo, 4);
	std::vector<uint8_t> out;
	CHECK(gba::decompressPic(s.data(), s.size(), 0, out, 0x4000));
	EQ(out.size(), 32);
	if (out.size() == 32) { EQ(out[0], 0x11); EQ(out[27], 0x11); EQ(out[28], 0x22); EQ(out[30], 0x33); }
}

// a tilemap compressed the engine's way: two symbols, and the halfwords each the sum of those before
static void testSmolMap()
{
	// {mode 8, 16 bytes, 2 symbols}, 4 bytes of instructions; the symbols 5 and 1; "5, then 3 more of it", "1, then 3 more"
	const uint32_t w0 = 8 | 16 << 4 | 2 << 18;
	std::vector<uint8_t> b = { (uint8_t)w0, (uint8_t)(w0 >> 8), (uint8_t)(w0 >> 16), (uint8_t)(w0 >> 24), 4, 0, 0, 0, 5, 0, 1, 0, 3, 1, 3, 1 }, out;
	CHECK(gba::decompressMap(b.data(), b.size(), 0, out, 0x1000));
	EQ(out.size(), 16u);
	const int want[8] = { 5, 10, 15, 20, 21, 22, 23, 24 };
	for (int i = 0; i < 8 && out.size() == 16; i++) EQ(out[2 * i] | out[2 * i + 1] << 8, want[i]);
	CHECK(!gba::decompressMap(b.data(), b.size(), 0, out, 8));			// (more than asked for)
	CHECK(!gba::decompressMap(b.data(), b.size() - 1, 0, out, 0x1000));	// (cut short)
	b[0] = 0x0f;
	CHECK(!gba::decompressMap(b.data(), b.size(), 0, out, 0x1000));
}

int main(int argc, char** argv)
{
	testCutShort();
	testSmol();
	testSmolMap();
	const std::string hacks = folderOf(argc, argv, 1, "GBA_HACKS"), pngDir = argc > 2 ? argv[2] : "";
	if (hacks.empty()) fprintf(stderr, "no ROM hacks (the first argument or GBA_HACKS): skipped\n");
	else for (const Expect& x : HACKS) testHack(hacks, x, pngDir);
	return report("gba-exp-test");
}
