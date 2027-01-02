// The Pokémon companion's decoder (src/pokemon.cpp) on data made here from the documented layouts (Bulbapedia:
// "Pokémon data structure (Generation III)", "Character encoding (Generation III)"): no ROM or save in it.
//   pokemon-test [<folder to leave the made-up game in, for app-test>]   (UNBOUND_ROM=<Pokémon Unbound>: that too)
#include "emulator.h"
#include "pokemon.h"
#include "test.h"
#include <atomic>
#include <cstring>
#include <random>
#include <thread>
#include <unistd.h>

using namespace banana;
using namespace banana::pkmn;

// the games' text from ASCII (capitals, small letters, digits, space)
static std::vector<uint8_t> enc(const std::string& s)
{
	std::vector<uint8_t> o;
	for (char c : s)
		o.push_back(c >= 'A' && c <= 'Z' ? 0xbb + (c - 'A') : c >= 'a' && c <= 'z' ? 0xd5 + (c - 'a') : c >= '0' && c <= '9' ? 0xa1 + (c - '0') :
			c == ' ' ? 0x00 : c == '?' ? 0xac : c == '-' ? 0xae : c == '.' ? 0xad : 0xac);
	return o;
}

// the 24 orders of the four parts, as Bulbapedia's table lists them (G growth, A attacks, E EVs, M misc), by
// personality % 24
static const char* const ORDERS[24] = { "GAEM", "GAME", "GEAM", "GEMA", "GMAE", "GMEA", "AGEM", "AGME", "AEGM", "AEMG", "AMGE", "AMEG",
	"EGAM", "EGMA", "EAGM", "EAMG", "EMGA", "EMAG", "MGAE", "MGEA", "MAGE", "MAEG", "MEGA", "MEAG" };

struct Plain { uint32_t pid, otid; std::string nick; uint16_t species, item; uint16_t moves[4]; uint8_t pp[4]; uint8_t ppBonuses;
	uint32_t status; uint8_t level; uint16_t hp, maxHp; bool egg; };

// a party slot as the game keeps it: the 48 bytes of parts in the personality's order, summed, then XORed with
// personality ^ OT ID a word at a time
// plain: as a CFRU hack keeps it (the parts in the first order, not encrypted)
static std::vector<uint8_t> partySlot(const Plain& m, bool breakSum = false, bool plain = false)
{
	std::vector<uint8_t> p(100, 0);
	put32(&p[0], m.pid); put32(&p[4], m.otid);
	auto n = enc(m.nick);
	for (size_t i = 0; i < 10; i++) p[8 + i] = i < n.size() ? n[i] : 0xff;
	p[0x12] = 2;	// English
	p[0x13] = m.egg ? 0x06 : 0x02;
	uint8_t g[12] = {}, a[12] = {}, e[12] = {}, x[12] = {};
	put16(g, m.species); put16(g + 2, m.item); put32(g + 4, (uint32_t)(m.level * m.level * m.level + 40 * m.level)); g[8] = m.ppBonuses; g[9] = 70;
	for (int i = 0; i < 4; i++) { put16(a + i * 2, m.moves[i]); a[8 + i] = m.pp[i]; }
	e[0] = 4; e[1] = 252; e[3] = 6; e[6] = 10;
	// IVs 31, 20, 15, 10, 5, 0 (HP, Attack, Defense, Speed, Sp. Atk, Sp. Def), the second ability when the personality is odd
	put32(x + 4, 31u | 20u << 5 | 15u << 10 | 10u << 15 | 5u << 20 | (m.egg ? 1u << 30 : 0) | (m.pid & 1) << 31);
	uint8_t d[48];
	const char* ord = ORDERS[plain ? 0 : m.pid % 24];
	for (int pos = 0; pos < 4; pos++)
		memcpy(d + pos * 12, ord[pos] == 'G' ? g : ord[pos] == 'A' ? a : ord[pos] == 'E' ? e : x, 12);
	uint16_t sum = 0;
	for (int i = 0; i < 48; i += 2) sum = (uint16_t)(sum + (d[i] | (d[i + 1] << 8)));
	put16(&p[0x1c], (uint16_t)(sum + (breakSum ? 1 : 0)));
	uint32_t key = plain ? 0 : m.pid ^ m.otid;
	for (int i = 0; i < 48; i += 4)
	{
		uint32_t v = (d[i] | (d[i + 1] << 8) | (d[i + 2] << 16) | ((uint32_t)d[i + 3] << 24)) ^ key;
		put32(&p[0x20 + i], v);
	}
	put32(&p[0x50], m.status); p[0x54] = m.level; put16(&p[0x56], m.hp); put16(&p[0x58], m.maxHp);
	for (int i = 0; i < 5; i++) put16(&p[0x5a + i * 2], (uint16_t)(m.level * 2 + 1 + i));	// Attack, Defense, Speed, Sp. Atk, Sp. Def
	return p;
}

static std::vector<uint8_t> battler(uint16_t species, const std::string& nick, uint8_t level, uint16_t hp, uint16_t maxHp, uint8_t t1, uint8_t t2,
	std::vector<uint16_t> moves)
{
	std::vector<uint8_t> b(0x58, 0);
	put16(&b[0], species);
	for (size_t i = 0; i < moves.size(); i++) { put16(&b[0x0c + i * 2], moves[i]); b[0x24 + i] = 10; }
	b[0x21] = t1; b[0x22] = t2;
	put16(&b[0x28], hp); b[0x2a] = level; put16(&b[0x2c], maxHp);
	auto n = enc(nick);
	for (size_t i = 0; i < 11; i++) b[0x30 + i] = i < n.size() ? n[i] : 0xff;
	return b;
}

// a gender ratio for each species in a made-up ROM's base stats at st (28 bytes a species)
static void addGenders(std::vector<uint8_t>& rom, size_t st)
{
	for (int sp = 0; sp < 412; sp++) rom[st + sp * 28 + 0x10] = (uint8_t)(sp % 4 == 0 ? 255 : sp % 4 == 1 ? 31 : sp % 4 == 2 ? 127 : 254);
}

// what is in the slots of a party or a battle: these, then empty ones
static std::vector<uint8_t> slots(const std::vector<std::vector<uint8_t>>& these, size_t bytes)
{
	std::vector<uint8_t> o;
	for (auto& s : these) add(o, s);
	o.resize(bytes, 0);
	return o;
}
static std::vector<uint8_t> party(const std::vector<std::vector<uint8_t>>& these) { return slots(these, 600); }

// a ROM's first bytes, its header's game code in them
static std::vector<uint8_t> header(const char* code)
{
	std::vector<uint8_t> h(0xc0, 0);
	memcpy(&h[0xac], code, 4);
	return h;
}

// a table of names in a made-up ROM: the first one as it is, the others by number, each ended by 0xff
template <class Name> static void putNames(std::vector<uint8_t>& rom, size_t at, size_t entry, size_t count, const std::vector<uint8_t>& first, Name nameOf)
{
	for (size_t i = 0; i < count; i++)
	{
		uint8_t* e = &rom[at + i * entry];
		memset(e, 0, entry);
		const std::vector<uint8_t> n = i == 0 ? first : enc(nameOf(i));
		memcpy(e, n.data(), n.size());
		if (n.size() < entry && i > 0) e[n.size()] = 0xff;
	}
}
// "??????????", the species before the first
static const std::vector<uint8_t> NOBODY = { 0xac, 0xac, 0xac, 0xac, 0xac, 0xac, 0xac, 0xac, 0xac, 0xac, 0xff };
// Bulbasaur's and Ivysaur's base stats, which the table of them is found by
static const uint8_t BULBASAUR[8] = { 45, 49, 49, 45, 65, 65, GRASS, POISON }, IVYSAUR[8] = { 60, 62, 63, 60, 80, 80, GRASS, POISON };

// tables for a companion without a ROM: every species Water and Ground
static RomTables someTables()
{
	RomTables t;
	for (int i = 0; i < 412; i++) { t.species.push_back("S" + std::to_string(i)); t.speciesTypes.push_back({ (uint8_t)WATER, (uint8_t)GROUND }); }
	return t;
}

static bool asks(const std::string& requests, const std::string& what) { return requests.find("READ_CORE_MEMORY " + what + "\n") != std::string::npos; }
static void feed(Companion& c, const std::string& answers) { c.feed(answers.data(), answers.size()); }

// ---- the games' data -----------------------------------------------------------------------------------------------------
// the games' letters, and read on two threads at once: each its own (they shared the place a letter was put in, so a
// name could come out with another's letters)
static void testLetters()
{
	std::vector<uint8_t> all;
	std::string want;
	for (int i = 0; i < 26; i++) { all.push_back((uint8_t)(0xbb + i)); want += (char)('A' + i); }
	for (int i = 0; i < 26; i++) { all.push_back((uint8_t)(0xd5 + i)); want += (char)('a' + i); }
	EQ(decodeText(all.data(), all.size()), want);
	std::atomic<int> wrong{ 0 };
	auto run = [&](uint8_t b, char c)
	{
		const std::vector<uint8_t> t(10, b);
		for (int i = 0; i < 100000; i++) wrong += decodeText(t.data(), t.size()) != std::string(10, c);
	};
	std::thread x(run, 0xbb, 'A'), y(run, 0xbc, 'B');
	x.join(); y.join();
	EQ(wrong.load(), 0);
}

static void testText()
{
	auto t = enc("PIKACHU"); t.push_back(0xff); t.push_back(0xbb);
	EQ(decodeText(t.data(), t.size()), "PIKACHU");
	uint8_t s[] = { 0xca, 0xc9, 0xc5, 0x1b, 0x00, 0xb5, 0xb6, 0xa1, 0xa9, 0xff };
	EQ(decodeText(s, sizeof s), "POKé ♂♀08");
	uint8_t full[10]; auto n = enc("ABCDEFGHIJ"); memcpy(full, n.data(), 10);	// ten letters: no end byte
	EQ(decodeText(full, 10), "ABCDEFGHIJ");
}

