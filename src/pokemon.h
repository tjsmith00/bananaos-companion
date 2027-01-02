#pragma once
// banana-ui: the Pokémon companion's reader (Settings > Other systems > Second screen > Pokémon companion). While a Game
// Boy Advance Pokémon game plays in RetroArch on one panel, this reads it: the game and its tables from the ROM, the
// party, the battle and the save's data from its memory. The other panel shows them in the DS companion's pages
// (gba/host.h turns them into the pages' data).
//
// The idea is PokeDaisy's (https://github.com/lidor30/pokedaisy, by Lidor Itzhari): a live companion for the Pokémon
// games on a handheld's second screen. None of its code is here (it is GPL-3.0, Banana MIT): the layouts below are
// from the games' public documentation and decompilations.
//
// Where it comes from:
//  - the game: the ROM header's code (0xAC: AXVE Ruby, AXPE Sapphire, BPEE Emerald, BPRE FireRed, BPGE LeafGreen; the
//    English releases, whose RAM addresses below are the decompilations' symbol files: pret/pokeruby, pokeemerald,
//    pokefirered). Another game, or another language, shows nothing: the panel is as before. ROM hacks keep their base
//    game's code: a FireRed one built on CFRU (Skeli's Complete Fire Red Upgrade: Pokémon Unbound and many others) is
//    told apart by its tables (more than 412 species, the Fairy type in the base stats) and read with them. A game
//    is a GameProfile (its addresses, its save's and its Pokémon's layouts); a hack that moves its base game's RAM
//    gets one of its own, told by the ROM's CRC-32. What a game has beyond its base game is RomTables::Features.
//  - names, types, move data: read from the player's own ROM file once at the start: through the pointers in the
//    games' own ROM header at 0x100 (Emerald, FireRed, LeafGreen and the hacks built on them, which keep those pointers
//    up to date when they move a table), else found by their shape (Ruby, Sapphire). Nothing of the games is in
//    Banana.
//  - the party and the battle: RetroArch's READ_CORE_MEMORY command (the core's memory map: mGBA and gpSP both give
//    EWRAM 0x02000000 and IWRAM 0x03000000), sent on its stdin with the game panel's commands and answered on its
//    stdout (run-retroarch sends that to a pipe when BANANA_RA_OUT is set), four times a second. Not the UDP network
//    command interface: that listens on every address, Wi-Fi too.
// Data layouts: Bulbapedia's "Pokémon data structure (Generation III)" and "Character encoding (Generation III)".
#include "rombytes.h"
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace banana::pkmn
{
	enum { NORMAL, FIGHTING, FLYING, POISON, GROUND, ROCK, BUG, GHOST, STEEL, MYSTERY, FIRE, WATER, GRASS, ELECTRIC,
		PSYCHIC, ICE, DRAGON, DARK, FAIRY = 23, NUM_TYPES };	// (CFRU: Fairy at 23, 18-22 unused)

	// how a game keeps a Pokémon in RAM. A party slot: 100 bytes, encrypted with the personality and trainer ID, its
	// four parts in one of 24 orders (the games'), or plain (CFRU's byte replacements take the encryption and the
	// shuffle out: Pokémon Unbound...), or either (not known yet)
	enum class MonCoding { ENCRYPTED, PLAIN, EITHER };
	// the battle's own copy of a battler (BattlePokemon: not encrypted), where each field is (the games': 0x58 bytes)
	struct BattlerLayout
	{
		int size = 0x58;
		int moves = 0x0c, types = 0x21, pp = 0x24, hp = 0x28, level = 0x2a, maxHp = 0x2c, item = 0x2e, nick = 0x30;
		int ppBonuses = 0x3b, exp = 0x44, pid = 0x48, status = 0x4c;
		int ability = 0x20;						// (a byte; a build's own decoder may read more)
		int stages = 0x18;						// (eight bytes: HP's, never used, then Attack, Defense, Speed, Sp. Atk, Sp. Def, accuracy, evasion)
		int stats = 0x02, ivs = 0x14;			// (Attack, Defense, Speed, Sp. Atk, Sp. Def; the IV word as a party slot's)
		int eggByte = 0x17, eggBit = 0x40;		// (the IV word's egg bit)
		// a build's own decoder (gba/expansion.cpp: pokeemerald-expansion), used instead of the fields above when set
		std::function<bool(const uint8_t* p, struct Mon& m, int maxSpecies)> decode;
	};
	struct MonLayout
	{
		int size = 100;							// a party slot's bytes
		MonCoding coding = MonCoding::ENCRYPTED;
		uint16_t speciesMask = 0xffff;			// the species' bits in its halfword (a hack may pack more in beside it)
		BattlerLayout battler;
		std::function<bool(const uint8_t* p, struct Mon& m)> decode;	// (a build's own, as BattlerLayout::decode)
	};

	// the base game a game is (or a hack is built on): the save's layout and the region
	enum Family { RUBY_SAPPHIRE, EMERALD, FIRERED };
	// where the save keeps the bag, the money and the flags (SaveBlock1), and the key its item counts and money are
	// XORed with and the Pokédex (SaveBlock2; Ruby and Sapphire have no key)
	struct SaveLayout
	{
		// (the flags in SaveBlock1 and how many bytes of them are read; in them FLAG_BADGE01_GET and FLAG_SYS_GAME_CLEAR)
		uint32_t flags; int flagBytes, badge0, clear; uint32_t money, key;
		uint32_t pocket[5]; int count[5];		// Items, Key Items, Poké Balls, TMs & HMs, Berries
		uint32_t dexOwned = 0x28;				// owned[52], then seen[52]
		// (pokeemerald-expansion builds) the player's position in SaveBlock1 (then the map's group and number at + 4), and
		// the Pokédex there: seen[dexBytes], then caught[dexBytes] at dexSb1 (0: SaveBlock2's at dexOwned)
		uint32_t pos = 0, dexSb1 = 0; int dexBytes = 0;
		int trainers = 864;						// how many trainer flags (from TRAINER_FLAGS_START, 0x500)
		// what the Here page shows, in SaveBlock1 (0: not known where). The Repel's steps left (a script variable, u16).
		// The Day Care: two boxed Pokémon, each with its letter and the steps it took there (dayCareMon bytes a Pokémon,
		// the steps its last four; Ruby and Sapphire: 80, the steps after both letters), then the egg's step count at
		// dayCareEgg. FireRed and LeafGreen's other one, on Route 5: one Pokémon, as the others. The roaming Pokémon
		uint32_t repel = 0, dayCare = 0; int dayCareMon = 140, dayCareEgg = 0;
		uint32_t route5 = 0, roamer = 0;
	};
	// the hours the game's morning, day and night start at (the night goes on past midnight, to the morning). Ruby,
	// Sapphire and Emerald: day from noon, night from midnight (what their day and night evolutions ask)
	struct DayHours { uint8_t morning = 12, day = 12, night = 24; };
	// where a Safari Zone battle's own numbers are in RAM (0: not known where). The balls left: a byte, the steps left two
	// bytes on. The battle's struct (gBattleStruct; fixed: at that address, else a pointer to it is there), and in it the
	// flee factor, the catch factor after it; FireRed and LeafGreen's turns of anger (a rock) and of eating (bait) before
	// them (moods)
	struct SafariAt { uint32_t balls = 0, battle = 0; bool fixed = false; int flee = 0; bool moods = false; };
	// a game, or one release of it: what the companion reads and where. Told by the header's code, and by the ROM's
	// CRC-32 for a profile that names one (a hack that keeps its base game's code but not its RAM: the one with the
	// CRC is preferred over the code's own)
	struct GameProfile
	{
		const char* code;		// the header's four letters
		const char* name;
		uint32_t crc;			// 0: any ROM with the code
		Family family;
		uint32_t partyCount, party, battleMons, battleFlags, mainFlags, enemyParty;	// RAM addresses
		bool fixedSave;			// the save blocks at sb1, sb2 (Ruby, Sapphire); else sb1 and sb2 hold pointers to them
		uint32_t sb1, sb2;
		SaveLayout save;
		MonLayout mon;
		uint32_t opponent = 0;	// the id of the trainer fought (RAM, u16; 0: not known where)
		uint32_t turn = 0;		// the battle's turns done (gBattleResults.battleTurnCounter, a byte; 0: not known where)
		uint32_t roamerAt = 0;	// the map the roaming Pokémon is on (RAM: its group, its number)
		uint32_t hour = 0;		// the game's own clock's hour (gLocalTime.hours, a byte; 0: none, or not known where)
		SafariAt safari;
		DayHours day;
	};
	// a ROM whose RAM and layouts its own code says (gba/expansion.cpp: pokeemerald-expansion builds, "RHHEXP" in the
	// header): the reader that makes its profile and tables from the whole ROM (false: not one, or not found)
	using OwnProfileReader = bool (*)(const uint8_t* rom, size_t n, std::shared_ptr<const struct GameProfile>& profile, struct RomTables& t);
	void setOwnProfileReader(OwnProfileReader f);
	bool hasOwnProfile(const uint8_t* rom, size_t n);	// (the header says so: wait for the reader)

	// the ROM's first bytes (0xB0 at least); crc: the whole ROM's CRC-32 when known (0 not)
	const GameProfile* detectGame(const uint8_t* rom, size_t n, uint32_t crc = 0);
	// the same in a list of one's own (tests)
	const GameProfile* detectGameIn(const GameProfile* list, size_t count, const uint8_t* rom, size_t n, uint32_t crc);
	// whether a profile for the ROM's code is told by its CRC-32 (else not worth reading the whole ROM for)
	bool crcMatters(const uint8_t* rom, size_t n);

	std::string decodeText(const uint8_t* p, size_t max);			// the games' Western character set, to UTF-8

	struct Mon
	{
		uint16_t species = 0, item = 0;
		std::string nick;
		uint8_t level = 0, ppBonuses = 0;
		uint16_t hp = 0, maxHp = 0;
		uint32_t status = 0;	// sleep turns (bits 0-2), poison 3, burn 4, freeze 5, paralysis 6, bad poison 7
		uint16_t moves[4] = {};
		uint8_t pp[4] = {};
		uint8_t types[2] = { 255, 255 };	// in a battle (the battle's own copy); else from the ROM's table
		bool egg = false;
		uint32_t pid = 0, exp = 0;			// personality (gender, with the species' ratio), experience points
		uint32_t otId = 0;					// a party member's original trainer: id | secret id << 16 (shininess)
		// a party member's (not a battler's): its stats (HP is maxHp), IVs and EVs, friendship, which of the species'
		// two abilities it has (1 the second)
		uint16_t stats[5] = {};				// Attack, Defense, Speed, Sp. Atk, Sp. Def (the games' order)
		uint8_t ivs[6] = {}, evs[6] = {};	// HP, Attack, Defense, Speed, Sp. Atk, Sp. Def
		uint8_t friendship = 0, abilitySlot = 0;
		uint16_t ability = 0;				// a battler's own, by the game's ids (a move can change it); 0 not read
		int8_t stages[8] = {};				// a battler's stat stages, -6 to 6 (BattlerLayout::stages' order)
		int nature() const { return (int)(pid % 25); }
	};
	// a party slot: false when empty, or when the checksum is wrong (a slot being written, a wrong address)
	bool decodeParty(const uint8_t* p, Mon& m, MonCoding coding = MonCoding::ENCRYPTED);
	bool decodeParty(const uint8_t* p, Mon& m, const MonLayout& layout);
	// one in a box or the Day Care (a party slot without its last 20 bytes: status, level, HP, stats). Its level isn't kept
	// there: 0, for the caller to work out from the experience
	bool decodeBoxed(const uint8_t* p, Mon& m, const MonLayout& layout);
	// one battler of the battle's own copy; species above maxSpecies: none
	// the save's key (gSaveBlock2.encryptionKey) from the words read at SaveBlock2+key (the key, then the words after it)
	// and the money's 8 bytes (the money, then the coins): the first word as the games keep it, else none when the money
	// is plain, else the first later word that makes the money (at most 999,999) and the coins (at most 9,999) possible.
	// pokeemerald-expansion builds move it: SoulGold 1.1.4 at +0xB4 (3000 read as 553,099,489 through +0xAC), Heart &
	// Soul's money plain (3000 read as 3,579,103,101) - both on the RG DS Plus 2026-11-04. The bag's counts use it too.
	uint32_t saveKey(const std::vector<uint8_t>& money, const std::vector<uint8_t>& keys);
	// the stat stages at p (0 to 12 there, 6 none): none when they can't be that (a battle not set up yet, another layout)
	void readStages(const uint8_t* p, Mon& m);
	bool decodeBattler(const uint8_t* p, Mon& m, int maxSpecies = 450, const BattlerLayout& layout = BattlerLayout());
	const char* natureName(int nature);		// English, by personality % 25 ("" out of range)

	struct RomTables
	{
		std::vector<std::string> species;	// by the games' species index (0: none)
		std::vector<std::string> moves;
		std::vector<std::array<uint8_t, 2>> speciesTypes;
		std::vector<uint8_t> genderRatio;	// by species, from the base stats (0x10)
		// what the game has beyond its base game's, which the pages and the reads follow (found in the ROM: a CFRU hack's
		// tables and patches)
		struct Features
		{
			bool modernTypes = false;			// the type chart since Generation VI, with Fairy
			bool ownDex = false;				// a Pokédex past the 386 national numbers
			bool plainMons = false;				// the Pokémon not encrypted (CFRU's patch to GetSubstruct and co.)
			uint32_t dexRam = 0;				// the Pokédex's seen flags (RAM, fixed; 0 the save's own), then caught
			int dexBytes = 0;					// each that many bytes
			uint32_t bagPockets = 0;			// the bag where gBagPockets (here) points, its counts not XORed (CFRU's
												// "Expanded Bag"; 0 the save's own)
			uint32_t hour = 0;					// the clock's hour (RAM; CFRU's own clock, which FireRed hasn't; 0 none)
			DayHours day;
			int fairyType = -1;					// the Fairy type's id (CFRU: 23; a hack that renamed ??? to FAIRY: 9); -1 none
		};
		Features has;
		// what the other pages need (empty: not found)
		int numSpecies = 412;				// the species table's length (with none at 0)
		std::vector<std::string> abilities;
		struct Item { std::string name; uint8_t pocket = 0; };
		std::vector<Item> items;
		std::vector<std::string> mapNames;	// by region map section (MAPSEC); "" none
		struct Grid { int w = 0, h = 0; std::vector<uint8_t> cells; };	// the region map: a MAPSEC a cell
		std::vector<Grid> grids;
		// the games' own region map pictures (pokemap.cpp), decoded once from the ROM: RGBA, with where the grid's cell
		// 0,0 is on it (8 pixels a cell); by grid: the picture it lies on (-1: none, the squares are drawn)
		struct MapImage { int w = 0, h = 0, cellX = 0, cellY = 0; std::vector<uint8_t> rgba; };
		std::vector<MapImage> mapImages;
		std::vector<int> gridImage;
		uint8_t mapsecNone = 0xff;
		std::vector<uint16_t> natDex;		// species -> national Pokédex number (0 none)
		long natDexAt = -1;					// (species 1's place in the ROM)
		std::vector<uint16_t> dexSpecies;	// national number -> species
		std::shared_ptr<const RomBytes> rom;	// the whole ROM, for the look-ups below
		uint32_t crc = 0;					// the whole ROM's CRC-32 (Companion::open works it out once; 0 not known)
		long dexEntries = -1, wildHeaders = -1;
		int dexStride = 32;
		// 0 male, 1 female, 2 neither (or not known)
		int gender(uint16_t species, uint32_t pid) const;
		std::string mapName(int mapsec) const;
		// the wild Pokémon of a map, by how they are met (0 grass, 1 water, 2 rock smash, 3 the old rod, 4 the good rod,
		// 5 the super rod): species, levels
		// and the chance in percent (the slots of one species added up)
		struct Wild { uint16_t species; uint8_t minLv, maxLv; int percent; };
		std::vector<Wild> wild(int group, int num, int method) const;
		bool layoutSize(uint32_t layoutPtr, int& w, int& h) const;	// a map layout's size (from the map header)
		// each map's region map section by group and number (findMapGroups; 255: not known)
		std::vector<std::vector<uint8_t>> mapsecs;
		std::vector<std::vector<long>> mapHeaders;	// (the same maps' headers in the ROM: their layout, so their size)
		long learnsets = -1;	// the level-up move lists (findLearnsets; -1 not found)
	};
	// the ROM's map groups (gMapGroups: a table of the groups' tables of map header pointers), found by their shape
	// and checked against every map the wild tables name: t.mapsecs (left empty when not found)
	void findMapGroups(RomTables& t, const uint8_t* rom, size_t n);
	// gLevelUpLearnsets: numSpecies pointers to lists of (move | level << 9), 0xffff at the end (Ruby, Sapphire,
	// Emerald, FireRed, LeafGreen and hacks that keep the format), found by their shape: t.learnsets
	void findLearnsets(RomTables& t, const uint8_t* rom, size_t n);
	// the ROM's tables; game: its profile (null: by the header's code)
	RomTables findTables(const uint8_t* rom, size_t n, const GameProfile* game = nullptr);

	// Emerald's own code points at its tables from literal pools, and a ROM hack patched from the English Emerald (the
	// Glazed releases) moves a table by changing those pointers, its code staying where it was. A table's offset as the
	// words at Emerald's places say: -1 unless every one of them holds the same ROM pointer (another game, a hack built
	// from the decompilation, whose code is elsewhere)
	enum class EmTable { NAT_DEX, WILD, LEARNSETS, DEX_ENTRIES, REGION_MAP, TM_COMPAT, TM_MOVES, EVOLUTIONS, TRAINERS,
		TRAINER_CLASSES, MOVE_DESC, TYPE_EFFECT, TYPE_NAMES, MAP_GROUPS, ABILITY_DESC, NATURE_NAMES };
	long emeraldTable(const uint8_t* rom, size_t n, EmTable t);

	// pokemap.cpp: the GBA BIOS's LZ77 (type 0x10) at rom[at]: false when it isn't one, runs past the end or decodes to
	// more than maxOut; used: the compressed bytes read
	bool lz77(const uint8_t* rom, size_t n, size_t at, std::vector<uint8_t>& out, size_t maxOut, size_t* used = nullptr);
	// the region map pictures for t.grids (gen: the game's Family)
	void findRegionMaps(RomTables& t, const uint8_t* rom, size_t n, int gen);

	// one line of RetroArch's stdout: true for a READ_CORE_MEMORY reply with data (an error reply: true, bytes empty)
	bool parseReply(const std::string& line, uint32_t& addr, std::vector<uint8_t>& bytes);

	// what the memory said (the last complete set of replies)
	struct Snapshot
	{
		bool seen = false;			// a reply with data has come
		bool unknownRelease = false;	// a release of the game the companion has no profile for (nothing read)
		std::string error;			// RetroArch's reply when it had none ("no memory map defined"...)
		std::vector<Mon> party;
		bool inBattle = false, doubles = false, trainerBattle = false;	// (trainer: gBattleTypeFlags' TRAINER bit)
		Mon lead;					// the player's battler (battler 0)
		Mon mate;					// the one beside it in a double battle (battler 2; species 0: none)
		uint16_t opponent = 0;		// the trainer fought, as the game last kept one (0 not known; a link battle leaves the last one's)
		std::vector<Mon> foes;		// battler 1 (and 3 in a double battle), still standing
		std::vector<Mon> foeParty;	// the other side's party (its count and who has fainted)
		int turn = -1;				// the battle's turns done (-1 not known)
		// a Safari Zone battle (gBattleTypeFlags' SAFARI bit: no Pokémon of the player's in it). What is left of the balls
		// and the steps, and the wild one's factors, 0-20 (-1 not read); how many turns it stays angry, or eats
		struct Safari { bool on = false; int balls = -1, steps = -1, flee = -1, caught = -1, angry = 0, eating = 0; } safari;
		// the save's own data (read while wantExt is on: the pages want it from the start)
		bool ext = false;
		std::string player;
		int gender = -1;				// 0 a boy, 1 a girl (SaveBlock2 0x08; -1 not read)
		int tid = -1, sid = -1;			// the player's trainer id and secret id (SaveBlock2 0x0A; -1 not read)
		long playSeconds = -1;			// play time (SaveBlock2 0x0E: hours u16, minutes, seconds)
		int group = -1, num = -1, x = 0, y = 0;	// where the player is
		long money = -1;
		struct Slot { uint16_t item, count; };
		std::vector<Slot> pockets[5];	// Items, Key Items, Poké Balls, TMs & HMs, Berries
		bool bag = false;
		std::vector<uint8_t> dexOwned, dexSeen;	// the Pokédex: a bit a national number (from 1)
		int badges = -1;				// the eight badges' bits (-1 not read)
		// the trainers beaten: the save's trainer flags (TRAINER_FLAGS_START 0x500 + the trainer's id, the battle's
		// opponent id), bit n of byte n / 8 for trainer n (empty: not read)
		std::vector<uint8_t> trainersBeaten;
		// the save's flags as the game keeps them, but for a map's own temporary ones (0x00-0x1F: none set here); empty:
		// not read. And the League won (the game clear flag, set at the first Hall of Fame)
		std::vector<uint8_t> flags;
		bool champion = false;
		// what else the Here page shows: the Repel's steps left, the Pokémon in the Day Care (their experience with the
		// steps taken there; no level: it isn't kept) and the egg's step count, the roaming Pokémon and its map, and the
		// time of day by the game's own clock
		int repel = 0;
		std::vector<Mon> dayCare, route5;		// (route5: FireRed and LeafGreen's other Day Care, for one, with no egg)
		int eggSteps = 0;
		struct Roamer { uint16_t species = 0, hp = 0; uint8_t level = 0, group = 0, num = 0; } roamer;	// (species 0: none about)
		enum class Time : uint8_t { UNKNOWN, MORNING, DAY, NIGHT } time = Time::UNKNOWN;
	};

	class Companion
	{
	public:
		// the game in rom (a .gba or a .zip with one): false, and nothing to do, when it isn't one the companion knows.
		// The ROM's tables are read on a thread.
		bool open(const std::string& rom);
		// whether open(rom) would take the game: its header only, nothing read on a thread (the menu's choice of the
		// Game Boy Advance line before the game starts, gbarun.h)
		static bool knows(const std::string& rom);
		void close();
		bool active() const { return info != nullptr; }
		const GameProfile* game() const { return info; }
		// the commands for RetroArch's stdin now ("" none): a set every 250 ms, the next once the last was answered
		// (RetroArch answers in its menu and paused too; asked again after 10 s without, never piling sets up)
		std::string requests(double nowMs);
		void feed(const char* data, size_t n);	// RetroArch's stdout
		bool takeChanged() { bool c = changed; changed = false; return c; }
		// counts the Snapshots that differed from the one before (a reader of its own: takeChanged is the panel's)
		uint64_t serial() const { return serialNo; }
		const Snapshot& snapshot() const { return snap; }
		std::shared_ptr<const RomTables> tables() const;	// null until read
		// (tests: the ROM's tables from memory)
		void setTables(RomTables t);
		void openWith(const GameProfile* g) { close(); info = g; }
		// the save's data (the place, the bag, the Pokédex, the badges) read with each set too (off: the party and the
		// battle alone)
		void wantExt(bool on) { ext = on; }
	private:
		const GameProfile* info = nullptr;
		bool byCrc = false;			// the profile told by the ROM's CRC-32: nothing read until it is (info till then: a guess)
		// (the tables, and the profile the whole ROM's CRC-32 tells, from the thread)
		struct Shared { std::mutex mu; std::shared_ptr<const RomTables> tables; const GameProfile* profile = nullptr; bool ready = false;
			std::shared_ptr<const GameProfile> own; };	// (own: a build's profile from its ROM, kept while it is used)
		std::shared_ptr<const GameProfile> owned;
		std::shared_ptr<Shared> sh;
		bool tablesSeen = false;
		double nextAt = 0, sentAt = 0, errorSince = -1;
		double heardAt = 0;			// when the set waited for last had an answer (or was sent)
		bool heard = false;			// (feed's, which has no clock: an answer since the last requests)
		int waiting = 0;			// replies still to come for the set sent
		bool wantBattle = false;	// the battle read in this set
		int oldFoes = 0;			// sets in a row a new battle still had the last one's foe
		std::string part;
		Snapshot snap, next;
		std::vector<uint8_t> count, party, flags, mainB, battle, enemy, foeIdB, turnB, hourB;
		std::vector<uint8_t> safariB, structB, factorB;
		uint32_t structUsed = 0, structSeen = 0;	// the battle's struct the set's read used, and where the last read said it is
		bool ext = false, wantSave = false;
		uint32_t bagPockets = 0;	// the set's bag read through gBagPockets, here (0 the save's)
		uint32_t bagSeen[5] = {}; int bagCap[5] = {};	// its pockets, as the last read of gBagPockets had them
		std::vector<uint8_t> bagPtrB, pocketB[5];
		int dexOwn = 0;				// the set's Pokédex read: the game's own flags in RAM, each that many bytes (0 the save's)
		uint32_t sbUsed[2] = {}, sbSeen[2] = {};	// the save blocks' addresses the set's reads used, and the latest read
		std::vector<uint8_t> sbp, sb1h, bagB, moneyB, keyB, dexB, flagB, nameB, repelB, careB, care5B, roamB, roamAtB;
		struct Want { uint32_t addr; int len; std::vector<uint8_t>* into; bool done; };
		std::vector<Want> wants;
		bool changed = false;
		uint64_t serialNo = 0;
		bool wentBack = false;		// the last reading's play time was before the one's before it
		void finish();
		void saveData(Snapshot& s);
		void safariData(Snapshot& s);
		void hereData(Snapshot& s);		// (saveData's: what the Here page shows)
		MonLayout monLayout() const;	// (the profile's, with what the tables say of the encryption)
	};
}
