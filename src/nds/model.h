#pragma once
// banana-ui: the DS Pokémon companion's data model (docs/superpowers/specs/2026-11-02-nds-pokemon-companion-design.md).
// The contract between the workstreams: the ROM reader (rom.*) fills RomData from the player's own ROM, the RAM
// reader (ram.*) fills Live from the running game through CompLink, the logic (logic.*) works out Advice from both
// plus the guide data (guide.* reading /usr/share/banana/companions/nds-pokemon/<game>.json), and the pages (pages.*)
// draw them. Nothing of the games is in BananaOS: every name, number, sprite and text below is read at run time.
//
// The idea of a live companion on a handheld is PokeDaisy's (https://github.com/lidor30/pokedaisy, Lidor Itzhari).
// Change this file only with the coordinator: four workstreams compile against it.
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace banana::nds
{
	// ---- the games -------------------------------------------------------------------------------------------
	enum class Gen { III, IV, V };	// (III: the GBA games, through ui/src/gba/: the same pages and logic, 2026-11-03)
	enum class GameId { DIAMOND, PEARL, PLATINUM, HEARTGOLD, SOULSILVER, BLACK, WHITE, BLACK2, WHITE2,
		RUBY, SAPPHIRE, EMERALD, FIRERED, LEAFGREEN, HACK, NONE };	// (HACK: a GBA ROM hack, Game::hack says which)	// (the GBA ones last: ids are kept in caches)
	inline bool isDp(GameId id) { return id == GameId::DIAMOND || id == GameId::PEARL; }
	inline bool isHgss(GameId id) { return id == GameId::HEARTGOLD || id == GameId::SOULSILVER; }
	inline bool isB2w2(GameId id) { return id == GameId::BLACK2 || id == GameId::WHITE2; }
	struct Game
	{
		GameId id = GameId::NONE;
		Gen gen = Gen::IV;
		std::string code;		// the header's game code (DS 0x0C, GBA 0xAC; 4 letters: CPUE, IPKE, IREO, BPEE ...)
		std::string title;		// English name for the companion's header ("Platinum")
		uint8_t revision = 0;	// header 0x1E
		bool dsiEnhanced = false;
		int dexSize = 493;		// 386 (Gen III), 493 (Gen IV), 649 (Gen V); a ROM hack's own
		bool modern = false;	// Generation VI's type chart (a ROM hack with Fairy): useModernTypeChart
		std::string hack;		// a GBA ROM hack (GameId::HACK): its key, the guide's file name ("glazed")
		std::string romHash;	// cache key (the ROM's SHA-1 of the header + ARM9, cheap and unique)
	};
	// the game in a ROM header (the first 0x200 bytes); NONE: not one of the nine
	Game detectGame(const uint8_t* header, size_t n);
	// a header detectGame doesn't know that may still be a game the ROM reader reads: HeartGold or SoulSilver in a language
	// not checked here, which an hg-engine ROM hack is built on (Origin HeartGold: the Japanese; rom.cpp hgEngine)
	bool maybeRomHack(const uint8_t* header, size_t n);

	// ---- types and moves -------------------------------------------------------------------------------------
	enum Type : uint8_t { NORMAL, FIGHTING, FLYING, POISON, GROUND, ROCK, BUG, GHOST, STEEL, FIRE, WATER, GRASS,
		ELECTRIC, PSYCHIC, ICE, DRAGON, DARK, FAIRY, NUM_TYPES, NO_TYPE = 255 };	// (the DS games' order: no ??? type here;
	// FAIRY only in GBA ROM hacks with Generation VI's chart: 2026-11-03)
	// the type chart in use: off (the default) the DS games' and the GBA games'; on Generation VI's (Fairy; Steel no
	// longer resists Ghost and Dark), for the ROM hacks that have it. Set when a game's data is read (one game at a time)
	void useModernTypeChart(bool on);
	int numTypes();		// the types in the chart in use: 17, or 18 with Fairy
	const char* typeName(Type t);	// (English, drawn through the menu's translations; "" for NO_TYPE)
	int effectiveness(Type atk, Type def1, Type def2);	// in quarters: 0, 1, 2, 4, 8, 16
	enum class MoveCategory : uint8_t { PHYSICAL, SPECIAL, STATUS };
	// whom a move hits: one (or itself), both foes, everyone else on the field
	enum class Reach : uint8_t { ONE, FOES, ALL };
	struct MoveData { std::string name; Type type = NORMAL; MoveCategory cat = MoveCategory::STATUS; uint8_t power = 0,
		accuracy = 0, pp = 0, priority = 0; uint16_t effect = 0; uint8_t effectChance = 0; std::string description;
		Reach reach = Reach::ONE; };

	// ---- species (the ROM's personal data, names, learnsets, evolutions, Pokédex) -----------------------------
	struct Evolution { uint16_t method = 0, param = 0, into = 0; std::string how; };	// how: our words, from method+param
	struct LevelMove { uint8_t level = 0; uint16_t move = 0; };
	struct Species
	{
		std::string name, category, dexText;	// category: "Flame" (ROM text); dexText in the game's language
		Type types[2] = { NORMAL, NORMAL };
		uint8_t base[6] = {};				// HP, Atk, Def, Speed, SpA, SpD (personal data order)
		uint16_t abilities[3] = {};			// [2]: Gen V hidden ability (0 none)
		uint8_t catchRate = 0, growth = 0, genderRatio = 0, baseFriendship = 0;
		uint8_t evYield[6] = {};
		uint16_t baseExp = 0, height = 0, weight = 0;
		std::vector<Evolution> evolutions;
		std::vector<LevelMove> learnset;
		std::vector<uint16_t> tms;			// TM/HM numbers it can learn (1-based; HMs after the TMs)
		uint16_t formsAt = 0; uint8_t formCount = 1;	// RomData::species index of form 1 (forms 1..count-1 follow)
	};
	// a sprite: indexed frames + a normal and a shiny palette (BGR555 -> 0xRRGGBB), and the animation (Gen V: the
	// game's own NANR sequence; Gen IV: its two frames alternating)
	struct Sprite
	{
		int w = 0, h = 0;
		std::vector<std::vector<uint8_t>> frames;	// 8-bit indices, w*h each (0 = transparent)
		std::array<uint32_t, 16> normal{}, shiny{};
		struct Step { uint16_t frame = 0, ms = 0; };
		std::vector<Step> anim;						// empty: a still picture (frames[0])
	};

	// ---- places, encounters, trainers, items --------------------------------------------------------------
	enum class TimeOfDay : uint8_t { ANY, MORNING, DAY, NIGHT };
	enum class EncounterKind : uint8_t { GRASS, SURF, OLD_ROD, GOOD_ROD, SUPER_ROD, ROCK_SMASH, HEADBUTT, SWARM,
		RADAR, DUAL_SLOT, SEASON, GROTTO, SPECIAL,
		DARK_GRASS, SHAKING_GRASS, RIPPLE_SURF, RIPPLE_FISH,	// Gen V
		HOENN_SOUND, SINNOH_SOUND, NIGHT_FISH };				// HGSS (the radio's sounds, fishing at night)
	struct Encounter { uint16_t species = 0; uint8_t minLevel = 0, maxLevel = 0, percent = 0; EncounterKind kind =
		EncounterKind::GRASS; TimeOfDay time = TimeOfDay::ANY; uint8_t season = 0xff; uint8_t form = 0;
		// DUAL_SLOT: the GBA game in slot 2 (1 Ruby 2 Sapphire 3 Emerald 4 FireRed 5 LeafGreen); SWARM: 0 grass 1 surf
		// 2 fishing; HEADBUTT: the tree kind
		uint8_t condition = 0;
		bool operator==(const Encounter& e) const { return species == e.species && minLevel == e.minLevel && maxLevel == e.maxLevel && percent == e.percent &&
			kind == e.kind && time == e.time && season == e.season && form == e.form && condition == e.condition; } };
	// where a zone is on a region map (the Map page, 2026-11-03): its rectangle in the map picture's pixels, and the
	// zone's own size in tiles, so Live::mapX/mapY puts the marker inside it (a route several squares long). map -1: not
	// on any region map (a cave the map doesn't show).
	// Live::mapX/mapY are the overworld's own tile coordinates, not the zone's: the DS games lay their towns and routes
	// out on one big grid (the "main matrix", 32 x 32 tiles a square) and the player's x/z count from that grid's corner.
	// So tileX/tileY is the zone's top-left tile on that grid and tilesW/tilesH its size there: the marker is at
	// x + (mapX - tileX + 0.5) * w / tilesW (clamped to the rectangle), the same for y (townmap.h marker()).
	// tilesW 0: the zone isn't on the grid (a house, a Pokémon Center, a cave: mapX/mapY count from its own corner):
	// the marker goes in the rectangle's middle (it is the town's or the place's the zone belongs to)
	struct MapSpot { int16_t map = -1; float x = 0, y = 0, w = 0, h = 0; uint16_t tilesW = 0, tilesH = 0;
		uint16_t tileX = 0, tileY = 0; };
	enum class Ground : uint8_t { OPEN, CAVE, UNDERWATER, INDOOR };	// (what the Dusk and the Dive Ball ask of a place;
																	// INDOOR: Gen V's, where no night falls)
	struct Location { uint16_t id = 0; std::string name; std::vector<Encounter> encounters; MapSpot spot; Ground ground = Ground::OPEN; };	// by map / zone id
	// a game's own region map (the town map), read from its ROM: the picture, and the places on it as a grid of cells
	// (a tap names one; the player's place is lit). rgba empty: the cells are drawn as squares instead
	struct RegionMap
	{
		std::string name;						// "Hoenn", "Kanto", "Sevii Islands" ...
		int w = 0, h = 0;						// the picture (px)
		std::vector<uint32_t> rgba;				// 0xAARRGGBB, w * h
		int cellX = 0, cellY = 0, cell = 8;		// where the grid's cell 0,0 is on the picture, a cell's size (px)
		int gridW = 0, gridH = 0;
		std::vector<uint16_t> cells;			// gridW * gridH: a place's name id (RomData::locationNames), 0xFFFF none
	};
	struct TrainerMon { uint16_t species = 0, item = 0; uint8_t level = 0; uint16_t moves[4] = {}; };
	struct Trainer { uint16_t id = 0; std::string cls, name; std::vector<TrainerMon> team; bool doubleBattle = false; };
	struct ItemData { std::string name, description; uint8_t pocket = 0; uint16_t price = 0; };

	// everything read from the ROM (the ROM reader's product; decoded once and cached on the card by romHash)
	struct RomData
	{
		Game game;
		std::vector<Species> species;			// index = national dex number (0 = none); forms after dexSize
		std::vector<MoveData> moves;
		std::vector<std::string> abilities, natures;
		std::vector<std::string> abilityText;
		std::vector<ItemData> items;
		std::vector<std::string> locationNames;	// by met-location / map name id
		std::map<uint16_t, Location> zones;		// by the game's zone/map id (encounters)
		std::map<uint16_t, Trainer> trainers;
		std::vector<uint16_t> tmMoves;			// TM/HM number-1 -> move
		// the region's own Pokédex: its species in its order, the first one numbered regionalFirst (Unova's Victini is 0).
		// Empty: this game's isn't known, only the national one is shown
		std::vector<uint16_t> regional;
		uint8_t regionalFirst = 1;
		std::string region;						// "Sinnoh"
		// regional from each species' number in it (of[species]; a number over last: not in it). False, and nothing set,
		// when a number from first to last is missing or there twice: no such table then
		bool setRegional(const char* name, const std::vector<uint16_t>& of, int first, int last);
		std::vector<RegionMap> regionMaps;		// the game's town map(s); zones[...].spot places them (empty: no Map page)
		// sprites on demand (decoding all is slow): species, female, shiny-agnostic (the palettes are in Sprite)
		virtual std::shared_ptr<const Sprite> sprite(uint16_t species, bool female = false, uint8_t form = 0) const = 0;
		virtual ~RomData() = default;
	};

	// the zones with wild Pokémon at a point of a town map (its picture's px): those named by the map's square there (a cave
	// is a zone a floor), then those of the caves and buildings whose spot is there. Two of a name with the same ones count
	// once. Maps of one name are one drawn in layers (FireRed's places and dungeons). place: what the square is named
	std::vector<uint16_t> wildZones(const RomData& rom, int map, float x, float y, std::string* place = nullptr);

	// ---- live state (the RAM reader's product, refreshed a few times a second) --------------------------------
	struct Mon
	{
		uint32_t pid = 0;
		uint16_t species = 0, item = 0, ability = 0;
		uint8_t form = 0, level = 0, friendship = 0, pokerus = 0;
		std::string nick, otName;
		uint16_t otId = 0, otSecret = 0;
		uint32_t exp = 0;
		uint16_t hp = 0, maxHp = 0, stats[5] = {};	// Atk, Def, Speed, SpA, SpD
		uint8_t ivs[6] = {}, evs[6] = {};			// HP, Atk, Def, Speed, SpA, SpD
		uint16_t moves[4] = {};
		uint8_t pp[4] = {}, ppUps[4] = {};
		uint32_t status = 0;						// the games' status word (sleep turns, PSN, BRN, FRZ, PAR, TOX)
		uint16_t metLocation = 0; uint8_t metLevel = 0, ball = 0;
		bool egg = false, female = false;
		uint8_t nature = 0;							// Gen IV: pid % 25; Gen V: its own byte
		bool shiny() const;							// (pid, otId, otSecret)
		int hiddenPowerType() const, hiddenPowerPower() const;
	};
	struct Battler { Mon mon; Type types[2] = { NORMAL, NORMAL }; int8_t stages[8] = {}; bool present = false; };
	enum class BattleKind : uint8_t { NONE, WILD, TRAINER, DOUBLE_WILD, DOUBLE_TRAINER };
	struct Battle
	{
		BattleKind kind = BattleKind::NONE;
		Battler ours[2], foes[2];
		uint16_t trainerId = 0;					// the opponent (RomData::trainers), 0 wild
		std::vector<Mon> foeParty;				// a trainer's whole team as the game holds it
		uint32_t turn = 0;
		// (Gen III) in the Safari Zone: none of ours is there. The balls and the steps left, the wild one's catch and flee
		// factors, 0-20 (-1: not known), and the turns it still is angry (a rock) or eats (bait)
		struct Safari { bool on = false; int balls = -1, steps = -1, caught = -1, flee = -1, angry = 0, eating = 0; } safari;
	};
	// the bag's pockets in Live::bag below (the same keys for both generations; Gen V keeps its Poké Balls among the items)
	enum Pocket : uint8_t { POCKET_ITEMS, POCKET_MEDICINE, POCKET_BALLS, POCKET_TMS, POCKET_BERRIES, POCKET_MAIL,
		POCKET_BATTLE, POCKET_KEY };

	struct BagItem { uint16_t item = 0, count = 0; };
	struct Roamer { uint16_t species = 0, zone = 0; uint8_t level = 0; uint16_t hp = 0; bool active = false; };
	struct Live
	{
		bool valid = false;						// the game recognised and the reads checked (checksums)
		std::string trainerName; uint16_t tid = 0, sid = 0;
		int gender = -1;			// the player's: 0 a boy, 1 a girl (-1: not known; only the GBA reader tells)
		bool trainerKnown = true;	// false: tid/sid not read yet (the GBA reader has the party before the save)
		std::vector<Mon> party;
		Battle battle;
		uint16_t zone = 0, mapX = 0, mapY = 0;	// where the player is
		uint32_t money = 0, playSeconds = 0;
		uint16_t badges = 0;					// bits
		std::vector<uint8_t> dexSeen, dexCaught;	// bit sets by national number
		std::map<uint8_t, std::vector<BagItem>> bag;	// pocket -> items
		std::vector<Roamer> roamers;
		std::vector<Mon> daycare; uint32_t eggSteps = 0;
		std::vector<Mon> otherDaycare;			// (FireRed and LeafGreen's on Route 5: one Pokémon, no egg)
		TimeOfDay timeOfDay = TimeOfDay::DAY; uint8_t season = 0, weekday = 0;
		uint16_t repelSteps = 0;
		std::vector<uint8_t> flags;				// story/event flags (for the guide's progress), as the game keeps them
		// the trainers beaten, by the ROM's trainer id (bit n of byte n / 8; empty: not known): a milestone's foe beaten
		// is that milestone done (the GBA games' save keeps one flag a trainer)
		std::vector<uint8_t> trainersBeaten;
		bool champion = false;					// the League won (the GBA games: their game clear flag; false too when not known)
	};
	// the same but for what every second and every step changes, and only one page shows (Pages::setData): the play time
	// (the Log), where on its map the player stands (the Map) and what sameSteps compares (Here)
	bool sameButClockAndPlace(const Live& a, const Live& b);
	// the same Repel, egg and Day Care: their steps, and the experience the Pokémon there gain with each
	bool sameSteps(const Live& a, const Live& b);

	// ---- guide data (ours, per game: /usr/share/banana/companions/nds-pokemon/<game>.json) ----------------------
	enum class Quality : uint8_t { LIVE_VERIFIED, REFERENCE_ONLY };
	// (guide.h loads these from the per-game JSON; the schema is in tools/companions/nds-validate.py and docs/COMPANIONS.md.
	// "zones" are the game's own map/zone ids: where a file only names a place, the loader looks the id up by that name
	// in the ROM's location names (guide.h: GuideResolver); the names that found no id are in GuideData::unresolved)
	struct GuideStep { std::string id, title, text; std::vector<uint16_t> zones; std::string doneWhen; Quality q = Quality::REFERENCE_ONLY;
		std::string stage, source; std::vector<std::string> places; };	// stage: the Milestone id it is shown during
	struct Milestone { std::string id, name, place; std::vector<uint16_t> trainerIds; Type theme = NO_TYPE;
		std::string doneWhen; std::vector<uint16_t> reachableZones; Quality q = Quality::REFERENCE_ONLY;		// gyms, E4, rivals, champion
		std::string kind;				// gym rival team elite4 champion postgame legendary story
		std::string leader, tips, badgeNote, source;
		int levelCap = 0;				// the highest level on the foe's side
		int badge = 0;					// done_when "badge:N": the Nth badge bit (0 = not a badge milestone)
		std::vector<uint16_t> doneFlags;	// the game's own flags for this one (all set: done), as its foe beaten
		std::string foeName, foeClass; int foeAceLevel = 0;		// how the trainer is found in the ROM (when no trainerIds)
		std::vector<uint16_t> placeZones;			// the milestone's own place
		std::vector<std::string> reachablePlaces; };	// the same reachable set as names (zones the ROM had no id for too)
	struct Secret { std::string id, text; uint16_t zone = 0; int x = -1, y = -1; std::string condition; Quality q = Quality::REFERENCE_ONLY;
		std::string kind, place, source; std::vector<uint16_t> zones;
		std::string grid = "map"; };		// x/y on the place's own map grid ("map") or the overworld's global tile grid ("world")
	struct GuideNote { std::string id, kind, title, text, place, source; std::vector<uint16_t> species, zones; Quality q = Quality::REFERENCE_ONLY; };
	struct GuideData
	{
		std::vector<Milestone> milestones;		// in story order
		std::vector<GuideStep> steps;
		std::vector<Secret> secrets;			// hidden items, events, tips tied to a place
		std::map<uint16_t, std::string> evolutionNotes;	// species -> how to get it in this game (trades, items, places)
		std::vector<GuideNote> notes;			// version exclusives, roamers, grottos, gifts, legendaries, trades
		std::vector<std::string> sources;
		std::string game, title; int revision = 0;
		std::vector<std::string> unresolved;	// place names the ROM gave no zone id for
	};

	// ---- the journey log and challenge mode (the logic's product, kept per game + trainer on the card) ----------
	enum class LogKind : uint8_t { CATCH, EVOLVE, BADGE, FIRST, LOST, HATCH, NOTE, GIFT };	// (GIFT: received, not caught)
	struct LogEntry { LogKind kind = LogKind::NOTE; uint32_t playSeconds = 0; int64_t when = 0;	// unix s, 0 unknown
		uint16_t species = 0, zone = 0; std::string text; };								// text: our words, names filled
	struct RouteRecord { uint16_t zone = 0, species = 0; enum Outcome : uint8_t { OPEN, CAUGHT, MISSED } outcome = OPEN; };
	struct Journey { std::vector<LogEntry> log; bool challenge = false; std::vector<RouteRecord> routes;	// log: oldest first
		std::vector<Mon> lost;
		// how many times the game was reset to the save at play time resetAt (a hunt for a shiny: its counter)
		int resets = 0; uint32_t resetAt = 0; };
	// challenge mode's "route": two zones are one area when they are the same zone or carry the same place name (a cave's
	// floors, a route's maps: Gen III keeps Granite Cave 1F/B1F/B2F as maps of one section, the DS games Mt. Coronet's
	// floors as zones of one name) - one first encounter for the whole area, as a Nuzlocke counts it
	bool sameArea(const RomData* rom, uint16_t a, uint16_t b);

	// ---- advice (the logic's product, for the pages and the badge) --------------------------------------------
	// type: what it hits as (Hidden Power's own); damages: false for one that only does something else
	struct MoveVerdict { uint16_t move = 0; Type type = NO_TYPE; bool damages = false; int quarters = 4; float dmgLo = 0, dmgHi = 0; bool best = false;
		bool movesFirst = false; std::string note; };
	// a party member as the one to switch to: its best move against a foe, and the most a foe's known move does to it
	// (both in % of the whole HP)
	struct SwitchVerdict { int party = 0, foe = 0; uint16_t move = 0; Type type = NO_TYPE; int quarters = 4;
		float dmgLo = 0, dmgHi = 0; uint16_t theirMove = 0; float takesLo = 0, takesHi = 0;
		bool mayFall = false, faster = false, best = false;
		// it, or the foe, has a move whose damage isn't known (with no other: nothing can be said)
		bool unsure = false, theirsUnsure = false; };
	struct CatchChance { uint16_t ball = 0; float percent = 0; std::string tip; };
	struct ScorePart { std::string name; int score = 0, max = 25; std::vector<std::string> why; };
	struct CatchSuggestion { uint16_t species = 0; uint16_t zone = 0; TimeOfDay time = TimeOfDay::ANY;
		std::string where, why; float value = 0; };
	struct Notice { std::string id, page, title, text; };	// a badge item; id stays the same for the same thing
	struct Advice
	{
		std::vector<MoveVerdict> moves[2][2];	// ours on the field (Battle::ours), its moves against each foe
		std::vector<SwitchVerdict> switches;	// the party's others who can fight, in its order
		std::vector<CatchChance> catching;		// wild battles: every ball in the bag, the best first
		int catchFoe = 0;						// whose chances they are (Battle::foes)
		std::string catchHint;					// what would raise them, or keeps a ball from being thrown
		float safariCatch = -1, safariFlee = -1;	// the Safari Zone: one ball's chance, and that it runs after a turn (%; -1 not known)
		int teamScore = 0; std::vector<ScorePart> scoreParts;
		const Milestone* next = nullptr; std::vector<std::string> nextProblems;
		std::vector<bool> done;					// the guide's milestones, by their place in it: done
		std::vector<CatchSuggestion> catchNow;
		std::vector<std::pair<uint16_t, std::string>> tmPlan;	// TM item -> who and what gap
		std::vector<Notice> notices;			// unseen ones raise the badge
	};
}