// a party slot in each of the 24 orders; an egg, a wrong checksum, an empty slot
static void testParty()
{
	for (uint32_t k = 0; k < 24; k++)
	{
		Plain m{ 0x9e3779b0u + k, 0x12345678u, "Sparky", 25, 13, { 84, 39, 86, 98 }, { 30, 28, 20, 29 }, 0x1b, 0x40, 23, 41, 52, false };
		CHECK(m.pid % 24 == (0x9e3779b0u % 24 + k) % 24);
		Mon d;
		bool ok = decodeParty(partySlot(m).data(), d);
		CHECK(ok);
		EQ(d.species, 25);
		EQ(d.item, 13);
		EQ(d.nick, "Sparky");
		EQ(d.level, 23);
		EQ(d.hp, 41);
		EQ(d.maxHp, 52);
		EQ(d.moves[0], 84); EQ(d.moves[3], 98);
		EQ(d.pp[1], 28);
		EQ(d.ppBonuses, 0x1b);
		EQ(d.status, 0x40u);
		CHECK(!d.egg);
		EQ(d.friendship, 70);
		EQ(d.stats[0], 47); EQ(d.stats[2], 49); EQ(d.stats[4], 51);
		EQ(d.ivs[0], 31); EQ(d.ivs[1], 20); EQ(d.ivs[3], 10); EQ(d.ivs[5], 0);
		EQ(d.evs[0], 4); EQ(d.evs[1], 252); EQ(d.evs[3], 6); EQ(d.evs[5], 0);
		EQ(d.abilitySlot, (m.pid & 1));
		EQ(d.nature(), (m.pid % 25));
	}
	Plain m{ 7, 99, "EGG", 152, 0, { 33, 45, 0, 0 }, { 35, 40, 0, 0 }, 0, 0, 5, 20, 20, true };
	Mon d;
	CHECK(decodeParty(partySlot(m).data(), d) && d.egg);
	CHECK(!decodeParty(partySlot(m, true).data(), d));		// a wrong checksum
	std::vector<uint8_t> empty(100, 0);
	CHECK(!decodeParty(empty.data(), d));					// an empty slot (all zero: its sum fits, species 0)
}

// a CFRU hack's party slots (Pokémon Unbound): not encrypted, the first order, the checksum as before
static void testPlainParty()
{
	for (uint32_t k = 0; k < 24; k++)
	{
		Plain m{ 0x9e3779b0u + k, 0x12345678u, "Sparky", 906, 13, { 84, 39, 86, 700 }, { 30, 28, 20, 29 }, 0x1b, 0x40, 23, 41, 52, false };
		Mon d;
		auto plain = partySlot(m, false, true), enc = partySlot(m);
		CHECK(decodeParty(plain.data(), d, MonCoding::PLAIN) && d.species == 906 && d.moves[3] == 700 && d.level == 23 && d.nick == "Sparky" && !d.egg);
		CHECK(!decodeParty(plain.data(), d, MonCoding::ENCRYPTED));	// (the games' decoding: noise, the empty party)
		CHECK(decodeParty(plain.data(), d, MonCoding::EITHER) && d.species == 906);
		CHECK(decodeParty(enc.data(), d, MonCoding::EITHER) && d.species == 906);
		CHECK(!decodeParty(enc.data(), d, MonCoding::PLAIN));
		CHECK(!decodeParty(partySlot(m, true, true).data(), d, MonCoding::PLAIN));
		// Pokémon Unbound leaves the checksum 0: the slot counts by its "has a species" bit (0x13 bit 1)
		auto z = plain; z[0x1c] = z[0x1d] = 0;
		CHECK(decodeParty(z.data(), d, MonCoding::PLAIN) && d.species == 906 && d.level == 23 && d.nick == "Sparky");
		CHECK(!decodeParty(z.data(), d, MonCoding::ENCRYPTED));
		CHECK(decodeParty(z.data(), d, MonCoding::EITHER) && d.species == 906);
		z[0x13] = 0;
		CHECK(!decodeParty(z.data(), d, MonCoding::PLAIN));
		z[0x13] = 3;	// a bad egg
		CHECK(!decodeParty(z.data(), d, MonCoding::PLAIN));
	}
}

static void testNatures()
{
	EQ((natureName(3)), "Adamant");
	EQ((natureName(10)), "Timid");
	EQ((natureName(24)), "Quirky");
	EQ((natureName(25)), "");
}

// the save's key: as kept, plain, or moved (SoulGold's +0xB4)
static void testSaveKey()
{
	const uint32_t K = 0x62c24ca2u;
	std::vector<uint8_t> money(8, 0), keys(0x20, 0);
	put32(money, 0, 3000 ^ K); put32(money, 4, K & 0xffff);		// (3000, no coins)
	put32(keys, 0, K);
	EQ(saveKey(money, keys), K);							// as the games keep it
	put32(keys, 0, 0x2204264cu); put32(keys, 8, K);
	EQ(saveKey(money, keys), K);							// two words on
	put32(money, 0, 3000); put32(money, 4, 0);
	EQ(saveKey(money, keys), 0u);							// the money plain
	put32(money, 0, 3000 ^ 0x11111111u);
	EQ(saveKey(money, keys), 0x2204264cu);					// nothing fits: the word as kept
	// (no coins read: by the money alone)
	std::vector<uint8_t> m4(4, 0);
	put32(m4, 0, 3000 ^ 0x2204264cu);
	EQ(saveKey(m4, keys), 0x2204264cu);
	put32(m4, 0, 3000);
	EQ(saveKey(m4, keys), 0u);
	// Heart & Soul: the money plain and no coins where Emerald keeps them (a word no key makes 9,999 or less)
	put32(money, 0, 3000); put32(money, 4, 0x8a3fbeefu);
	EQ(saveKey(money, keys), 0u);
	put32(money, 0, 3000 ^ K);
	EQ(saveKey(money, keys), K);							// (and a key two words on, by the money alone)
}

// the battle's own copy
static void testBattler()
{
	auto b = battler(277, "TREECKO", 9, 15, 27, GRASS, GRASS, { 1, 43, 71 });
	Mon d;
	CHECK(decodeBattler(b.data(), d));
	EQ(d.species, 277); EQ(d.nick, "TREECKO"); EQ(d.level, 9);
	EQ(d.hp, 15); EQ(d.maxHp, 27); EQ(d.types[0], GRASS); EQ(d.moves[2], 71);
	// the stats at 0x02 and the IV word at 0x14 (HP 31, Attack 20, Speed 10, Sp. Def 0 - as a party slot packs it)
	auto c = b;
	c[0x02] = 21; c[0x04] = 19; c[0x0a] = 17;
	const uint32_t ivw = 31u | 20u << 5 | 10u << 15;
	put32(&c[0x14], ivw);
	CHECK(decodeBattler(c.data(), d));
	EQ(d.stats[0], 21); EQ(d.stats[1], 19); EQ(d.stats[4], 17);
	EQ(d.ivs[0], 31); EQ(d.ivs[1], 20); EQ(d.ivs[3], 10); EQ(d.ivs[5], 0);
	// the stat stages at 0x18 (6: none): Attack +2, Speed -1; none when they can't be stages
	EQ(d.stages[1], 0);		// (all 0 there: a battle not set up yet, not -6 each)
	for (int i = 0; i < 8; i++) c[0x18 + i] = 6;
	c[0x19] = 8; c[0x1b] = 5;
	CHECK(decodeBattler(c.data(), d));
	EQ(d.stages[0], 0); EQ(d.stages[1], 2); EQ(d.stages[2], 0); EQ(d.stages[3], -1); EQ(d.stages[7], 0);
	c[0x1c] = 13;
	CHECK(decodeBattler(c.data(), d) && d.stages[1] == 0 && d.stages[3] == 0);
	std::vector<uint8_t> z(0x58, 0);
	CHECK(!decodeBattler(z.data(), d));
}

// the layouts as data: a species packed with other bits, a battler with its fields elsewhere
static void testLayouts()
{
	Plain m{ 0x1234567u, 0x89abcdefu, "Kid", 155 | (5 << 11), 0, { 33, 0, 0, 0 }, { 35, 0, 0, 0 }, 0, 0, 5, 20, 20, false };
	MonLayout L;
	L.speciesMask = 0x07ff;
	Mon d;
	CHECK(decodeParty(partySlot(m).data(), d, L) && d.species == 155);
	CHECK(decodeParty(partySlot(m).data(), d) && d.species == (155 | (5 << 11)));	// (the games': as it is)
	Plain zero{ 0x1234567u, 0x89abcdefu, "Kid", 5 << 11, 0, { 33, 0, 0, 0 }, { 35, 0, 0, 0 }, 0, 0, 5, 20, 20, false };
	CHECK(!decodeParty(partySlot(zero).data(), d, L));		// (no species in its bits)
	// a battler 8 bytes longer, everything after the types moved on by 8
	auto b = battler(277, "TREECKO", 9, 15, 27, GRASS, GRASS, { 1, 43, 71 });
	std::vector<uint8_t> w(b.begin(), b.begin() + 0x23);
	w.insert(w.end(), 8, 0);
	w.insert(w.end(), b.begin() + 0x23, b.end());
	BattlerLayout W;
	W.size = 0x60; W.pp += 8; W.hp += 8; W.level += 8; W.maxHp += 8; W.item += 8; W.nick += 8; W.ppBonuses += 8; W.exp += 8; W.pid += 8; W.status += 8;
	CHECK(decodeBattler(w.data(), d, 450, W) && d.species == 277 && d.nick == "TREECKO" && d.level == 9 && d.hp == 15 && d.maxHp == 27 && d.moves[2] == 71);
	CHECK(decodeBattler(w.data(), d) && d.level != 9);		// (read as the games' keep it: wrong)
}

// ---- the ROM -------------------------------------------------------------------------------------------------------------
// the game from the header's code
static void testDetect()
{
	std::vector<uint8_t> h = header("BPEE");
	const GameProfile* g = detectGame(h.data(), h.size());
	CHECK(g && std::string(g->name) == "Pokémon Emerald" && g->party == 0x020244ec);
	h = header("BPRE");
	g = detectGame(h.data(), h.size());
	CHECK(g && g->party == 0x02024284 && g->partyCount == 0x02024029);
	h = header("AXVE");
	g = detectGame(h.data(), h.size());
	CHECK(g && g->party == 0x03004360);
	h = header("BPED");	// German Emerald: other addresses, not known
	CHECK(detectGame(h.data(), h.size()) == nullptr);
	h = header("AGBE");
	CHECK(detectGame(h.data(), h.size()) == nullptr);
	CHECK(detectGame(h.data(), 0x80) == nullptr);
}

// profiles: a release told by its CRC-32 before its code's own
static void testProfiles()
{
	std::vector<uint8_t> h = header("BPEE");
	const GameProfile* e = detectGame(h.data(), h.size());
	CHECK(e && e->family == EMERALD && !e->fixedSave && e->save.key == 0xac && e->mon.size == 100 && e->mon.battler.size == 0x58);
	CHECK(!crcMatters(h.data(), h.size()));		// (none listed yet)
	GameProfile hack = *e;
	hack.name = "A hack"; hack.crc = 0x12345678; hack.party = 0x02019c20;
	GameProfile list[] = { *e, hack };
	CHECK(detectGameIn(list, 2, h.data(), h.size(), 0x12345678)->party == 0x02019c20);
	CHECK(detectGameIn(list, 2, h.data(), h.size(), 0x87654321)->party == 0x020244ec);	// (another release: the code's)
	CHECK(detectGameIn(list, 2, h.data(), h.size(), 0)->party == 0x020244ec);
	CHECK(detectGameIn(list + 1, 1, h.data(), h.size(), 0) == nullptr);		// (only a release: not this one, not known)
	h = header("AXVE");
	const GameProfile* r = detectGame(h.data(), h.size());
	CHECK(r && r->family == RUBY_SAPPHIRE && r->fixedSave && r->save.key == 0);

	// the companion reads where its profile says, slots as long as its layout's
	hack.mon.size = 104;
	Companion c;
	c.openWith(&hack);
	c.setTables(someTables());
	CHECK(asks(c.requests(0), "2019c20 624"));
}

// the tables, found in a made-up ROM by their shape (with look-alikes before them)
static void testTables()
{
	std::mt19937 rng(42);
	std::vector<uint8_t> rom(4u << 20);
	for (auto& b : rom) b = (uint8_t)rng();
	// a decoy: "??????????" with garbage after it
	memcpy(&rom[1000], NOBODY.data(), NOBODY.size());
	putNames(rom, 0x100003, 11, 412, NOBODY, [](size_t i) { return "MON" + std::to_string(i); });
	std::vector<uint8_t> dash = { 0xae, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };	// FireRed's "-$$$$$$"
	rom[2000] = 0xae; rom[2001] = 0xff;
	putNames(rom, 0x180001, 13, 355, dash, [](size_t i) { return "MOVE" + std::to_string(i); });
	// base stats: Bulbasaur at entry 1, Ivysaur at 2, then made-up ones with types by index
	size_t st = 0x200000;
	memcpy(&rom[3000], BULBASAUR, 8);	// (a decoy: no Ivysaur after it)
	for (int i = 0; i < 412; i++) { rom[st + i * 28 + 6] = (uint8_t)(i % 18); rom[st + i * 28 + 7] = (uint8_t)((i + 1) % 18); }
	memcpy(&rom[st + 28], BULBASAUR, 8); memcpy(&rom[st + 56], IVYSAUR, 8);
	addGenders(rom, st);
	RomTables t = findTables(rom.data(), rom.size());
	EQ(t.species.size(), 412);
	if (t.species.size() == 412)
	{
		EQ(t.species[0], "??????????");
		EQ(t.species[25], "MON25");
		EQ(t.species[411], "MON411");
	}
	EQ(t.moves.size(), 355);
	if (t.moves.size() == 355)
	{
		EQ(t.moves[0], "-");
		EQ(t.moves[354], "MOVE354");
	}
	EQ(t.speciesTypes.size(), 412);
	EQ(t.speciesTypes[1][0], GRASS); EQ(t.speciesTypes[1][1], POISON);
	EQ(t.speciesTypes[100][0], 100 % 18);
	EQ(t.gender(4, 0), 2);					// ratio 255: neither
	EQ(t.gender(5, 30), 1); EQ(t.gender(5, 31), 0);		// 31: female below 31
	EQ(t.gender(7, 0x12345600), 1);			// 254: always female
	EQ(t.gender(500, 0), 2);
	// nothing like them: nothing found (and no crash on a short ROM)
	std::vector<uint8_t> none(1 << 16, 0x11);
	RomTables n = findTables(none.data(), none.size());
	CHECK(n.species.empty() && n.moves.empty() && n.speciesTypes.empty());
	RomTables tiny = findTables(rom.data() + 0x100003, 64);
	CHECK(tiny.species.empty());
}

// the moves a species learns by level (the ROM's level-up tables, found by their shape)
static void testLearnsets()
{
	std::vector<uint8_t> rom(0x8000, 0);
	RomTables t;
	t.numSpecies = 412;
	t.moves.resize(355);
	// 412 pointers at 0x100, every species' list at 0x1000 + 16 * i: (move 33 Lv 1), (move 45 Lv 7), (move 10 + i Lv 100), end
	for (int i = 0; i < 412; i++)
	{
		size_t l = 0x1000 + 16 * (size_t)i;
		put32(rom, 0x100 + 4 * (size_t)i, 0x08000000 + (uint32_t)l);
		put16(rom, l, 33 | (1 << 9)); put16(rom, l + 2, 45 | (7 << 9)); put16(rom, l + 4, (uint16_t)((10 + i % 300) | (100 << 9))); put16(rom, l + 6, 0xffff);
	}
	t.rom = std::make_shared<const RomBytes>(rom);
	findLearnsets(t, rom.data(), rom.size());
	EQ(t.learnsets, 0x100);
	// one species' list isn't one (a level 0, one past 100, a move there isn't): no table
	for (uint16_t bad : { 45 | 0 << 9, 45 | 101 << 9, 400 | 7 << 9 })
	{
		put16(rom, 0x1000 + 16 * 200 + 2, bad);
		findLearnsets(t, rom.data(), rom.size());
		EQ(t.learnsets, -1);
	}
}

// where a species lives: the wild tables by map, each map's region map section from the ROM's map groups (found
// by their shape, checked against every map the wild tables name)
static void testMapGroups()
{
	std::vector<uint8_t> rom(0x10000, 0);
	const uint32_t R = 0x08000000;
	// map headers (0x1c bytes): layout, events, scripts (ROM pointers), connections 0, ..., section at 0x14
	for (int i = 0; i < 4; i++) { size_t h = 0x3000 + i * 0x1c; put32(rom, h, R + 0x4000); put32(rom, h + 4, R + 0x4100); put32(rom, h + 8, R + 0x4200); rom[h + 0x14] = (uint8_t)(0x10 + i); }
	// three groups: {h0, h1}, {h2}, {h3}
	put32(rom, 0x2000, R + 0x2100); put32(rom, 0x2004, R + 0x2110); put32(rom, 0x2008, R + 0x2120);
	put32(rom, 0x2100, R + 0x3000); put32(rom, 0x2104, R + 0x301c); put32(rom, 0x2110, R + 0x3038); put32(rom, 0x2120, R + 0x3054);
	// wild headers: (0,1) grass with species 25 in slot 0 (20 %) and 10 in slot 2; (2,0) grass with 25 in slot 11 (1 %)
	auto wildAt = [&](size_t a, int g, int num, size_t info, size_t mons) { rom[a] = (uint8_t)g; rom[a + 1] = (uint8_t)num; put32(rom, a + 4, R + (uint32_t)info); put32(rom, info + 4, R + (uint32_t)mons); };
	wildAt(0x1000, 0, 1, 0x1100, 0x1200);
	wildAt(0x1014, 2, 0, 0x1110, 0x1300);
	for (int i = 0; i < 12; i++) { rom[0x1200 + i * 4] = 3; rom[0x1201 + i * 4] = 5; rom[0x1202 + i * 4] = (uint8_t)(i == 0 ? 25 : i == 2 ? 10 : 7); }
	for (int i = 0; i < 12; i++) { rom[0x1300 + i * 4] = 30; rom[0x1301 + i * 4] = 32; rom[0x1302 + i * 4] = (uint8_t)(i == 11 ? 25 : 8); }
	rom[0x1028] = 0xff;
	RomTables t;
	t.rom = std::make_shared<const RomBytes>(rom);
	t.wildHeaders = 0x1000;
	t.numSpecies = 412;
	findMapGroups(t, rom.data(), rom.size());
	EQ(t.mapsecs.size(), 3);
	EQ(t.mapsecs.size() > 0 && t.mapsecs[0].size() > 1 ? t.mapsecs[0][1] : -1, 0x11);
	EQ(t.mapsecs.size() > 2 && !t.mapsecs[2].empty() ? t.mapsecs[2][0] : -1, 0x13);
}

// a map's wild Pokémon by how they are met: the fishing table's ten slots, each rod its own and adding up to 100
static void testWild()
{
	std::vector<uint8_t> rom(0x1000, 0);
	size_t h = 0x100;		// the headers: group, number, then grass / water / rock smash / fishing info pointers
	rom[h] = 3; rom[h + 1] = 5;
	put32(&rom[h + 16], 0x08000200);
	rom[h + 20] = 0xff;
	put32(&rom[0x204], 0x08000300);	// (the info: the rate, then the slots)
	// old rod: Magikarp twice; good rod: Magikarp, Goldeen twice; super rod: Goldeen, Seaking twice, Gyarados twice
	const uint16_t sp[10] = { 129, 129, 129, 118, 118, 118, 119, 119, 130, 130 };
	for (int i = 0; i < 10; i++) { rom[0x300 + i * 4] = (uint8_t)(5 + i); rom[0x301 + i * 4] = (uint8_t)(10 + i); put16(&rom[0x302 + i * 4], sp[i]); }
	RomTables t;
	t.rom = std::make_shared<const RomBytes>(rom);
	t.wildHeaders = (long)h;
	auto sum = [](const std::vector<RomTables::Wild>& w) { int s = 0; for (auto& e : w) s += e.percent; return s; };
	auto old = t.wild(3, 5, 3), good = t.wild(3, 5, 4), super = t.wild(3, 5, 5);
	CHECK(old.size() == 1 && old[0].species == 129 && old[0].percent == 100 && old[0].minLv == 5 && old[0].maxLv == 11);
	CHECK(good.size() == 2 && good[0].species == 129 && good[0].percent == 60 && good[1].species == 118 && good[1].percent == 40);
	CHECK(super.size() == 3 && super[0].species == 119 && super[0].percent == 55 && super[1].species == 118 && super[1].percent == 40 &&
		super[2].species == 130 && super[2].percent == 5);
	EQ(sum(old), 100); EQ(sum(good), 100); EQ(sum(super), 100);
	CHECK(t.wild(3, 5, 0).empty() && t.wild(3, 6, 3).empty() && t.wild(3, 5, 6).empty());	// (no grass; another map; no such way)
}

// the region map pictures (pokemap.cpp): the LZ77 decoder, then made-up Hoenn and Kanto maps found and drawn
static void testLz77()
{
	// a block of literals, then a back-reference copying 5 bytes from 3 back (overlapping: a run), then literals
	std::vector<uint8_t> rom = { 0x10, 12, 0, 0, 0x08, 'a', 'b', 'c', 'd', 0x20, 0x02, 'x', 'y', 'z' };
	std::vector<uint8_t> out;
	size_t used = 0;
	CHECK(lz77(rom.data(), rom.size(), 0, out, 64, &used));
	EQ(std::string(out.begin(), out.end()), "abcdbcdbcxyz");
	EQ(used, rom.size());
	CHECK(!lz77(rom.data(), rom.size(), 0, out, 8));			// (more than asked for)
	CHECK(!lz77(rom.data(), rom.size() - 2, 0, out, 64));		// (cut short)
	std::vector<uint8_t> far = { 0x10, 6, 0, 0, 0x40, 'a', 0x00, 0x05 };	// (a reference before the start)
	CHECK(!lz77(far.data(), far.size(), 0, out, 64));
	rom[0] = 0x11;
	CHECK(!lz77(rom.data(), rom.size(), 0, out, 64));			// (not type 0x10)
}

// packed as LZ77, as literals only: 8 a block
static std::vector<uint8_t> lzLit(const std::vector<uint8_t>& d)
{
	std::vector<uint8_t> o = { 0x10, (uint8_t)d.size(), (uint8_t)(d.size() >> 8), (uint8_t)(d.size() >> 16) };
	for (size_t i = 0; i < d.size(); i += 8) { o.push_back(0); for (size_t k = i; k < i + 8 && k < d.size(); k++) o.push_back(d[k]); }
	while (o.size() % 4) o.push_back(0);
	return o;
}

static void testHoennMap()
{
	// Hoenn: a 32-colour palette, 100 tiles of 8 bpp (tile k: pixels 0x70 + k % 32), a 64 x 64 tilemap (tile x + y)
	std::vector<uint8_t> rom(0x200, 0);
	memcpy(&rom[0xac], "AXVE", 4);
	for (int i = 0; i < 32; i++) add16(rom, (uint16_t)(i | (31 - i) << 10));
	std::vector<uint8_t> tiles(100 * 64);
	for (int k = 0; k < 100; k++) for (int i = 0; i < 64; i++) tiles[k * 64 + i] = (uint8_t)(i == 0 ? 0 : 0x70 + k % 32);
	add(rom, lzLit(tiles));
	std::vector<uint8_t> map(0x1000);
	for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) map[y * 64 + x] = (uint8_t)((x + y) % 100);
	auto ml = lzLit(map);
	add(rom, ml);
	RomTables t;
	RomTables::Grid g; g.w = 28; g.h = 15; g.cells.assign(28 * 15, 0);
	t.grids.push_back(g);
	findRegionMaps(t, rom.data(), rom.size(), 0);
	CHECK(t.mapImages.size() == 1 && t.gridImage.size() == 1 && t.gridImage[0] == 0);
	if (t.mapImages.size() == 1)
	{
		const auto& im = t.mapImages[0];
		EQ(im.w, 240); EQ(im.h, 136); EQ(im.cellX, 8); EQ(im.cellY, 8);
		// the picture's pixel 1,1 of screen tile 3,2: tile (3 + 2) = 5, colour 5: red 5 -> 41, blue 26 -> 214
		const uint8_t* px = &im.rgba[((size_t)((2 - 1) * 8 + 1) * im.w + 3 * 8 + 1) * 4];
		EQ(px[0], (5 << 3) | (5 >> 2)); EQ(px[2], (26 << 3) | (26 >> 2)); EQ(px[3], 255);
		// pixel 0 of a tile: the backdrop, colour 0 (blue 31)
		const uint8_t* bd = &im.rgba[((size_t)((2 - 1) * 8) * im.w + 3 * 8) * 4];
		EQ(bd[0], 0); EQ(bd[2], 255);
	}
	// a tilemap naming a tile the tiles don't have: not taken (the squares stay)
	for (int i = 0; i < 4; i++) map[i] = 200;
	std::vector<uint8_t> bad(rom.begin(), rom.begin() + (rom.size() - ml.size()));
	add(bad, lzLit(map));
	RomTables t2; t2.grids.push_back(g);
	findRegionMaps(t2, bad.data(), bad.size(), 0);
	CHECK(t2.mapImages.empty() && t2.gridImage[0] == -1);
}

static void testKantoMap()
{
	// Kanto: the literal pool (palette, top bar palette, tiles, four tilemaps) and what it points to
	std::vector<uint8_t> rom(0x400, 0);
	memcpy(&rom[0xac], "BPRE", 4);
	rom[0xbc] = 7;		// (a revision with no known place: found by its pool)
	size_t pal = rom.size();
	for (int i = 0; i < 80; i++) add16(rom, (uint16_t)(i % 32));
	size_t tiles = rom.size();
	std::vector<uint8_t> tl(64 * 32);
	for (int k = 0; k < 64; k++) for (int i = 0; i < 32; i++) tl[k * 32 + i] = (uint8_t)(k % 16 | (k % 16) << 4);
	add(rom, lzLit(tl));
	size_t maps[4];
	for (int m = 0; m < 4; m++)
	{
		std::vector<uint8_t> mp(30 * 20 * 2);
		for (int i = 0; i < 600; i++) put16(&mp[i * 2], (uint16_t)((i + m) % 64 | (m % 5) << 12));
		maps[m] = rom.size();
		add(rom, lzLit(mp));
	}
	size_t pool = 0x300;
	put32(rom, pool, 0x08000000 + (uint32_t)pal); put32(rom, pool + 8, 0x08000000 + (uint32_t)pal); put32(rom, pool + 0x40, 0x08000000 + (uint32_t)tiles);
	for (int m = 0; m < 4; m++) put32(rom, pool + 0x50 + m * 0x10, 0x08000000 + (uint32_t)maps[m]);
	RomTables t;
	RomTables::Grid g; g.w = 22; g.h = 15; g.cells.assign(22 * 15, 0x58);
	for (int i = 0; i < 8; i++) t.grids.push_back(g);
	findRegionMaps(t, rom.data(), rom.size(), 2);
	CHECK(t.mapImages.size() == 4 && t.gridImage.size() == 8 && t.gridImage[0] == 0 && t.gridImage[3] == 1 && t.gridImage[7] == 3);
	if (t.mapImages.size() == 4)
	{
		const auto& im = t.mapImages[1];
		EQ(im.w, 192); EQ(im.h, 136); EQ(im.cellX, 8); EQ(im.cellY, 8);
		// picture 1's pixel 2,0 of its tile 0,0: the tilemap's tile 3,3 = entry (3 * 30 + 3 + 1) % 64 = 30, palette 1:
		// colour index 30 % 16 = 14 -> palette entry 16 + 14 = 30 -> red 30
		EQ(im.rgba[(2) * 4], (30 << 3) | (30 >> 2));
	}
}

// ---- the companion -------------------------------------------------------------------------------------------------------
// an emulator's replies
static void testReplies()
{
	uint32_t a; std::vector<uint8_t> v;
	CHECK(parseReply("READ_CORE_MEMORY 20244ec 01 FF 0a", a, v) && a == 0x20244ec && v.size() == 3 && v[1] == 0xff && v[2] == 0x0a);
	CHECK(parseReply("READ_CORE_MEMORY 2024284 -1 no memory map defined", a, v) && a == 0x2024284 && v.empty());
	CHECK(!parseReply("GET_STATUS PLAYING", a, v));
	CHECK(!parseReply("[libretro INFO] READ_CORE_MEMORY 1 2", a, v));
}

// the companion's round: requests, then replies in pieces among other output
static void testRounds()
{
	const std::vector<uint8_t> h = header("BPEE");
	Companion c;
	c.openWith(detectGame(h.data(), h.size()));
	c.setTables(someTables());
	std::string r = c.requests(0);
	CHECK(asks(r, "30026f9 1"));
	CHECK(asks(r, "20244e9 1"));
	CHECK(asks(r, "20244ec 600"));
	CHECK(r.find(" 4\n") == std::string::npos);			// no battle read out of a battle
	EQ(c.requests(100), "");				// (still waiting)
	Plain a{ 0x11111111, 0x22222222, "MUDKIP", 283, 0, { 33, 45, 55, 0 }, { 35, 40, 25, 0 }, 0, 0, 12, 30, 35, false };
	Plain b{ 0x33333335, 0x22222222, "ZIGZAG", 288, 0, { 33, 0, 0, 0 }, { 35, 0, 0, 0 }, 0, 0x08, 7, 0, 22, false };
	const std::vector<uint8_t> ours = party({ partySlot(a), partySlot(b) });
	std::string out = "[INFO] something else on stdout\n" + answerLine(0x30026f9, { 0x00 }) + answerLine(0x20244e9, { 2 }) + answerLine(0x20244ec, ours);
	c.feed(out.data(), 50);
	CHECK(!c.snapshot().seen);
	c.feed(out.data() + 50, out.size() - 50);
	CHECK(c.takeChanged());
	const Snapshot& s = c.snapshot();
	CHECK(s.seen && !s.inBattle);
	EQ(s.party.size(), 2);
	if (s.party.size() == 2)
	{
		EQ(s.party[0].nick, "MUDKIP"); EQ(s.party[0].level, 12); EQ(s.party[0].types[0], WATER);
		EQ(s.party[1].hp, 0); EQ(s.party[1].status, 0x08u);
	}
	EQ(c.requests(200), "");				// (the next set at 250 ms)
	// a battle starts: the next set reads it as well
	r = c.requests(260);
	CHECK(asks(r, "20244ec 600"));
	out = answerLine(0x30026f9, { 0x02 }) + answerLine(0x20244e9, { 2 }) + answerLine(0x20244ec, ours);
	feed(c, out);
	CHECK(c.takeChanged() && c.snapshot().inBattle && c.snapshot().foes.empty());
	r = c.requests(520);
	CHECK(asks(r, "2022fec 4") && asks(r, "2024084 352") &&
		asks(r, "2024744 600") && asks(r, "2038bca 2") && asks(r, "3005d23 1"));
	std::vector<uint8_t> mons = slots({ battler(283, "MUDKIP", 12, 30, 35, WATER, WATER, { 33, 45, 55 }),
		battler(286, "POOCHYENA", 6, 18, 20, DARK, DARK, { 33 }) }, 4 * 0x58);
	put32(&mons[0x58 + 0x48], 0x99999999);	// (the same one as in its party)
	const std::vector<uint8_t> foes = party({ partySlot(Plain{ 0x99999999, 0x1234, "POOCHYENA", 286, 0, { 33, 44, 0, 0 }, { 35, 25, 0, 0 }, 0, 0, 13, 17, 36, false }) });
	out = answerLine(0x30026f9, { 0x02 }) + answerLine(0x20244e9, { 2 }) + answerLine(0x20244ec, ours) + answerLine(0x2022fec, { 0x04, 0, 0, 0 }) + answerLine(0x2024084, mons) +
		answerLine(0x2024744, foes) + answerLine(0x2038bca, { 0x09, 0x01 }) + answerLine(0x3005d23, { 0 });
	feed(c, out);
	CHECK(c.takeChanged());
	const Snapshot& s2 = c.snapshot();
	CHECK(s2.inBattle && !s2.doubles && !s2.opponent && !s2.mate.species);	// (a wild one: the last trainer's id isn't its)
	EQ(s2.foes.size(), 1);
	if (!s2.foes.empty()) { EQ(s2.foes[0].nick, "POOCHYENA"); EQ(s2.foes[0].types[0], DARK); }
	EQ(s2.lead.species, 283);
	EQ(s2.foeParty.size(), 1);
	if (!s2.foeParty.empty()) { EQ(s2.foeParty[0].pid, 0x99999999u); EQ(s2.foeParty[0].level, 13); }
	// the same again: nothing changed
	c.requests(800);
	feed(c, out);
	CHECK(!c.takeChanged());
	// an answer with no data (no content, no memory map): an error, not a party
	c.requests(1100);
	out = "READ_CORE_MEMORY 30026f9 -1 no memory map defined\nREAD_CORE_MEMORY 20244e9 -1 no memory map defined\nREAD_CORE_MEMORY 20244ec -1 no memory map defined\n"
		"READ_CORE_MEMORY 2022fec -1 no memory map defined\nREAD_CORE_MEMORY 2024084 -1 no memory map defined\n"
		"READ_CORE_MEMORY 2024744 -1 no memory map defined\nREAD_CORE_MEMORY 2038bca -1 no memory map defined\n"
		"READ_CORE_MEMORY 3005d23 -1 no memory map defined\n";
	feed(c, out);
	CHECK(!c.snapshot().seen && c.snapshot().error.empty());	// (not said at once: RetroArch may still be loading the game)
	for (double t = 1400; t <= 6200; t += 300) { c.requests(t); feed(c, out); }
	CHECK(!c.snapshot().seen && c.snapshot().error == "no memory map defined");	// (5 s of them)
	// no answer at all (the emulator paused): asked again once the link has given the set up, not after 10 s
	CHECK(!c.requests(7000).empty());
	EQ(c.requests(7300), "");
	EQ(c.requests(8400), "");
	CHECK(!c.requests(8600).empty());
	// one whose answers are still coming is waited for
	EQ(c.requests(9900), "");
	out = answerLine(0x30026f9, { 0x02 });
	feed(c, out);
	EQ(c.requests(10000), "");
	EQ(c.requests(11400), "");
	CHECK(!c.requests(11600).empty());
}

// a double battle against a trainer: both of the player's, the trainer's id, and a stat stage alone is a change
static void testDoubles()
{
	const std::vector<uint8_t> h = header("BPRE");
	Companion c;
	c.openWith(detectGame(h.data(), h.size()));
	c.setTables(someTables());
	auto ready = [](std::vector<uint8_t> b) { for (int i = 0; i < 8; i++) b[0x18 + i] = 6; return b; };
	std::vector<uint8_t> mons = slots({ ready(battler(283, "MUDKIP", 12, 30, 35, WATER, WATER, { 33 })), ready(battler(286, "POOCHYENA", 6, 18, 20, DARK, DARK, { 33 })),
		ready(battler(288, "ZIGZAG", 7, 20, 22, NORMAL, NORMAL, { 33 })), ready(battler(309, "WINGULL", 6, 17, 19, WATER, FLYING, { 45 })) }, 4 * 0x58);
	const std::vector<uint8_t> ours = party({ partySlot(Plain{ 0x11111111, 0x22222222, "MUDKIP", 283, 0, { 33, 0, 0, 0 }, { 35, 0, 0, 0 }, 0, 0, 12, 30, 35, false }) });
	mons[0x58 + 0x20] = 44;
	uint8_t turns = 2;
	double now = 0;
	auto round = [&]
	{
		feed(c, answerReads(c.requests(now += 300), [&](uint32_t a, size_t n)
		{
			std::vector<uint8_t> v(n, 0);
			if (a == 0x030030f0 + 0x439) v[0] = 2;
			else if (a == 0x02024029) v[0] = 1;
			else if (a == 0x02024284) v = ours;
			else if (a == 0x03004f90 + 0x13) v[0] = turns;
			else if (a == 0x02022b4c) v[0] = 1 | 8;
			else if (a == 0x02023be4) v = mons;
			else if (a == 0x020386ae) { v[0] = 0x09; v[1] = 0x01; }
			return v;
		}));
	};
	round(); round();
	const Snapshot& s = c.snapshot();
	CHECK(s.inBattle && s.doubles && s.trainerBattle);
	EQ(s.opponent, 0x109); EQ(s.turn, 2);
	EQ(s.foes.at(0).ability, 44); EQ(s.lead.ability, 0);
	EQ(s.lead.nick, "MUDKIP"); EQ(s.mate.nick, "ZIGZAG"); EQ(s.foes.size(), 2);
	c.takeChanged();
	round();
	CHECK(!c.takeChanged());
	mons[2 * 0x58 + 0x19] = 7;
	round();
	CHECK(c.takeChanged() && c.snapshot().mate.stages[1] == 1);
	turns = 3;
	round();
	CHECK(c.takeChanged() && c.snapshot().turn == 3);
}

// a battle's start: the last one's Pokémon are still in place, and its foe isn't this one's. Once the new one has shown,
// it stays to the end, whatever its party says; and one that never matches shows after a while
static void testOldFoe()
{
	const std::vector<uint8_t> h = header("BPEE");
	Companion c;
	c.openWith(detectGame(h.data(), h.size()));
	c.setTables(someTables());
	const std::vector<uint8_t> ours = party({ partySlot(Plain{ 0x11111111, 0x22222222, "MUDKIP", 283, 0, { 33, 0, 0, 0 }, { 35, 0, 0, 0 }, 0, 0, 12, 30, 35, false }) });
	const std::vector<uint8_t> met = party({ partySlot(Plain{ 0x99999999, 0x1234, "POOCHYENA", 286, 0, { 33, 0, 0, 0 }, { 35, 0, 0, 0 }, 0, 0, 6, 20, 20, false }) });
	std::vector<uint8_t> mons = slots({ battler(283, "MUDKIP", 12, 30, 35, WATER, WATER, { 33 }), battler(288, "ZIGZAG", 7, 0, 22, NORMAL, NORMAL, { 33 }) }, 4 * 0x58);
	auto pid = [&](uint32_t v) { put32(&mons[0x58 + 0x48], v); };
	bool in = true;
	double now = 0;
	auto round = [&]
	{
		feed(c, answerReads(c.requests(now += 300), [&](uint32_t a, size_t n)
		{
			std::vector<uint8_t> v(n, 0);
			if (a == c.game()->mainFlags) v[0] = in ? 2 : 0;
			else if (a == c.game()->partyCount) v[0] = 1;
			else if (a == c.game()->party) v = ours;
			else if (a == c.game()->battleFlags) v[0] = 4;
			else if (a == c.game()->battleMons) v = mons;
			else if (a == c.game()->enemyParty) v = met;
			return v;
		}));
	};
	const Snapshot& s = c.snapshot();
	pid(0x77777777);
	round(); round(); round();
	CHECK(s.inBattle && s.foes.empty());
	const std::vector<uint8_t> shown = battler(286, "POOCHYENA", 6, 20, 20, DARK, DARK, { 33 });
	std::copy(shown.begin(), shown.end(), mons.begin() + 0x58);
	pid(0x99999999);
	round();
	CHECK(s.foes.size() == 1 && s.foes[0].species == 286);
	pid(0x55555555); round();
	CHECK(s.foes.size() == 1);
	// the next battle starts as the first did, and a foe that is never in its party isn't waited for for good
	in = false; round(); CHECK(!s.inBattle && s.foes.empty());
	in = true; round(); round(); CHECK(s.inBattle && s.foes.empty());
	for (int i = 0; i < 12; i++) round();
	CHECK(s.foes.size() == 1);
}

// a Safari Zone battle: nobody of ours in it, the balls and the steps, and the wild one's factors in the battle's struct,
// where its pointer says (Ruby: always at one place)
static void testSafari()
{
	struct Game { const char* code; uint32_t balls, pointer, at; bool moods; };
	static const Game GAMES[] = {
		{ "AXVE", 0x02038808, 0, 0x02016086, false }, { "BPEE", 0x0203a04c, 0x0202449c, 0x02000079, false },
		{ "BPRE", 0x02039994, 0x02023fe8, 0x02000079, true },
	};
	for (const Game& g : GAMES)
	{
		char balls[24];
		snprintf(balls, sizeof balls, "%x 4", g.balls);
		const std::vector<uint8_t> h = header(g.code);
		Companion c;
		c.openWith(detectGame(h.data(), h.size()));
		c.setTables(someTables());
		const std::vector<uint8_t> ours = party({ partySlot(Plain{ 0x11111111, 0x22222222, "MUDKIP", 283, 0, { 33, 0, 0, 0 }, { 35, 0, 0, 0 }, 0, 0, 12, 30, 35, false }) });
		std::vector<uint8_t> mons = slots({ std::vector<uint8_t>(0x58, 0), battler(286, "POOCHYENA", 25, 50, 50, DARK, DARK, { 33 }) }, 4 * 0x58);
		// (the wild one in its party; the battle's slot still has the last battle's at first)
		const std::vector<uint8_t> met = party({ partySlot(Plain{ 0x99999999, 0x1234, "POOCHYENA", 286, 0, { 33, 0, 0, 0 }, { 35, 0, 0, 0 }, 0, 0, 25, 50, 50, false }) });
		put32(&mons[0x58 + 0x48], 0x77777777);
		uint8_t flags = 0x84;
		uint32_t moved = 0;		// (the struct, on the heap)
		std::vector<uint8_t> factors = { 0, 0, 0, 0 };
		double now = 0;
		std::string asked;
		auto round = [&]
		{
			asked = c.requests(now += 300);
			feed(c, answerReads(asked, [&](uint32_t a, size_t n)
			{
				std::vector<uint8_t> v(n, 0);
				if (a == c.game()->mainFlags) v[0] = 2;
				else if (a == c.game()->partyCount) v[0] = 1;
				else if (a == c.game()->party) v = ours;
				else if (a == c.game()->battleFlags) v[0] = flags;
				else if (a == c.game()->battleMons) v = mons;
				else if (a == c.game()->enemyParty) v = met;
				else if (a == g.balls) v = { 28, 0, 0xf4, 0x01 };
				else if (a == g.pointer) put32(v.data(), 0x02000000 + moved);
				else if (a == g.at + moved) v = factors;
				return v;
			}));
		};
		round(); round();
		const Snapshot& s = c.snapshot();
		CHECK(s.inBattle && s.safari.on && !s.lead.species && s.foes.empty(), "%s", g.code);
		put32(&mons[0x58 + 0x48], 0x99999999);
		round(); round(); round();
		CHECK(s.foes.size() == 1 && s.safari.caught == -1 && s.safari.flee == -1);	// (the factors not set yet)
		factors = { 2, 0, 7, 12 };
		round();
		EQ(s.safari.balls, 28); EQ(s.safari.steps, 500); EQ(s.safari.flee, 7); EQ(s.safari.caught, 12);
		CHECK(asks(asked, balls));
		EQ(s.safari.angry, g.moods ? 2 : 0);
		c.takeChanged(); round();
		CHECK(!c.takeChanged());
		factors[3] = 20; round();
		CHECK(c.takeChanged() && s.safari.caught == 20);
		// the struct moved: what was read where it was doesn't count, and the next set reads it where it is
		if (g.pointer) { moved = 0x400; factors = { 0, 0, 3, 5 }; round(); EQ(s.safari.caught, 20); round(); EQ(s.safari.caught, 5); }
		factors = { 0, 0, 99, 200 }; round();		// (not a battle's)
		CHECK(s.safari.flee <= 20 && s.safari.caught <= 20);
		// an ordinary battle: none of it read
		flags = 4; round(); round();
		CHECK(!s.safari.on && s.safari.balls == -1 && !asks(asked, balls));
	}
}

// what the Here page shows, from a save block as each game lays it out: the Repel, the Day Care with its steps, the roaming
// Pokémon and its map, the clock
// one in a box: a build whose reader takes a slot without a level for an empty one (SoulGold's, with its 96 bytes)
static void testBoxed()
{
	MonLayout L;
	L.size = 96;
	L.decode = [](const uint8_t* p, Mon& m) { m = Mon(); m.species = p[0]; m.level = p[0x50]; m.hp = p[0x52]; return m.level >= 1 && m.level <= 100; };
	std::vector<uint8_t> b(96, 0xff);	// (what comes after the box's 76 bytes isn't its)
	b[0] = 25;
	Mon m;
	CHECK(decodeBoxed(b.data(), m, L));
	EQ(m.species, 25); EQ(m.level, 0); EQ(m.hp, 0);
}

static void testHere()
{
	struct Game { const char* code; uint32_t sb1, sb2, sbPtr, repel, care; int second, steps0, steps1, egg; uint32_t route5, roamer, roamerAt, hour; };
	static const Game GAMES[] = {
		{ "AXVE", 0x02025734, 0x02024ea4, 0, 0x1382, 0x2f9c, 80, 272, 276, 0x11a, 0, 0x3144, 0x02039302, 0x0300403a },
		{ "BPEE", 0x02025a00, 0x02024a54, 0x03005d8c, 0x13de, 0x3030, 140, 136, 276, 0x11c, 0, 0x31dc, 0x0203bc86, 0x03005cfa },
		{ "BPRE", 0x02025534, 0x02024588, 0x03005008, 0x1040, 0x2f80, 140, 136, 276, 0x11a, 0x3c98, 0x30d0, 0x0203f3ae, 0 },
	};
	// (partySlot gives a level 5 one 325 experience, level 6 456, level 7 623)
	auto boxed = [](const char* nick, uint16_t species, uint8_t level)
	{
		std::vector<uint8_t> b = partySlot(Plain{ 0x11111111, 0x22222222, nick, species, 0, { 33, 0, 0, 0 }, { 35, 0, 0, 0 }, 0, 0, level, 30, 35, false });
		b.resize(80);
		return b;
	};
	for (const Game& g : GAMES)
	{
		std::vector<uint8_t> save(0x4000, 0);
		auto at = [&](uint32_t off, const std::vector<uint8_t>& b) { std::copy(b.begin(), b.end(), save.begin() + off); };
		put16(save, g.repel, 77);
		at(g.care, boxed("MUDKIP", 283, 5)); at(g.care + g.second, boxed("ZIGZAG", 288, 6));
		put32(save, g.care + g.steps0, 250); put32(save, g.care + g.steps1, 30);
		save[g.care + g.egg] = 99;
		if (g.route5) { at(g.route5, boxed("WINGULL", 309, 7)); put32(save, g.route5 + 136, 5); }
		put16(save, g.roamer + 8, 407); put16(save, g.roamer + 10, 120); save[g.roamer + 12] = 40; save[g.roamer + 0x13] = 1;
		int hour = 11, second = 30;
		std::vector<uint32_t> failing;		// (the reads that find nothing this round)
		const std::vector<uint8_t> h = header(g.code);
		Companion c;
		c.openWith(detectGame(h.data(), h.size()));
		c.setTables(someTables());
		c.wantExt(true);
		const std::vector<uint8_t> ours = party({ partySlot(Plain{ 0x11111111, 0x22222222, "MUDKIP", 283, 0, { 33, 0, 0, 0 }, { 35, 0, 0, 0 }, 0, 0, 12, 30, 35, false }) });
		double now = 0;
		auto round = [&]
		{
			feed(c, answerReads(c.requests(now += 300), [&](uint32_t a, size_t n)
			{
				std::vector<uint8_t> v(n, 0);
				if (std::find(failing.begin(), failing.end(), a) != failing.end()) return std::vector<uint8_t>();
				if (a == c.game()->party) v = ours;
				else if (a == c.game()->partyCount) v[0] = 1;
				else if (g.sbPtr && a <= g.sbPtr && a + n >= g.sbPtr + 8) { put32(v, g.sbPtr - a, g.sb1); put32(v, g.sbPtr + 4 - a, g.sb2); }
				else if (a == g.roamerAt) { v[0] = 3; v[1] = 21; }
				else if (g.hour && a == g.hour) v[0] = (uint8_t)hour;
				else if (a <= g.sb2 && a + n >= g.sb2 + 0x12) v[g.sb2 + 0x11 - a] = (uint8_t)second;
				else if (a >= g.sb1 && a + n <= g.sb1 + save.size()) v.assign(save.begin() + (a - g.sb1), save.begin() + (a - g.sb1 + n));
				return v;
			}));
		};
		for (int i = 0; i < 3; i++) round();
		const Snapshot& s = c.snapshot();
		// its play time: a second more is nothing new, one that goes back is (the game was reset), and the reading after it
		EQ(s.playSeconds, 30);
		uint64_t was = c.serial();
		second = 31; round(); round();
		EQ(s.playSeconds, 31); EQ(c.serial(), was);
		second = 20; round();
		EQ(c.serial(), was + 1);
		second = 21; round();
		EQ(c.serial(), was + 2);
		second = 22; round();
		EQ(c.serial(), was + 2);
		EQ(s.repel, 77);
		EQ(s.dayCare.size(), 2u); EQ(s.route5.size(), g.route5 ? 1u : 0u);
		if (s.dayCare.size() >= 2)
		{
			EQ(s.dayCare[0].nick, "MUDKIP"); EQ(s.dayCare[0].species, 283); EQ(s.dayCare[0].exp, 575u);
			EQ(s.dayCare[1].nick, "ZIGZAG"); EQ(s.dayCare[1].exp, 486u);
		}
		if (s.route5.size() == 1) EQ(s.route5[0].exp, 628u);
		EQ(s.eggSteps, 99);
		EQ(s.roamer.species, 407); EQ(s.roamer.level, 40); EQ(s.roamer.hp, 120); EQ(s.roamer.group, 3); EQ(s.roamer.num, 21);
		CHECK(s.time == (g.hour ? Snapshot::Time::NIGHT : Snapshot::Time::UNKNOWN), "%s: before noon", g.code);
		c.takeChanged();
		round();
		CHECK(!c.takeChanged());
		// a read that fails keeps what was there: nothing goes for a round
		for (uint32_t a : { g.sb1 + g.repel, g.sb1 + g.care, g.sb1 + g.route5, g.sb1 + g.roamer, g.roamerAt, g.hour })
		{
			if (a == g.sb1 || !a) continue;		// (this game has none)
			failing = { a };
			round();
			CHECK(!c.takeChanged(), "%s: a failed read of %x changed something", g.code, a);
		}
		failing.clear();
		// afternoon, the roaming one caught, nobody in the Day Care (the egg's count goes on, and isn't a change), no Repel
		hour = 12;
		save[g.roamer + 0x13] = 0;
		put16(save, g.repel, 0);
		for (uint32_t o : { g.care, g.care + (uint32_t)g.second, g.route5 }) if (o) std::fill_n(save.begin() + o, 80, 0);
		round();
		CHECK(c.takeChanged());
		CHECK(s.time == (g.hour ? Snapshot::Time::DAY : Snapshot::Time::UNKNOWN), "%s: after noon", g.code);
		EQ(s.roamer.species, 0); EQ(s.repel, 0); EQ(s.dayCare.size(), 0u); EQ(s.route5.size(), 0u); EQ(s.eggSteps, 0);
		save[g.care + g.egg] = 100;
		round();
		CHECK(!c.takeChanged());
		// one on Route 5 alone: no egg steps, they are the other Day Care's
		if (!g.route5) continue;
		at(g.route5, boxed("WINGULL", 309, 7));
		round();
		CHECK(c.takeChanged());
		EQ(s.dayCare.size(), 0u); EQ(s.route5.size(), 1u); EQ(s.eggSteps, 0);
	}
}

// a made-up Emerald, and the app's test's: the header and the four tables (a few names of the game, made-up ones for the
// rest), and an emulator's answers about it out of a battle
static std::vector<uint8_t> madeUpEmerald()
{
	std::vector<uint8_t> rom(2u << 20, 0);
	memcpy(&rom[0xa0], "POKEMON EMER", 12);
	memcpy(&rom[0xac], "BPEE", 4);
	putNames(rom, 0x10000, 11, 412, NOBODY, [](size_t i) -> std::string
	{
		return i == 283 ? "MUDKIP" : i == 286 ? "POOCHYENA" : i == 288 ? "ZIGZAGOON" : i == 309 ? "WINGULL" : i == 280 ? "TORCHIC" : "MON" + std::to_string(i);
	});
	putNames(rom, 0x20000, 13, 355, { 0xae, 0xff }, [](size_t i) -> std::string
	{
		return i == 33 ? "TACKLE" : i == 45 ? "GROWL" : i == 55 ? "WATER GUN" : i == 189 ? "MUD-SLAP" : i == 44 ? "BITE" : i == 10 ? "SCRATCH" :
			i == 52 ? "EMBER" : i == 98 ? "QUICK ATTACK" : "MOVE" + std::to_string(i);
	});
	size_t st = 0x30000;
	memcpy(&rom[st + 28], BULBASAUR, 8); memcpy(&rom[st + 56], IVYSAUR, 8);
	auto types = [&](int sp, int a, int b) { rom[st + sp * 28 + 6] = (uint8_t)a; rom[st + sp * 28 + 7] = (uint8_t)b; };
	types(283, WATER, WATER); types(286, DARK, DARK); types(288, NORMAL, NORMAL); types(309, WATER, FLYING); types(280, FIRE, FIRE);
	size_t mv = 0x40000;
	auto move = [&](int i, int power, int type, int acc, int pp) { uint8_t* e = &rom[mv + i * 12]; e[1] = (uint8_t)power; e[2] = (uint8_t)type; e[3] = (uint8_t)acc; e[4] = (uint8_t)pp; };
	move(1, 40, NORMAL, 100, 35); move(2, 50, FIGHTING, 100, 25); move(3, 15, NORMAL, 85, 10);
	move(33, 35, NORMAL, 95, 35); move(45, 0, NORMAL, 100, 40); move(55, 40, WATER, 100, 25); move(189, 20, GROUND, 100, 10);
	move(44, 60, DARK, 100, 25); move(10, 40, NORMAL, 100, 35); move(52, 40, FIRE, 100, 25); move(98, 40, NORMAL, 100, 30);
	putNames(rom, 0x48000, 13, 78, { 0xae, 0xae, 0xae, 0xae, 0xae, 0xae, 0xae, 0xff }, [](size_t i) -> std::string
	{
		return i == 67 ? "TORRENT" : i == 53 ? "PICKUP" : i == 51 ? "KEEN EYE" : i == 44 ? "RAIN DISH" : i == 66 ? "BLAZE" : "ABILITY" + std::to_string(i);
	});
	auto abilities = [&](int sp, int a, int b) { rom[st + sp * 28 + 0x16] = (uint8_t)a; rom[st + sp * 28 + 0x17] = (uint8_t)b; };
	abilities(283, 67, 0); abilities(288, 53, 0); abilities(309, 51, 44); abilities(280, 66, 0);
	for (int i = 0; i < 20; i++)
	{
		uint8_t* e = &rom[0x49000 + i * 44];
		std::vector<uint8_t> n = i == 0 ? std::vector<uint8_t>(8, 0xac) : enc(i == 13 ? "POTION" : "ITEM" + std::to_string(i));
		memcpy(e, n.data(), n.size()); e[n.size()] = 0xff;
		put16(e + 14, (uint16_t)i);
	}
	addGenders(rom, st);
	return rom;
}

static std::string madeUpAnswers()
{
	Plain a{ 0x11111111, 0x22222222, "MUDKIP", 283, 13, { 33, 45, 55, 189 }, { 35, 40, 21, 10 }, 0x30, 0, 14, 38, 41, false };
	Plain b{ 0x33333335, 0x22222222, "Ziggy", 288, 0, { 33, 45, 0, 0 }, { 35, 40, 0, 0 }, 0, 0x08, 9, 11, 30, false };
	Plain c{ 0x55555557, 0x22222222, "WINGULL", 309, 0, { 45, 55, 98, 0 }, { 40, 25, 30, 0 }, 0, 0, 11, 0, 29, false };
	Plain d{ 0x77777779, 0x22222222, "TORCHIC", 280, 0, { 10, 45, 52, 0 }, { 35, 40, 25, 0 }, 0, 0x02, 8, 24, 24, false };
	return answerLine(0x30026f9, { 0x00 }) + answerLine(0x20244e9, { 4 }) + answerLine(0x20244ec, party({ partySlot(a), partySlot(b), partySlot(c), partySlot(d) }));
}

// the companion on a file: the game from its header, the tables read on the thread
static void testFile(const std::string& leaveIn)
{
	const TempDir own;
	const std::string path = own.path + "/poke.gba", stranger = own.path + "/other.gba";
	const std::vector<uint8_t> rom = madeUpEmerald();
	writeFile(path, rom);
	if (!leaveIn.empty())
	{
		writeFile(leaveIn + "/poke.gba", rom);
		writeText(leaveIn + "/poke-party.txt", madeUpAnswers());
	}
	Companion cc;
	CHECK(Companion::knows(path));	// (the menu's choice of the GBA line before the start: gbarun.h, #322)
	CHECK(cc.open(path));
	CHECK(cc.game() && std::string(cc.game()->code) == "BPEE");
	std::shared_ptr<const RomTables> tt;
	for (int i = 0; i < 200 && !(tt = cc.tables()); i++) usleep(10000);
	CHECK(tt != nullptr);
	if (tt)
	{
		EQ(tt->species.size(), 412);
		EQ(tt->moves.size(), 355);
		EQ(tt->abilities.size(), 78);
		EQ(tt->items.size() > 13 ? tt->items[13].name : "", "POTION");
		if (tt->species.size() == 412 && tt->moves.size() == 355)
		{
			EQ(tt->species[283], "MUDKIP");
			EQ(tt->moves[55], "WATER GUN");
			EQ(tt->speciesTypes[309][1], FLYING);
		}
	}
	// another game's header: nothing to do
	writeFile(stranger, header("XPEE"));
	Companion other;
	CHECK(!Companion::knows(stranger));
	CHECK(!other.open(stranger) && !other.active());
	CHECK(!other.open("/nonexistent/x.gba"));
	CHECK(!Companion::knows("/nonexistent/x.gba"));
}

// a CFRU hack told by its byte replacements: the Pokémon not encrypted, the Pokédex flags at a fixed address
static RomTables testCfruTables()
{
	std::vector<uint8_t> rom(0x110000, 0);
	memcpy(&rom[0xac], "BPRE", 4);
	const uint8_t order0[] = { 0x00, 0x20, 0xc0, 0x46, 0xc0, 0x46 };
	memcpy(&rom[0x3f94c], order0, 6);
	rom[0x3f906] = rom[0x3f92a] = 0xc0; rom[0x3f907] = rom[0x3f92b] = 0x46;
	RomTables plainOnly = findTables(rom.data(), rom.size());
	CHECK(plainOnly.has.plainMons && plainOnly.has.dexRam == 0);
	for (int a : { 0x104b00, 0x104b02 }) { rom[a] = 0xc0; rom[a + 1] = 0x46; }
	rom[0x549b6] = 0x7d; rom[0x549b7] = 0x22; rom[0x549be] = 0x7d; rom[0x549bf] = 0x30;
	put32(&rom[0x104b10], 0x0202583c); put32(&rom[0x549d0], 0x0202583c);
	CHECK(!findTables(rom.data(), rom.size()).has.bagPockets);
	rom[0x99dfc] = 0x80; rom[0x99dfd] = 0x88; rom[0x98984] = 0xc0; rom[0x98985] = 0x46;
	const RomTables t = findTables(rom.data(), rom.size());
	CHECK(t.has.plainMons && t.has.dexRam == 0x0202583c && t.has.dexBytes == 0x7d && t.has.bagPockets == 0x0203988c);
	memcpy(&rom[0xac], "BPEE", 4);
	RomTables em = findTables(rom.data(), rom.size());
	CHECK(!em.has.plainMons && em.has.dexRam == 0);		// (only FireRed's offsets)
	return t;
}

// ... which the companion reads (seen, then caught) while the Dex page is open, and its bag, badges and flags
static void testCfru()
{
	const RomTables t = testCfruTables();
	Companion c;
	const std::vector<uint8_t> h = header("BPRE");
	c.openWith(detectGame(h.data(), h.size()));
	c.setTables(t);
	c.wantExt(true);
	std::string r = c.requests(1000);
	CHECK(asks(r, "202583c 250"));
	CHECK(r.find("READ_CORE_MEMORY 300500c") == std::string::npos);		// (no SaveBlock2 Pokédex)
	std::vector<uint8_t> dex(250, 0);
	dex[0] = 0x07; dex[0x7d] = 0x01; dex[100] = 0x80;	// seen 1-3 and 808, caught 1
	Plain m{ 0x1234567u, 0x89abcdefu, "Kid", 906, 0, { 33, 0, 0, 0 }, { 35, 0, 0, 0 }, 0, 0, 5, 20, 20, false };
	const std::vector<uint8_t> pt = party({ partySlot(m, false, true) });
	std::vector<uint8_t> sbp, bp;		// (where the save is; gBagPockets: each pocket's place and size)
	for (auto& p : std::vector<std::pair<uint32_t, uint32_t>>{ { 0x0203bb20, 450 }, { 0x0203c228, 75 }, { 0x0203c354, 50 }, { 0x0203c41c, 128 }, { 0x0203c61c, 75 } })
	{
		add32(bp, p.first); add32(bp, p.second);
	}
	add32(sbp, 0x0202552c); add32(sbp, 0x02024588);
	bool won = false;
	auto answers = [&](const std::string& asked)
	{
		return answerReads(asked, [&](uint32_t a, size_t n)
		{
			std::vector<uint8_t> v(n, 0);
			if (a == 0x02024284) v = pt;
			else if (a == 0x02024029) v[0] = 1;
			else if (a == 0x03005008) v = sbp;
			else if (a == 0x0202583c) v = dex;
			else if (a == 0x0203988c) v = bp;
			else if (a == 0x0203bb20) { v[0] = 13; v[2] = 2; v[4] = 14; v[6] = 1; }	// 2 Potions, an Antidote
			else if (a == 0x0203c354) { v[0] = 4; v[2] = 5; }					// 5 Poké Balls
			else if (a == 0x0202552c + 0xee0 && n == 0x120)
			{
				setBit(v, 0x500 + 5); setBit(v, 0x500 + 300);		// trainers 5 and 300 beaten
				setBit(v, 0x820); setBit(v, 0x822);				// the 1st and the 3rd badge
				if (won) setBit(v, 0x82c);						// the game clear flag
				setBit(v, 0x02); setBit(v, 0x2bd);				// a map's own temporary one, and Moltres fought
			}
			return v;
		});
	};
	feed(c, answers(r));
	const Snapshot& s = c.snapshot();
	CHECK(s.seen && s.party.size() == 1 && s.party[0].species == 906 && s.party[0].nick == "Kid");
	r = c.requests(2000);
	feed(c, answers(r));
	const Snapshot& s2 = c.snapshot();
	CHECK(s2.ext && s2.dexSeen.size() == 0x7d && s2.dexOwned.size() == 0x7d);
	CHECK(s2.dexSeen.size() == 0x7d && s2.dexSeen[0] == 0x07 && s2.dexSeen[100] == 0x80 && s2.dexOwned[0] == 0x01);
	// the save's flags, all in one read (SaveBlock1's): the badges, the trainers beaten (from flag 0x500: the guide's
	// milestones done when their foe is beaten), the League won, and a map's temporary flags left out
	CHECK(asks(r, "202640c 288"));
	CHECK(s2.badges == 0b101 && !s2.champion);
	CHECK(s2.flags.size() == 0x120 && s2.flags[0] == 0 && (s2.flags[0x2bd / 8] >> (0x2bd % 8) & 1));
	CHECK(s2.trainersBeaten.size() == 108 && s2.trainersBeaten[0] == 0x20 && (s2.trainersBeaten[37] >> 4 & 1) && !(s2.trainersBeaten[37] & 0xef));
	CHECK(asks(r, "202583c 250") && r.find("READ_CORE_MEMORY 2025") != std::string::npos);
	// the bag: gBagPockets read in the second set, the pockets where it points in the third (not FireRed's own
	// bag in the save block, where a CFRU hack keeps the Pokédex)
	CHECK(asks(r, "203988c 40"));
	r = c.requests(3000);
	won = true;		// (the Hall of Fame now)
	CHECK(asks(r, "203bb20 1800") && asks(r, "203c354 200"));
	CHECK(asks(r, "202583c 250"));
	CHECK(r.find(" 202583c 516") == std::string::npos);		// (no read of FireRed's bag over the Pokédex flags)
	feed(c, answers(r));
	const Snapshot& s3 = c.snapshot();
	CHECK(s3.champion && s3.badges == 0b101);
	CHECK(s3.bag && s3.pockets[0].size() == 2 && s3.pockets[0][0].item == 13 && s3.pockets[0][0].count == 2 && s3.pockets[0][1].item == 14);
	CHECK(s3.pockets[2].size() == 1 && s3.pockets[2][0].count == 5 && s3.pockets[1].empty());
}

// Pokémon Unbound itself, when UNBOUND_ROM names it (never in the repository)
static void testUnbound()
{
	const char* up = getenv("UNBOUND_ROM");
	if (!up) return;
	Companion cc;
	CHECK(cc.open(up) && std::string(cc.game()->code) == "BPRE");
	std::shared_ptr<const RomTables> tt;
	for (int i = 0; i < 3000 && !(tt = cc.tables()); i++) usleep(10000);
	CHECK(tt && tt->has.modernTypes && tt->has.ownDex && tt->has.plainMons && tt->has.dexRam == 0x0202583c &&
		tt->has.dexBytes == 0x7d && tt->has.bagPockets == 0x0203988c);
}

int main(int argc, char** argv)
{
	testLetters();
	testText();
	testParty();
	testPlainParty();
	testNatures();
	testSaveKey();
	testBattler();
	testLayouts();
	testDetect();
	testProfiles();
	testTables();
	testLearnsets();
	testMapGroups();
	testWild();
	testLz77();
	testHoennMap();
	testKantoMap();
	testReplies();
	testRounds();
	testDoubles();
	testOldFoe();
	testSafari();
	testBoxed();
	testHere();
	testFile(argc > 1 ? argv[1] : "");
	testCfru();
	testUnbound();
	return report("pokemon-test");
}
