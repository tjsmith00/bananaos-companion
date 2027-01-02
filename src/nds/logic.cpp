// banana-ui: the DS Pokémon companion's advice (logic.h).
#include "nds/logic.h"
#include "nds/rom.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>

namespace banana::nds
{
	// ---- ids (the same in Gen IV and V; checked against both games' own name tables) ------------------------------
	enum Ability : uint16_t { A_VOLT_ABSORB = 10, A_WATER_ABSORB = 11, A_FLASH_FIRE = 18, A_WONDER_GUARD = 25,
		A_LEVITATE = 26, A_LIGHTNINGROD = 31, A_HUGE_POWER = 37, A_THICK_FAT = 47,
		A_HUSTLE = 55, A_GUTS = 62, A_OVERGROW = 65, A_BLAZE = 66, A_TORRENT = 67, A_SWARM = 68, A_PURE_POWER = 74,
		A_MOTOR_DRIVE = 78, A_HEATPROOF = 85, A_DRY_SKIN = 87, A_ADAPTABILITY = 91, A_NORMALIZE = 96, A_TECHNICIAN = 101,
		A_MOLD_BREAKER = 104, A_TINTED_LENS = 110, A_FILTER = 111, A_SCRAPPY = 113, A_STORM_DRAIN = 114,
		A_SOLID_ROCK = 116, A_SAP_SIPPER = 157 };
	enum Item : uint16_t { I_MASTER = 1, I_ULTRA, I_GREAT, I_POKE, I_SAFARI, I_NET, I_DIVE, I_NEST, I_REPEAT, I_TIMER,
		I_LUXURY, I_PREMIER, I_DUSK, I_HEAL, I_QUICK, I_CHERISH, I_CHOICE_BAND = 220, I_SILVERPOWDER = 222,
		I_METAL_COAT = 233, I_LIGHT_BALL = 236, I_THICK_CLUB = 258, I_MUSCLE_BAND = 266, I_WISE_GLASSES = 267,
		I_EXPERT_BELT = 268, I_LIFE_ORB = 270, I_CHOICE_SCARF = 287, I_CHOICE_SPECS = 297, I_FAST = 492, I_LEVEL,
		I_LURE, I_HEAVY, I_LOVE, I_FRIEND, I_MOON, I_SPORT, I_PARK, I_DREAM = 576,
		I_BEAST = 1026, I_MOON_STONE = 81 };	// (I_BEAST: the decompilation hacks', 1000 on from their own number)

	// the type a held item powers up by 20 % (the type items 237..251 and the Plates 298..313), NO_TYPE for none
	static Type itemBoost(uint16_t it)
	{
		static const Type T237[] = { GROUND, ROCK, GRASS, DARK, FIGHTING, ELECTRIC, WATER, FLYING, POISON, ICE, GHOST,
			PSYCHIC, FIRE, DRAGON, NORMAL };		// Soft Sand .. Silk Scarf
		static const Type PLATE[] = { FIRE, WATER, ELECTRIC, GRASS, ICE, FIGHTING, POISON, GROUND, FLYING, PSYCHIC, BUG,
			ROCK, GHOST, DRAGON, DARK, STEEL };	// Flame Plate .. Iron Plate
		if (it >= 237 && it <= 251) return T237[it - 237];
		if (it >= 298 && it <= 313) return PLATE[it - 298];
		if (it == I_SILVERPOWDER) return BUG;
		if (it == I_METAL_COAT) return STEEL;
		return NO_TYPE;
	}

	static const Species* sp(const RomData& rom, uint16_t s) { return s && s < rom.species.size() ? &rom.species[s] : nullptr; }

	// ---- stats ------------------------------------------------------------------------------------------------------
	static int staged(int v, int stage)
	{
		stage = std::max(-6, std::min(6, stage));
		return stage >= 0 ? v * (2 + stage) / 2 : v * 2 / (2 - stage);
	}

	Fighter fighterOf(const Mon& m, const RomData& rom)
	{
		Fighter f;
		f.species = m.species; f.form = m.form; f.ability = m.ability; f.item = m.item; f.level = m.level ? m.level : 1;
		f.hp = m.hp; f.maxHp = m.maxHp ? m.maxHp : 1;
		for (int i = 0; i < 5; i++) f.stats[i] = m.stats[i];
		f.status = m.status;
		if (auto* s = sp(rom, speciesIndex(rom, m.species, m.form))) { f.types[0] = s->types[0]; f.types[1] = s->types[1] == s->types[0] ? NO_TYPE : s->types[1]; }
		return f;
	}
	Fighter fighterOf(const Battler& b, const RomData& rom)
	{
		Fighter f = fighterOf(b.mon, rom);
		for (int i = 0; i < 8; i++) f.stages[i] = b.stages[i];
		if (b.types[0] != NO_TYPE)
		{
			f.types[0] = b.types[0];
			f.types[1] = b.types[1] == b.types[0] ? NO_TYPE : b.types[1];
		}
		return f;
	}
	// ---- damage -------------------------------------------------------------------------------------------------
	// Gen V's multipliers in 4096ths, rounded half down
	static int mod5(int v, int m4096) { return (int)(((int64_t)v * m4096 + 2047) >> 12); }

	DamageRange damage(Gen g, const MoveData& mv, const Fighter& a, const Fighter& d, int spread, bool halfDefence)
	{
		DamageRange r;
		if (mv.cat == MoveCategory::STATUS || mv.power == 0) { r.note = "no damage"; r.quarters = 4; return r; }
		Type t = a.ability == A_NORMALIZE ? NORMAL : mv.type;
		const bool phys = mv.cat == MoveCategory::PHYSICAL;
		const bool breaker = a.ability == A_MOLD_BREAKER;
		const uint16_t dab = breaker ? 0 : d.ability;
		// type effectiveness (Scrappy: Normal and Fighting hit Ghost)
		auto eff1 = [&](Type dt) -> int
		{
			if (dt == NO_TYPE) return 4;
			if (a.ability == A_SCRAPPY && dt == GHOST && (t == NORMAL || t == FIGHTING)) return 4;
			return effectiveness(t, dt, NO_TYPE);
		};
		const int e1 = eff1(d.types[0]), e2 = d.types[1] != d.types[0] ? eff1(d.types[1]) : 4;
		r.quarters = e1 * e2 / 4;
		// immunities from abilities
		const bool immune = (t == GROUND && dab == A_LEVITATE) || (t == FIRE && dab == A_FLASH_FIRE) ||
			(t == WATER && (dab == A_WATER_ABSORB || dab == A_DRY_SKIN || (g == Gen::V && dab == A_STORM_DRAIN))) ||
			(t == ELECTRIC && (dab == A_VOLT_ABSORB || dab == A_MOTOR_DRIVE || (g == Gen::V && dab == A_LIGHTNINGROD))) ||
			(t == GRASS && g == Gen::V && dab == A_SAP_SIPPER) || (dab == A_WONDER_GUARD && r.quarters <= 4);
		if (immune) { r.quarters = 0; r.note = "its ability blocks it"; return r; }
		if (r.quarters == 0) { r.note = "no effect"; return r; }
		// power
		int power = mv.power;
		if (power <= 1) { r.note = "power varies"; return r; }
		if (a.ability == A_TECHNICIAN && power <= 60) power = power * 3 / 2;
		const bool pinch = a.hp * 3 <= a.maxHp;
		if (pinch && ((a.ability == A_OVERGROW && t == GRASS) || (a.ability == A_BLAZE && t == FIRE) ||
			(a.ability == A_TORRENT && t == WATER) || (a.ability == A_SWARM && t == BUG))) power = power * 3 / 2;
		if (itemBoost(a.item) == t) power = power * 12 / 10;
		if (a.item == I_MUSCLE_BAND && phys) power = power * 11 / 10;
		if (a.item == I_WISE_GLASSES && !phys) power = power * 11 / 10;
		if (dab == A_HEATPROOF && t == FIRE) power /= 2;
		if (dab == A_DRY_SKIN && t == FIRE) power = power * 5 / 4;
		// attack and defence with their stages
		int atk = phys ? a.stats[0] : a.stats[3], def = phys ? d.stats[1] : d.stats[4];
		atk = staged(atk, phys ? a.stages[1] : a.stages[4]);
		def = staged(def, phys ? d.stages[2] : d.stages[5]);
		if (phys && (a.ability == A_HUGE_POWER || a.ability == A_PURE_POWER)) atk *= 2;
		if (phys && a.ability == A_HUSTLE) atk = atk * 3 / 2;
		const bool statused = (a.status & 0xFF) != 0;
		if (phys && a.ability == A_GUTS && statused) atk = atk * 3 / 2;
		if (phys && a.item == I_CHOICE_BAND) atk = atk * 3 / 2;
		if (!phys && a.item == I_CHOICE_SPECS) atk = atk * 3 / 2;
		if (a.item == I_LIGHT_BALL && a.species == 25) atk *= 2;
		if (phys && a.item == I_THICK_CLUB && (a.species == 104 || a.species == 105)) atk *= 2;
		if (dab == A_THICK_FAT && (t == FIRE || t == ICE)) atk /= 2;
		atk = std::max(1, atk);
		if (halfDefence) def /= 2;
		def = std::max(1, def);
		const int lv = 2 * a.level / 5 + 2;
		int base = g != Gen::V ? (lv * power * atk / 50) / def : (lv * power * atk / def) / 50;
		const bool burn = phys && (a.status & 0x10) && a.ability != A_GUTS;
		if (g != Gen::V && burn) base /= 2;
		base = base * spread / 4;
		base += 2;
		r.stab = t == a.types[0] || t == a.types[1];
		const int stab4096 = r.stab ? (a.ability == A_ADAPTABILITY ? 8192 : 6144) : 4096;
		auto roll = [&](int rnd) -> int
		{
			int x = base * rnd / 100;
			if (g != Gen::V)
			{
				if (a.item == I_LIFE_ORB) x = x * 13 / 10;
				x = x * stab4096 / 4096;
				x = x * e1 / 4;
				x = x * e2 / 4;
				if (r.quarters > 4 && (dab == A_FILTER || dab == A_SOLID_ROCK)) x = x * 3 / 4;
				if (r.quarters > 4 && a.item == I_EXPERT_BELT) x = x * 6 / 5;
				if (r.quarters < 4 && a.ability == A_TINTED_LENS) x *= 2;
			}
			else
			{
				x = mod5(x, stab4096);
				x = x * r.quarters / 4;
				if (burn) x /= 2;
				int fin = 4096;
				if (r.quarters > 4 && (dab == A_FILTER || dab == A_SOLID_ROCK)) fin = fin * 3072 / 4096;
				if (r.quarters > 4 && a.item == I_EXPERT_BELT) fin = fin * 4915 / 4096;
				if (r.quarters < 4 && a.ability == A_TINTED_LENS) fin *= 2;
				if (a.item == I_LIFE_ORB) fin = fin * 5324 / 4096;
				x = mod5(x, fin);
			}
			return std::max(1, x);
		};
		r.lo = roll(85);
		r.hi = roll(100);
		return r;
	}

	// ---- moves whose power the game works out ------------------------------------------------------------------------
	enum class Rule : uint8_t { NONE, LEVEL, TWENTY, FORTY, PSYWAVE, HALF_HP, ENDEAVOR, OWN_HP, ONE_HIT, WEIGHT, HEAVIER, LOW_HP, FRIEND,
		NO_FRIEND, SLOWER, FASTER, FOE_HP, FOE_STAGES, OWN_STAGES, LAST_PP, HIDDEN, MAGNITUDE, PRESENT, FULL_HP, STATUSED, FOE_HALF, FOE_POISON,
		FOE_STATUS, FOE_PARALYSED, FOE_ASLEEP, NO_ITEM, EXPLODE };
	// by the number in the original games; a hack may have given it to another move: there by the name (letters only)
	static Rule ruleOf(const RomData& rom, uint16_t id)
	{
		struct Entry { uint16_t id; const char* name; Rule rule; };
		static const Entry ALL[] = {
			{ 12, "guillotine", Rule::ONE_HIT }, { 32, "horndrill", Rule::ONE_HIT }, { 90, "fissure", Rule::ONE_HIT },
			{ 329, "sheercold", Rule::ONE_HIT }, { 49, "sonicboom", Rule::TWENTY }, { 82, "dragonrage", Rule::FORTY },
			{ 69, "seismictoss", Rule::LEVEL }, { 101, "nightshade", Rule::LEVEL }, { 149, "psywave", Rule::PSYWAVE },
			{ 162, "superfang", Rule::HALF_HP }, { 0, "naturesmadness", Rule::HALF_HP }, { 0, "naturesmad", Rule::HALF_HP },
			{ 0, "ruination", Rule::HALF_HP }, { 283, "endeavor", Rule::ENDEAVOR }, { 515, "finalgambit", Rule::OWN_HP },
			{ 67, "lowkick", Rule::WEIGHT }, { 447, "grassknot", Rule::WEIGHT }, { 484, "heavyslam", Rule::HEAVIER },
			{ 535, "heatcrash", Rule::HEAVIER }, { 175, "flail", Rule::LOW_HP }, { 179, "reversal", Rule::LOW_HP },
			{ 216, "return", Rule::FRIEND }, { 0, "pikapapow", Rule::FRIEND }, { 0, "veeveevolley", Rule::FRIEND },
			{ 218, "frustration", Rule::NO_FRIEND }, { 360, "gyroball", Rule::SLOWER }, { 486, "electroball", Rule::FASTER },
			{ 378, "wringout", Rule::FOE_HP }, { 462, "crushgrip", Rule::FOE_HP }, { 0, "hardpress", Rule::FOE_HP },
			{ 386, "punishment", Rule::FOE_STAGES }, { 500, "storedpower", Rule::OWN_STAGES }, { 0, "powertrip", Rule::OWN_STAGES },
			{ 376, "trumpcard", Rule::LAST_PP }, { 237, "hiddenpower", Rule::HIDDEN }, { 222, "magnitude", Rule::MAGNITUDE },
			{ 217, "present", Rule::PRESENT }, { 284, "eruption", Rule::FULL_HP }, { 323, "waterspout", Rule::FULL_HP },
			{ 263, "facade", Rule::STATUSED }, { 362, "brine", Rule::FOE_HALF }, { 474, "venoshock", Rule::FOE_POISON },
			{ 506, "hex", Rule::FOE_STATUS }, { 265, "smellingsalts", Rule::FOE_PARALYSED }, { 358, "wakeupslap", Rule::FOE_ASLEEP },
			{ 512, "acrobatics", Rule::NO_ITEM }, { 120, "selfdestruct", Rule::EXPLODE }, { 153, "explosion", Rule::EXPLODE },
		};
		if (rom.game.hack.empty())
		{
			for (auto& e : ALL) if (e.id == id) return id ? e.rule : Rule::NONE;
			return Rule::NONE;
		}
		if (id >= rom.moves.size()) return Rule::NONE;
		std::string name;
		for (char c : rom.moves[id].name)
			if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) name += (char)(c | 0x20);
		for (auto& e : ALL) if (name == e.name) return e.rule;
		return Rule::NONE;
	}
	// the damage code of the GBA games themselves, which Glazed has as it was (Gaia's was written anew)
	static bool oldEngine(const RomData& rom)
	{
		return rom.game.gen == Gen::III && (!rom.game.modern || rom.game.hack.compare(0, 6, "glazed") == 0);
	}
	// in 0.1 kg (0: not known), with the two abilities of Gen V
	static int weightOf(const RomData& rom, const Fighter& f)
	{
		enum { HEAVY_METAL = 134, LIGHT_METAL = 135 };
		const Species* s = sp(rom, speciesIndex(rom, f.species, f.form));
		const int w = s ? s->weight : 0;
		return f.ability == HEAVY_METAL ? 2 * w : f.ability == LIGHT_METAL ? std::max(1, w / 2) * (w > 0) : w;
	}

	MoveUse moveUse(const RomData& rom, const Mon& m, int slot, int friendship, const Fighter& a, const Fighter& d)
	{
		const Gen g = rom.game.gen;
		MoveUse u;
		const uint16_t id = m.moves[slot];
		if (!id || id >= rom.moves.size()) return u;
		u.move = rom.moves[id];
		const Rule rule = ruleOf(rom, id);
		if (rule == Rule::NONE || u.move.cat == MoveCategory::STATUS) return u;
		// (the power said too, where it isn't the one the move is known by)
		auto power = [&](int p)
		{
			p = std::max(1, std::min(255, p));
			u.move.power = (uint8_t)std::max(2, p);	// (1 is "not known" to damage())
			u.note = "power " + std::to_string(p);
		};
		auto twice = [&](bool on) { if (on) power(2 * u.move.power); };
		auto fixed = [&](int lo, int hi) { u.fixedLo = std::max(0, lo); u.fixedHi = std::max(0, hi); };
		const int base = u.move.power;
		int boosts = 0;
		for (int i = 1; i < 8; i++) boosts += std::max<int>(0, (rule == Rule::OWN_STAGES ? a : d).stages[i]);
		switch (rule)
		{
		case Rule::LEVEL: fixed(a.level, a.level); break;
		case Rule::TWENTY: if (base <= 1) fixed(20, 20); break;	// (Glazed gave both an ordinary power)
		case Rule::FORTY: if (base <= 1) fixed(40, 40); break;
		case Rule::PSYWAVE: fixed(std::max(1, a.level / 2), a.level * 3 / 2); break;
		case Rule::HALF_HP: fixed(std::max(1, d.hp / 2), std::max(1, d.hp / 2)); break;
		case Rule::ENDEAVOR: if (d.hp > a.hp) fixed(d.hp - a.hp, d.hp - a.hp); else { fixed(0, 0); u.note = "fails: its HP is lower"; } break;
		case Rule::OWN_HP: fixed(a.hp, a.hp); u.faints = true; u.note = "it faints too"; break;
		case Rule::ONE_HIT:
		{
			const int STURDY = 5;
			fixed(0, 0);
			if (d.ability == STURDY && a.ability != A_MOLD_BREAKER) u.note = "its ability blocks it";
			else if (d.level > a.level) u.note = "fails: its level is higher";
			// (30 %, and one more for each level above; the newest hacks' Sheer Cold has its own)
			else u.note = rom.game.modern ? std::string("KO if it hits") : "KO, " + std::to_string(std::min(100, 30 + a.level - d.level)) + "% to hit";
			break;
		}
		case Rule::WEIGHT:
		{
			static const int STEP[5] = { 100, 250, 500, 1000, 2000 };
			const int w = weightOf(rom, d);
			if (!w) break;
			int i = 0;
			while (i < 5 && (g == Gen::IV ? w > STEP[i] : w >= STEP[i])) i++;	// (Gen IV's table has them the other way)
			power(20 * (i + 1));
			break;
		}
		case Rule::HEAVIER:
		{
			const int wa = weightOf(rom, a), wd = weightOf(rom, d);
			if (!wa || !wd) break;
			const int n = wa / wd;
			power(n >= 5 ? 120 : n == 4 ? 100 : n == 3 ? 80 : n == 2 ? 60 : 40);
			break;
		}
		case Rule::LOW_HP:
		{
			// (the HP bar's length: of 64 in Gen IV, of 48 before and after)
			static const int IV[5] = { 1, 5, 12, 21, 42 }, REST[5] = { 1, 4, 9, 16, 32 }, POWER[6] = { 200, 150, 100, 80, 40, 20 };
			const int bar = std::max(1, (g == Gen::IV ? 64 : 48) * a.hp / a.maxHp);
			int i = 0;
			while (i < 5 && bar > (g == Gen::IV ? IV : REST)[i]) i++;
			power(POWER[i]);
			break;
		}
		case Rule::FRIEND: if (friendship >= 0) power(friendship * 10 / 25); break;
		case Rule::NO_FRIEND: if (friendship >= 0) power((255 - friendship) * 10 / 25); break;
		case Rule::SLOWER: power(std::min(150, 1 + 25 * effectiveSpeed(d) / std::max(1, effectiveSpeed(a)))); break;
		case Rule::FASTER:
		{
			const int n = effectiveSpeed(a) / std::max(1, effectiveSpeed(d));
			power(n >= 4 ? 150 : n == 3 ? 120 : n == 2 ? 80 : n == 1 ? 60 : 40);
			break;
		}
		case Rule::FOE_HP: power((g == Gen::IV) + (base > 1 ? base : rom.moves[id].name == "Hard Press" ? 100 : 120) * d.hp / d.maxHp); break;
		case Rule::FOE_STAGES: power(std::min(200, 60 + 20 * boosts)); break;
		case Rule::OWN_STAGES: power(20 + 20 * boosts); break;
		case Rule::LAST_PP:
		{
			static const int POWER[5] = { 200, 80, 60, 50, 40 };		// (by the PP left once it is used)
			power(POWER[std::max(0, std::min(4, m.pp[slot] - 1))]);
			break;
		}
		case Rule::HIDDEN:
			u.move.type = (Type)m.hiddenPowerType();
			if (base <= 1) power(m.hiddenPowerPower());
			// (the GBA games' own: the type says physical or special)
			if (g == Gen::III && !rom.game.modern)
				u.move.cat = u.move.type <= STEEL ? MoveCategory::PHYSICAL : MoveCategory::SPECIAL;
			break;
		case Rule::MAGNITUDE: u.powerLo = 10; u.move.power = 150; u.note = "power 10 to 150"; break;
		case Rule::PRESENT: u.powerLo = 40; u.move.power = 120; u.note = "may heal it"; break;
		case Rule::FULL_HP: power(std::max(1, base * a.hp / a.maxHp)); break;
		case Rule::STATUSED: twice(a.status & (0x08 | 0x10 | 0x40 | 0x80)); break;
		case Rule::FOE_HALF: twice(d.hp * 2 <= d.maxHp); break;
		case Rule::FOE_POISON: twice(d.status & (0x08 | 0x80)); break;
		case Rule::FOE_STATUS: twice(d.status & 0xFF); break;
		case Rule::FOE_PARALYSED: twice(d.status & 0x40); break;
		case Rule::FOE_ASLEEP: twice(d.status & 7); break;
		case Rule::NO_ITEM: twice(!a.item); break;
		case Rule::EXPLODE:
			u.halfDefence = oldEngine(rom) || (g == Gen::IV && rom.game.hack.empty());
			u.faints = true; u.note = "it faints too";
			break;
		default: break;
		}
		return u;
	}

	DamageRange damage(Gen g, const MoveUse& u, const Fighter& a, const Fighter& d, int spread)
	{
		if (u.fixedLo >= 0)
		{
			// (the types only say whether it hits at all)
			MoveData any = u.move;
			any.power = 50;
			DamageRange r = damage(g, any, a, d);
			if (r.quarters == 0) return r;
			r.quarters = 4; r.stab = false; r.lo = u.fixedLo; r.hi = u.fixedHi; r.note = u.note;
			return r;
		}
		DamageRange r = damage(g, u.move, a, d, spread, u.halfDefence);
		if (u.powerLo && r.hi > 0)
		{
			MoveData low = u.move;
			low.power = (uint8_t)u.powerLo;
			r.lo = damage(g, low, a, d, spread).lo;
		}
		if (r.note.empty()) r.note = u.note;
		return r;
	}

	int effectiveSpeed(const Fighter& f)
	{
		int s = staged(f.stats[2], f.stages[3]);
		if (f.item == I_CHOICE_SCARF) s = s * 3 / 2;
		if (f.status & 0x40) s /= 4;		// paralysed
		return s;
	}
	int movesFirst(const MoveData& ma, const Fighter& a, const MoveData& mb, const Fighter& b)
	{
		const int pa = (int8_t)ma.priority, pb = (int8_t)mb.priority;
		if (pa != pb) return pa > pb ? 1 : -1;
		const int sa = effectiveSpeed(a), sb = effectiveSpeed(b);
		return sa > sb ? 1 : sa < sb ? -1 : 0;
	}

	// ---- catching -------------------------------------------------------------------------------------------------
	// what each game's balls do, as its own code has it: the DS games', and the GBA hacks' (read in their ROMs,
	// 2027-01-02; an older or newer version of one is taken to do the same)
	struct BallRules
	{
		float net = 3, repeat = 3, dusk = 3.5f, quick = 4, timer = 0.1f, lure = 3, moon = 4, dream = 1, safari = 1.5f, sport = 1.5f;
		int nestFrom = 40, nestTo = 39;	// (nestFrom - level) / 10, up to that level
		bool diveOnWater = true, duskAtNight = true;
		bool moonAtNight = false;		// (Lazarus's works at night only)
		bool newHeavy = false;			// its steps are 100, 200 and 300 kg
		bool byType = false;			// Heart & Soul's Apricorn Balls: x4 for some types too
		float sleep = 2, freeze = 2;
		bool safariSlip = false;		// (Unbound's Safari Ball keeps what the division by 100 leaves over, not its result)
		int lowLevel = 0;				// 9: (36 - 2 * level) / 10 to level 13; 8: (30 - level) / 10 to level 20
		const uint8_t* badgeLevels = nullptr;	// each badge missing of the eight, for a Pokémon above its level: x0.8
	};
	static BallRules ballRules(Gen g, const Game& game)
	{
		static const uint8_t LEVELS[8] = { 25, 30, 35, 40, 45, 50, 55, 60 };
		BallRules r;
		if (g == Gen::V) { r.quick = 5; r.timer = 1229 / 4096.0f; r.nestFrom = 41; r.nestTo = 29; r.sleep = r.freeze = 2.5f; }
		if (g != Gen::III) return r;
		r.diveOnWater = false;			// (the GBA games' own, and Glazed: as they were)
		const std::string& h = game.hack;
		if (h == "gaia") r.duskAtNight = false;	// (it has no clock)
		else if (h == "unbound")
		{
			r.net = r.repeat = 3.5f; r.quick = 5; r.timer = 0.3f; r.nestFrom = 41; r.nestTo = 30; r.diveOnWater = true;
			r.sleep = 2.5f; r.freeze = 1.5f; r.lowLevel = 8; r.safariSlip = true;
		}
		else if (h == "heart-and-soul")
		{
			r.net = r.repeat = 3.5f; r.nestTo = 29; r.diveOnWater = true; r.dream = 4; r.byType = true;
			r.sleep = r.freeze = 2.5f; r.lowLevel = 9; r.badgeLevels = LEVELS;
		}
		else if (h == "seaglass" || h == "lazarus" || h == "soulgold")
		{
			r.net = r.repeat = 3.5f; r.dusk = 3; r.quick = 5; r.timer = 0.3f; r.lure = 4; r.dream = 4;
			r.safari = r.sport = 1; r.nestFrom = 41; r.nestTo = 29; r.diveOnWater = r.newHeavy = true;
			if (h == "lazarus") { r.dusk = r.moon = 5; r.moonAtNight = true; }
			if (h == "soulgold")
			{
				r.timer = 1229 / 4096.0f; r.safari = 5;
				r.sleep = r.freeze = 2.5f; r.lowLevel = 9; r.badgeLevels = LEVELS;
			}
		}
		return r;
	}
	// (every game's Moon Stone by the name its evolutions are told with)
	static bool byMoonStone(const RomData& rom, const Species& s)
	{
		if (rom.items.size() <= I_MOON_STONE || rom.items[I_MOON_STONE].name.empty()) return false;
		for (auto& e : s.evolutions) if (e.how.find(rom.items[I_MOON_STONE].name) != std::string::npos) return true;
		return false;
	}
	// "3.5", "4"
	static std::string times(float x) { char b[16]; snprintf(b, sizeof b, "x%.3g", x); return b; }

	float catchChance(Gen g, const RomData& rom, const Mon& wild, uint16_t ball, const CatchContext& c, float* mult)
	{
		const Species* s = sp(rom, wild.species);
		if (!s || !wild.maxHp) return 0;
		Type t1 = s->types[0], t2 = s->types[1];
		const BallRules r = ballRules(g, rom.game);
		auto is = [&](std::initializer_list<Type> of)
		{
			return std::any_of(of.begin(), of.end(), [&](Type t) { return t == t1 || t == t2; });
		};
		const bool night = c.time == TimeOfDay::NIGHT;
		float b = 1;
		int more = 0;			// (the Heavy Ball adds to the catch rate)
		bool sure = false;
		switch (ball)
		{
		case I_MASTER: sure = true; break;
		case I_ULTRA: b = 2; break;
		case I_GREAT: b = 1.5f; break;
		case I_SAFARI: b = r.safari; break;
		case I_SPORT: b = r.sport; break;
		case I_NET: b = is({ WATER, BUG }) ? r.net : 1; break;
		// (Gen III's own games: only under water; from Gen IV on, and the hacks built on newer rules, on it too)
		case I_DIVE: b = c.underwater || (c.surfingOrFishing && r.diveOnWater) ? 3.5f : 1; break;
		case I_NEST: b = wild.level <= r.nestTo ? std::max(1.0f, (r.nestFrom - wild.level) / 10.0f) : 1; break;
		case I_REPEAT: b = c.caughtBefore ? r.repeat : 1; break;
		case I_TIMER:
			b = std::min(4.0f, 1 + (c.turn - 1) * r.timer);		// (for each turn passed)
			break;
		case I_DUSK: b = (night && r.duskAtNight && !c.indoors) || c.cave ? r.dusk : 1; break;
		case I_QUICK: b = c.turn <= 1 ? r.quick : 1; break;
		case I_PARK: sure = true; break;
		case I_FAST: b = s->base[3] >= 100 || (r.byType && is({ ELECTRIC, FIGHTING, FIRE })) ? 4 : 1; break;
		case I_LEVEL:
			b = c.ourLevel > 4 * wild.level || (rom.game.modern && c.ourLevel == 4 * wild.level) ? 8
				: c.ourLevel > 2 * wild.level ? 4 : c.ourLevel > wild.level ? 2 : 1;
			if (r.byType && is({ NORMAL, FLYING, ICE })) b = std::max(b, 4.0f);
			break;
		case I_LURE: b = r.byType && is({ WATER, DRAGON }) ? 4 : c.fishing ? r.lure : 1; break;
		case I_LOVE:
			b = (c.ourSpecies == wild.species && c.ourFemale != wild.female) ? 8 : r.byType && is({ FAIRY, PSYCHIC }) ? 4 : 1;
			break;
		case I_MOON:
			b = (byMoonStone(rom, *s) && (night || !r.moonAtNight)) || (r.byType && is({ DARK, GHOST, POISON })) ? r.moon : 1;
			break;
		case I_FRIEND: b = r.byType && is({ BUG, GRASS }) ? 4 : 1; break;
		case I_DREAM: b = wild.status & 7 ? r.dream : 1; break;
		case I_HEAVY:
		{
			const int w = s->weight;	// (0.1 kg; HeartGold and SoulSilver's own slip: below 204.8 kg always harder)
			if (!w) break;				// (not read)
			if (r.newHeavy) more = w < 1000 ? -20 : w < 2000 ? 0 : w < 3000 ? 20 : 30;
			else more = w >= 4096 ? 40 : w >= 3072 ? 30 : w >= 2048 ? 20 : w >= 1024 && r.byType ? 0 : -20;
			if (r.byType && is({ ROCK, GROUND, STEEL })) { b = 4; more = std::max(more, 0); }
			break;
		}
		case I_BEAST: b = 0.1f; break;
		default: b = 1; break;	// Poké, Luxury, Premier, Heal, Cherish
		}
		if (mult) *mult = sure ? 255 : b;
		if (sure) return 1;
		const int M = wild.maxHp, H = std::min<int>(wild.hp, M);
		const uint32_t st = wild.status;
		const bool other = st & (0x08 | 0x10 | 0x40 | 0x80);
		const float sm = st & 7 ? r.sleep : st & 0x20 ? r.freeze : other ? 1.5f : 1.0f;
		int rate = std::max(1, s->catchRate + more);
		if (c.safariFactor >= 0) rate = r.safariSlip ? c.safariFactor * 1275 % 100 : c.safariFactor * 1275 / 100;
		if (g != Gen::V)
		{
			double by = b;
			if (r.lowLevel == 9 && wild.level <= 13) by *= (36 - 2 * wild.level) / 10.0;
			if (r.lowLevel == 8 && wild.level <= 20) by *= (30 - wild.level) / 10.0;
			for (int i = c.badges; r.badgeLevels && i < 8 && wild.level > r.badgeLevels[i]; i++) by *= 0.8;
			int a = (int)((3 * M - 2 * H) * rate * by / (3 * M));
			a = (int)(a * sm);
			if (a >= 255) return 1;
			if (a < 1) a = 1;
			const int inner = (int)std::sqrt((double)(16711680 / a));
			const int bb = 1048560 / std::max(1, (int)std::sqrt((double)inner));
			const double p = bb / 65536.0;
			return (float)std::min(1.0, p * p * p * p);
		}
		const int n = c.dexCaught;
		const double dark = !c.darkGrass || n > 600 ? 1 : (n > 450 ? 3686 : n > 300 ? 3277 : n > 150 ? 2867 : n > 30 ? 2048 : 1229) / 4096.0;
		double x = (3.0 * M - 2.0 * H) * dark * rate * b / (3.0 * M) * sm;
		if (x >= 255) return 1;
		x = std::max(1.0, std::floor(x * 4096) / 4096);
		const double y = std::floor(65536.0 / std::sqrt(std::sqrt(255.0 / x))) / 65536.0;
		// critical captures (one shake check), more likely the more species are caught
		const double cp = n > 600 ? 2.5 : n > 450 ? 2 : n > 300 ? 1.5 : n > 150 ? 1 : n > 30 ? 0.5 : 0;
		const double cc = std::floor(std::min(255.0, x) * cp / 6) / 256.0;
		return (float)std::min(1.0, cc * y + (1 - cc) * y * y * y);
	}

	// ---- the guide's milestones -----------------------------------------------------------------------------------
	static bool flagSet(const Live& l, int n)
	{
		return n >= 0 && (size_t)(n >> 3) < l.flags.size() && (l.flags[n >> 3] >> (n & 7)) & 1;
	}
	static bool doneByRule(const std::string& w, const Live& l, bool& known)
	{
		known = true;
		if (!w.compare(0, 6, "badge:")) { const int n = atoi(w.c_str() + 6); return n >= 1 && n <= 16 && (l.badges >> (n - 1)) & 1; }
		if (!w.compare(0, 5, "flag:")) return flagSet(l, atoi(w.c_str() + 5));
		if (w == "party")	// the starter: a Pokémon (not an egg) in the party
		{
			for (auto& m : l.party) if (m.species && !m.egg) return true;
			return false;
		}
		// the League won: known when it is, else as "later" (the DS games' isn't read)
		known = w == "champion" && l.champion;
		return known;
	}
	bool stepDone(const GuideStep& s, const Live& live)
	{
		bool known;
		return doneByRule(s.doneWhen, live, known);
	}
	// one of the milestone's foes (the ROM's trainers its foe names) beaten, as the save's trainer flags say
	static bool foeBeaten(const Milestone& m, const Live& l)
	{
		for (uint16_t id : m.trainerIds)
			if ((size_t)(id >> 3) < l.trainersBeaten.size() && (l.trainersBeaten[id >> 3] >> (id & 7)) & 1) return true;
		return false;
	}
	// seen done in the save itself: its foe beaten, or the flags the game keeps for it all set
	static bool seenDone(const Milestone& m, const Live& l)
	{
		if (foeBeaten(m, l)) return true;
		return !m.doneFlags.empty() && std::all_of(m.doneFlags.begin(), m.doneFlags.end(), [&](uint16_t f) { return flagSet(l, f); });
	}
	bool milestoneDone(const Milestone& m, const Live& live, const GuideData& g, size_t index)
	{
		bool known;
		if (doneByRule(m.doneWhen, live, known) || seenDone(m, live)) return true;
		if (known || (m.doneWhen != "later" && m.doneWhen != "none" && m.doneWhen != "champion")) return false;
		// "later" (and "none": an optional fight or legend must not hold the story's next goal): done once any later
		// milestone is
		for (size_t j = index + 1; j < g.milestones.size(); j++)
		{
			bool k;
			// (an optional fight beaten early - "none" - says nothing of the story before it)
			if (doneByRule(g.milestones[j].doneWhen, live, k) || (g.milestones[j].doneWhen != "none" && seenDone(g.milestones[j], live))) return true;
		}
		return false;
	}
	// whether the save could show this one done by itself: a rule, or a foe or flags within what was read of it
	static bool canSee(const Milestone& m, const Live& l)
	{
		bool known;
		doneByRule(m.doneWhen, l, known);
		if (known || (m.doneWhen == "champion" && !l.flags.empty())) return true;
		if (!m.doneFlags.empty() && std::all_of(m.doneFlags.begin(), m.doneFlags.end(), [&](uint16_t f) { return (size_t)(f >> 3) < l.flags.size(); })) return true;
		return std::any_of(m.trainerIds.begin(), m.trainerIds.end(), [&](uint16_t id) { return (size_t)(id >> 3) < l.trainersBeaten.size(); });
	}
	const Milestone* nextMilestone(const GuideData& g, const Live& live)
	{
		// one the save can't show done, with nothing of the story after it to pass it by (the Battle Tower, a roaming
		// legend: after the Champion), would be next for ever: the first that can be done is, and it only without one
		const Milestone* open = nullptr;
		for (size_t i = 0; i < g.milestones.size(); i++)
		{
			if (milestoneDone(g.milestones[i], live, g, i)) continue;
			bool passed = canSee(g.milestones[i], live);
			for (size_t j = i + 1; j < g.milestones.size() && !passed; j++) passed = g.milestones[j].doneWhen != "none" && canSee(g.milestones[j], live);
			if (passed) return &g.milestones[i];
			if (!open) open = &g.milestones[i];
		}
		return open;
	}
	std::set<uint16_t> reachableZones(const GuideData& g, const Live& live)
	{
		std::set<uint16_t> z;
		const Milestone* next = nextMilestone(g, live);
		for (const Milestone& m : g.milestones)
		{
			z.insert(m.reachableZones.begin(), m.reachableZones.end());
			if (&m == next) break;
		}
		if (live.zone) z.insert(live.zone);
		return z;
	}

	int tmNumber(Gen g, uint16_t it)
	{
		if (it >= 328 && it <= 419) return it - 327;				// TM01..TM92
		if (g != Gen::V) return it >= 420 && it <= 427 ? it - 327 : 0;	// HM01..08 = 93..100
		if (it >= 618 && it <= 620) return it - 618 + 93;			// Gen V TM93..95
		if (it >= 420 && it <= 425) return it - 420 + 96;			// Gen V HM01..06 = 96..101
		return 0;
	}

	// ---- evolution watch ---------------------------------------------------------------------------------------
	static bool inBag(const Live& l, uint16_t item)
	{
		for (auto& p : l.bag) for (auto& b : p.second) if (b.item == item && b.count) return true;
		return false;
	}
	std::vector<EvoStatus> evolutionWatch(Gen, const Mon& m, const RomData& rom, const Live& live, const GuideData* guide)
	{
		std::vector<EvoStatus> out;
		const Species* s = sp(rom, m.species);
		if (!s || m.egg) return out;
		for (auto& e : s->evolutions)
		{
			EvoStatus st;
			st.into = e.into; st.method = e.method; st.param = e.param; st.how = e.how;
			// (methods in Gen V's numbering, as RomData keeps them)
			switch (e.method)
			{
			case 1: case 2: case 3:		// friendship (any time / day / night)
				st.friendshipToGo = std::max(0, 220 - m.friendship);
				st.ready = st.friendshipToGo == 0 && (e.method == 1 || (e.method == 2) == (live.timeOfDay != TimeOfDay::NIGHT));
				break;
			case 4: case 9: case 10: case 11: case 12: case 13: case 14: case 15: case 23: case 24: case 25: case 26: case 27:
				st.levelsToGo = e.method >= 25 ? -1 : std::max(0, (int)e.param - (int)m.level);	// (25-27: a place)
				if (e.method == 23 && m.female) continue;	// male only
				if (e.method == 24 && !m.female) continue;	// female only
				st.ready = st.levelsToGo == 0 && e.method >= 4 && e.method <= 15;
				if (e.method == 9) st.ready = st.ready && m.stats[0] > m.stats[1];
				if (e.method == 10) st.ready = st.ready && m.stats[0] == m.stats[1];
				if (e.method == 11) st.ready = st.ready && m.stats[0] < m.stats[1];
				break;
			case 8: case 17: case 18:	// use an item
				if (e.method == 17 && m.female) continue;
				if (e.method == 18 && !m.female) continue;
				st.needsItem = true; st.haveItem = inBag(live, e.param); st.ready = st.haveItem;
				break;
			case 6: case 19: case 20:	// hold an item (traded / at day / at night)
				st.needsItem = true; st.haveItem = m.item == e.param || inBag(live, e.param);
				st.ready = m.item == e.param && (e.method == 6 ? false :
					(e.method == 19) == (live.timeOfDay != TimeOfDay::NIGHT));
				break;
			case 21:					// knows a move
				for (auto mv : m.moves) if (mv == e.param) st.ready = true;
				break;
			default: break;				// trades, party, beauty: the words say how
			}
			if (guide)
			{
				auto it = guide->evolutionNotes.find(m.species);
				if (it != guide->evolutionNotes.end()) st.how += (st.how.empty() ? "" : " ") + it->second;
			}
			out.push_back(st);
		}
		return out;
	}
}

namespace banana::nds
{
	static std::string named(Type t) { return t < NUM_TYPES ? typeName(t) : "?"; }
	static std::string speciesName(const RomData& rom, uint16_t s) { auto* x = sp(rom, s); return x ? x->name : "?"; }
	static const MoveData* move(const RomData& rom, uint16_t m) { return m && m < rom.moves.size() ? &rom.moves[m] : nullptr; }
	static bool damaging(const MoveData* m) { return m && m->cat != MoveCategory::STATUS && m->power > 1; }
	static int effOn(Type atk, const Species* s)
	{
		if (!s) return 4;
		return effectiveness(atk, s->types[0], s->types[1] == s->types[0] ? NO_TYPE : s->types[1]);
	}
	static bool hasBit(const std::vector<uint8_t>& v, uint16_t species)
	{
		const int b = species - 1;
		return species && (size_t)(b >> 3) < v.size() && (v[b >> 3] >> (b & 7)) & 1;
	}

	// a starter or what it grows into: its region (0 Kanto to 4 Unova) and its kind (0 Grass, 1 Fire, 2 Water), as
	// region * 3 + kind; -1: none
	static int starterOf(uint16_t species)
	{
		static const uint16_t FIRST[] = { 1, 152, 252, 387, 495 };
		for (int r = 0; r < 5; r++) if (species >= FIRST[r] && species < FIRST[r] + 9) return r * 3 + (species - FIRST[r]) / 3;
		return -1;
	}
	// a fight with a team for each of a region's three starters: those teams (by the starter in them), and the region.
	// May and Brendan have three each: hers are first in the guides, and a boy's rival is May
	struct StarterTeams { int region = -1; const Trainer* of[3] = {}; };
	static StarterTeams starterTeams(const RomData& rom, const Milestone& m, int gender = -1)
	{
		StarterTeams s;
		std::vector<std::string> met;	// (whose teams were looked at: a fight against several has each one's own)
		for (auto id : m.trainerIds)
		{
			auto of = rom.trainers.find(id);
			if (of == rom.trainers.end()) continue;
			const std::string who = of->second.cls + "\n" + of->second.name;
			if (std::find(met.begin(), met.end(), who) != met.end()) continue;
			met.push_back(who);
			StarterTeams t;
			for (auto id2 : m.trainerIds)
			{
				auto it = rom.trainers.find(id2);
				if (it == rom.trainers.end() || it->second.cls != of->second.cls || it->second.name != of->second.name) continue;
				for (auto& x : it->second.team)
				{
					const int k = starterOf(x.species);
					if (k < 0 || (t.region >= 0 && k / 3 != t.region)) continue;
					t.region = k / 3;
					if (!t.of[k % 3]) t.of[k % 3] = &it->second;
					break;
				}
			}
			if (!t.of[0] || !t.of[1] || !t.of[2]) continue;
			if (s.region >= 0) return t;	// (the second's, for a girl)
			s = t;
			if (gender != 1) break;
		}
		return s;
	}
	// how far on in Grass, Fire, Water this foe's starter is from the player's: a rival has the one that beats it, but
	// Black and White's Bianca the one it beats
	static int starterStep(const Milestone& m) { return m.foeName == "Bianca" ? 2 : 1; }

	// the kind of the region's starter the player was given (-1: not known): the only one caught, by the Pokédex. Several (a
	// trade): as a rival beaten before tells (a flag for each of his teams), or the only one of the player's own with them
	static int ourStarter(const RomData& rom, const GuideData& g, const Live& l, int region)
	{
		if (rom.game.hack == "soulgold") return -1;	// (nine starters, of six regions, and his are Johto's)
		auto only = [](int mask) { return mask == 1 ? 0 : mask == 2 ? 1 : mask == 4 ? 2 : -1; };
		int mask = 0;
		for (size_t s = 1; s <= l.dexCaught.size() * 8; s++)
			if (const int k = (l.dexCaught[(s - 1) >> 3] >> ((s - 1) & 7)) & 1 ? starterOf((uint16_t)s) : -1; k >= 0 && k / 3 == region) mask |= 1 << k % 3;
		if (only(mask) >= 0) return only(mask);
		if (!l.trainersBeaten.empty())
			for (auto& m : g.milestones)
			{
				if (starterTeams(rom, m).region != region) continue;
				for (auto id : m.trainerIds)	// (May's and Brendan's: whichever the player met)
				{
					auto it = rom.trainers.find(id);
					if (it == rom.trainers.end() || (size_t)(id >> 3) >= l.trainersBeaten.size() || !((l.trainersBeaten[id >> 3] >> (id & 7)) & 1)) continue;
					for (auto& x : it->second.team)
						if (const int k = starterOf(x.species); k >= 0 && k / 3 == region) return (k % 3 + 3 - starterStep(m)) % 3;
				}
			}
		mask = 0;
		for (auto* v : { &l.party, &l.daycare, &l.otherDaycare })
			for (auto& m : *v)
			{
				const int k = starterOf(m.species);
				if (k < 0 || k / 3 != region || m.egg || (l.trainerKnown && (m.otId != l.tid || m.otSecret != l.sid))) continue;
				// (hatched, met at level 0 or 1: the player's own too, but not the one given. The GBA reader has no met level:
				// there the flags above told, from the first fight on)
				if (rom.game.gen != Gen::III && m.metLevel <= 1) continue;
				mask |= 1 << k % 3;
			}
		return only(mask);
	}

	Foe foeOf(const RomData& rom, const GuideData& g, const Live& live, const Milestone& m)
	{
		Foe f;
		if (const StarterTeams t = starterTeams(rom, m, live.gender); t.region >= 0)
		{
			f.byStarter = true;
			if (const int ours = ourStarter(rom, g, live, t.region); ours >= 0) { f.full = t.of[(ours + starterStep(m)) % 3]; return f; }
			Trainer s = *t.of[0];
			auto has = [](const Trainer& o, const TrainerMon& x) { return std::any_of(o.team.begin(), o.team.end(), [&](const TrainerMon& y) { return y.species == x.species; }); };
			s.team.erase(std::remove_if(s.team.begin(), s.team.end(), [&](const TrainerMon& x) { return !has(*t.of[1], x) || !has(*t.of[2], x); }), s.team.end());
			if (!s.team.empty()) f.shared = s;
			return f;
		}
		for (auto id : m.trainerIds)
		{
			auto it = rom.trainers.find(id);
			if (it != rom.trainers.end() && !it->second.team.empty()) { f.full = &it->second; break; }
		}
		return f;
	}
	// (the guide's numbers are for the whole fight, and a rival's strongest team: his own is known better)
	static int foeAce(const Milestone* m, const Foe& f)
	{
		int ace = m && !(f.byStarter && f.full) ? std::max(m->levelCap, m->foeAceLevel) : 0;
		if (f.team()) for (auto& x : f.team()->team) ace = std::max<int>(ace, x.level);
		return ace;
	}
	// the attacking types our party's damaging moves have
	static std::set<Type> ourMoveTypes(const RomData& rom, const Live& l)
	{
		std::set<Type> t;
		for (auto& m : l.party)
			if (!m.egg) for (auto mv : m.moves) if (auto* d = move(rom, mv); damaging(d)) t.insert(d->type);
		return t;
	}

	static void teamScore(const RomData& rom, const Live& l, const Milestone* next, const Foe& whole, Advice& a)
	{
		const Trainer* foe = whole.team();
		std::vector<const Mon*> team;
		for (auto& m : l.party) if (!m.egg && m.species) team.push_back(&m);
		const std::set<Type> mt = ourMoveTypes(rom, l);
		// 1. coverage (25): 12 for the 17 types in general, 13 for the next fight's team
		ScorePart cov; cov.name = "Coverage";
		int hit = 0;
		for (int t = 0; t < numTypes(); t++)
		{
			bool se = false;
			for (Type x : mt) if (effectiveness(x, (Type)t, NO_TYPE) > 4) se = true;
			hit += se;
		}
		int part = hit * 12 / numTypes();
		if (foe)
		{
			int beaten = 0;
			std::vector<std::string> missing;
			for (auto& f : foe->team)
			{
				bool se = false;
				for (Type x : mt) if (effOn(x, sp(rom, f.species)) > 4) se = true;
				beaten += se;
				if (!se) missing.push_back(speciesName(rom, f.species));
			}
			part += beaten * 13 / (int)foe->team.size();
			if (!missing.empty())
			{
				std::string w = "nothing super effective against ";
				for (size_t i = 0; i < missing.size(); i++) w += (i ? ", " : "") + missing[i];
				cov.why.push_back(w);
			}
		}
		else part += hit * 13 / numTypes();
		cov.score = std::min(25, part);
		cov.why.insert(cov.why.begin(), std::to_string(hit) + " of " + std::to_string(numTypes()) + " types hit super effectively");
		// 2. defence (25): a type is a hole when at least half the team (2 or more) takes double from it and nobody
		// resists it; 5 points each
		ScorePart def; def.name = "Defence";
		int holes = 0;
		for (int t = 0; t < numTypes() && !team.empty(); t++)
		{
			int weak = 0, resist = 0;
			for (auto* m : team)
			{
				const int e = effOn((Type)t, sp(rom, m->species));
				weak += e > 4; resist += e < 4;
			}
			if (weak >= 2 && weak * 2 >= (int)team.size() && !resist)
			{
				holes++;
				def.why.push_back(named((Type)t) + " hits " + std::to_string(weak) + " of them hard, nobody resists it");
			}
		}
		def.score = std::max(0, 25 - 5 * holes);
		// 3. levels (25) against the next fight's ace: 3 points per level below it (the three strongest count)
		ScorePart lv; lv.name = "Levels";
		std::vector<int> levels;
		for (auto* m : team) levels.push_back(m->level);
		std::sort(levels.rbegin(), levels.rend());
		int sum = 0, n = std::min<int>(3, (int)levels.size());
		for (int i = 0; i < n; i++) sum += levels[i];
		const int ours = n ? sum / n : 0, ace = foeAce(next, whole);
		if (ace) { lv.score = std::max(0, std::min(25, 25 - 3 * (ace - ours))); lv.why.push_back("your best three average Lv " +
			std::to_string(ours) + ", the ace is Lv " + std::to_string(ace)); }
		else { lv.score = levels.empty() ? 0 : 25; lv.why.push_back("no big fight known yet"); }
		// 4. moves (25): per Pokémon, a STAB attack (0.5), two attacking types (0.25), a strong attack for its level (0.25)
		ScorePart mv; mv.name = "Moves";
		float pts = 0;
		for (auto* m : team)
		{
			const Species* s = sp(rom, m->species);
			bool stab = false, strong = false;
			std::set<Type> types;
			for (int k = 0; k < 4; k++)
			{
				const MoveData* d = move(rom, m->moves[k]);
				if (!damaging(d) || (m->pp[k] == 0)) continue;
				types.insert(d->type);
				if (s && (d->type == s->types[0] || d->type == s->types[1]) && d->power >= 40) stab = true;
				if (d->power >= (m->level >= 30 ? 70 : 50)) strong = true;
			}
			const float p = (stab ? 0.5f : 0) + (types.size() >= 2 ? 0.25f : 0) + (strong ? 0.25f : 0);
			pts += p;
			if (!stab) mv.why.push_back(m->nick + " has no attack of its own type");
		}
		mv.score = team.empty() ? 0 : (int)(25 * pts / team.size() + 0.5f);
		a.scoreParts = { cov, def, lv, mv };
		a.teamScore = cov.score + def.score + lv.score + mv.score;
	}

	static void problems(const RomData& rom, const Live& l, const Milestone* next, const Foe& whole, Advice& a)
	{
		const Trainer* foe = whole.team();
		if (!next) return;
		// who it is, for the sentences: the leader, the foe's name, or just "the next foe"
		const std::string who = !next->leader.empty() ? next->leader : !next->foeName.empty() && next->foeName != "Cedric" &&
			next->foeName != "Rival" ? next->foeName : std::string("the next foe");
		if (foe)
		{
			// our move types that do nothing to part of the foe's team
			std::map<Type, int> useless;
			for (Type x : ourMoveTypes(rom, l))
				for (auto& f : foe->team) if (effOn(x, sp(rom, f.species)) == 0) useless[x]++;
			std::string list;
			int nu = 0;
			for (auto& u : useless) { list += (nu++ ? " and " : "") + named(u.first); }
			if (nu) a.nextProblems.push_back(list + " moves can't touch " + (whole.full && useless.size() == 1 && useless.begin()->second ==
				(int)foe->team.size() ? who + "'s whole team" : "part of " + who + "'s team"));
			// their attacking types that hit most of us hard
			std::set<Type> theirs;
			for (auto& f : foe->team)
			{
				if (auto* s = sp(rom, f.species)) { theirs.insert(s->types[0]); theirs.insert(s->types[1]); }
				for (auto mvid : f.moves) if (auto* d = move(rom, mvid); damaging(d)) theirs.insert(d->type);
			}
			int team = 0;
			for (auto& m : l.party) team += !m.egg;
			for (Type t : theirs)
			{
				if (t >= NUM_TYPES) continue;
				int weak = 0;
				for (auto& m : l.party) if (!m.egg && effOn(t, sp(rom, m.species)) > 4) weak++;
				if (team && weak * 2 > team) a.nextProblems.push_back(named(t) + " attacks hit " + std::to_string(weak) + " of your " +
					std::to_string(team) + " hard");
			}
		}
		int best = 0;
		for (auto& m : l.party) if (!m.egg) best = std::max<int>(best, m.level);
		const int ace = foeAce(next, whole);
		if (ace && best && best < ace)
			a.nextProblems.push_back("your strongest is Lv " + std::to_string(best) + ", " + who + "'s ace is Lv " + std::to_string(ace));
	}

	// can the player meet this encounter now? (the rod, Surf, the Poké Radar, Headbutt; swarms, the radio's sounds and the
	// GBA slot not: which swarm is on and what the radio plays isn't known, and BananaDS has no GBA cartridge in slot 2)
	static bool canMeet(const Encounter& e, const Live& l)
	{
		auto knows = [&](uint16_t mv) { for (auto& m : l.party) for (auto x : m.moves) if (x == mv) return true; return false; };
		if (e.season != 0xff && e.season != l.season) return false;
		switch (e.kind)
		{
		case EncounterKind::OLD_ROD: return inBag(l, 445);
		case EncounterKind::GOOD_ROD: return inBag(l, 446);
		case EncounterKind::SUPER_ROD: case EncounterKind::RIPPLE_FISH: return inBag(l, 447);	// (Gen V's only rod)
		case EncounterKind::NIGHT_FISH: return inBag(l, 446) || inBag(l, 447);
		case EncounterKind::SURF: case EncounterKind::RIPPLE_SURF: return inBag(l, 422);
		case EncounterKind::ROCK_SMASH: return inBag(l, 425);
		case EncounterKind::RADAR: return inBag(l, 431);
		case EncounterKind::HEADBUTT: return knows(29);
		case EncounterKind::SWARM: case EncounterKind::DUAL_SLOT: case EncounterKind::HOENN_SOUND: case EncounterKind::SINNOH_SOUND: return false;
		default: return true;
		}
	}

	static void catchNow(const RomData& rom, const Live& l, const GuideData* g, const Trainer* foe, Advice& a)
	{
		if (!g) return;
		const std::set<uint16_t> zones = reachableZones(*g, l);
		const std::set<Type> mt = ourMoveTypes(rom, l);
		std::set<uint16_t> have;
		for (auto& m : l.party) have.insert(m.species);
		std::map<uint16_t, CatchSuggestion> best;	// by species
		for (uint16_t z : zones)
		{
			auto loc = rom.zones.find(z);
			if (loc == rom.zones.end()) continue;
			for (auto& e : loc->second.encounters)
			{
				if (!e.species || have.count(e.species) || hasBit(l.dexCaught, e.species) || !canMeet(e, l)) continue;
				const Species* s = sp(rom, e.species);
				if (!s) continue;
				float v = 0;
				std::string why;
				// its own types against the next fight's team where we have nothing super effective
				if (foe)
				{
					int fills = 0;
					Type by = NO_TYPE;
					for (auto& f : foe->team)
					{
						const Species* fs = sp(rom, f.species);
						bool covered = false;
						for (Type x : mt) if (effOn(x, fs) > 4) covered = true;
						if (covered) continue;
						for (Type t : { s->types[0], s->types[1] }) if (effOn(t, fs) > 4) { fills++; by = t; break; }
					}
					if (fills) { v += 2.0f * fills; why = "its " + named(by) + " attacks beat " + std::to_string(fills) +
						" of the next team where you have nothing"; }
				}
				// a type the team doesn't have yet
				bool newType = true;
				for (auto& m : l.party) if (auto* ms = sp(rom, m.species))
					if (ms->types[0] == s->types[0] || ms->types[1] == s->types[0]) newType = false;
				if (newType) { v += 0.5f; if (why.empty()) why = "a " + named(s->types[0]) + " type your team doesn't have"; }
				if (v <= 0) continue;
				v += e.percent / 100.0f;		// (the commoner the easier)
				if (e.time != TimeOfDay::ANY && e.time != l.timeOfDay) v -= 0.3f;	// (another time of day: a little later)
				auto& cs = best[e.species];
				if (v > cs.value)
				{
					cs.species = e.species; cs.zone = z; cs.time = e.time; cs.value = v; cs.why = why;
					cs.where = loc->second.name;
				}
			}
		}
		for (auto& b : best) a.catchNow.push_back(b.second);
		std::sort(a.catchNow.begin(), a.catchNow.end(), [](const CatchSuggestion& x, const CatchSuggestion& y)
			{ return x.value != y.value ? x.value > y.value : x.species < y.species; });
		if (a.catchNow.size() > 8) a.catchNow.resize(8);
	}

	static void tmPlan(Gen gen, const RomData& rom, const Live& l, const Trainer* foe, Advice& a)
	{
		auto it = l.bag.find(POCKET_TMS);
		if (it == l.bag.end()) return;
		const std::set<Type> mt = ourMoveTypes(rom, l);
		for (auto& b : it->second)
		{
			const int n = tmNumber(gen, b.item);
			if (!n || (size_t)n > rom.tmMoves.size()) continue;
			const MoveData* d = move(rom, rom.tmMoves[n - 1]);
			if (!damaging(d)) continue;
			std::string bestWhy;
			float bestV = 0;
			for (auto& m : l.party)
			{
				const Species* s = sp(rom, m.species);
				if (!s || m.egg || std::find(s->tms.begin(), s->tms.end(), (uint16_t)n) == s->tms.end()) continue;
				bool knows = false;
				int bestSame = 0;
				for (auto mv : m.moves)
				{
					if (mv == rom.tmMoves[n - 1]) knows = true;
					if (auto* o = move(rom, mv); damaging(o) && o->type == d->type) bestSame = std::max<int>(bestSame, o->power);
				}
				if (knows) continue;
				float v = 0;
				std::string why;
				if (foe)
				{
					int fills = 0;
					for (auto& f : foe->team)
					{
						const Species* fs = sp(rom, f.species);
						bool covered = false;
						for (Type x : mt) if (effOn(x, fs) > 4) covered = true;
						if (!covered && effOn(d->type, fs) > 4) fills++;
					}
					if (fills) { v += 2.0f * fills; why = "beats " + std::to_string(fills) + " of the next team you can't hit hard now"; }
				}
				const bool stab = d->type == s->types[0] || d->type == s->types[1];
				if (stab && d->power > bestSame) { v += 1 + (d->power - bestSame) / 40.0f;
					if (why.empty()) why = "a stronger " + named(d->type) + " attack of its own type"; }
				if (!mt.count(d->type)) { v += 0.5f; if (why.empty()) why = "a " + named(d->type) + " attack the team doesn't have"; }
				if (v > bestV) { bestV = v; bestWhy = m.nick + ": " + why; }
			}
			if (bestV > 0) a.tmPlan.push_back({ b.item, bestWhy });
		}
	}

	// how the wild Pokémon was met, as far as this place's own encounters tell: every kind that has it at its level is on
	// the water, by the rod, in the dark grass. darkMaybe: in the dark grass or not, both have it
	static void metHow(const RomData& rom, const Live& l, const Battle& b, const Mon& foe, CatchContext& c, bool& darkMaybe)
	{
		darkMaybe = false;
		const auto loc = rom.zones.find(l.zone);
		if (loc == rom.zones.end()) return;
		int all = 0, rod = 0, water = 0, dark = 0;
		for (auto& e : loc->second.encounters)
		{
			if (e.species != foe.species || foe.level < e.minLevel || foe.level > e.maxLevel || e.kind == EncounterKind::GROTTO) continue;
			// (what can't be told to be on may be: a swarm, the radio's sounds. HGSS's swarms say where: 1 surfing, 2 fishing)
			const bool unsure = e.kind == EncounterKind::SWARM || e.kind == EncounterKind::DUAL_SLOT || e.kind == EncounterKind::HOENN_SOUND ||
				e.kind == EncounterKind::SINNOH_SOUND;
			if (!unsure && !canMeet(e, l)) continue;
			all++;
			switch (e.kind)
			{
			case EncounterKind::OLD_ROD: case EncounterKind::GOOD_ROD: case EncounterKind::SUPER_ROD: case EncounterKind::RIPPLE_FISH:
			case EncounterKind::NIGHT_FISH: rod++; water++; break;
			case EncounterKind::SURF: case EncounterKind::RIPPLE_SURF: water++; break;
			case EncounterKind::DARK_GRASS: dark++; break;
			case EncounterKind::SWARM: rod += e.condition == 2; water += e.condition == 1 || e.condition == 2; break;
			default: break;
			}
		}
		const Ground ground = loc->second.ground;
		c.fishing = all && rod == all;
		c.surfingOrFishing = all && water == all;
		c.underwater = ground == Ground::UNDERWATER;
		c.indoors = ground == Ground::INDOOR;
		// (Gen IV's battles on a cave's water are the water's)
		c.cave = ground == Ground::CAVE && !(rom.game.gen == Gen::IV && c.surfingOrFishing);
		// (Gen V's wild Pokémon come in twos in the dark grass only)
		c.darkGrass = (all && dark == all) || (rom.game.gen == Gen::V && b.kind == BattleKind::DOUBLE_WILD);
		darkMaybe = dark && !c.darkGrass;
	}

	// the battle's turn (1 the first) where the game's own isn't read (the DS games): one more than the moves the wild
	// Pokémon has used, by the PP gone (two a move under Pressure). At least that: a turn it slept through isn't seen
	static int turnByPp(const RomData& rom, const Mon& foe, const Mon& ours)
	{
		const int PRESSURE = 46;
		int used = 0, left = 0, known = 0, five = 0;
		for (int k = 0; k < 4; k++)
			if (const MoveData* d = move(rom, foe.moves[k]); d && foe.moves[k])
			{
				used += std::max(0, d->pp - foe.pp[k]);
				left += foe.pp[k];
				known += d->pp > 5;
				five += d->pp > 5 && foe.pp[k] <= 5;
			}
		if (!left) return 1;	// (not read)
		// (a Ditto's copied moves have 5 each: it has used Transform, and how long ago isn't known)
		if (known >= 2 && five == known) return 2;
		return 1 + (ours.ability == PRESSURE ? (used + 1) / 2 : used);
	}

	// each of a battler's moves against one foe
	static void rateMoves(const RomData& rom, const Battler& oursB, const Battler& theirsB, int friendship,
		const std::function<int(const MoveData&)>& spread, std::vector<MoveVerdict>& out)
	{
		const Fighter me = fighterOf(oursB, rom), foe = fighterOf(theirsB, rom);
		// the foe's move to compare speed against: its first attack without priority (a wild one's are in the battle
		// copy), else its first attack, else none. (Its first attack alone made a priority move the yardstick: Black 2's
		// Krookodile, Speed 117, read "slower" than a Tranquill with Quick Attack.)
		MoveData theirs;
		bool found = false;
		for (auto m : theirsB.mon.moves) if (auto* d = move(rom, m); damaging(d) && (int8_t)d->priority == 0) { theirs = *d; found = true; break; }
		if (!found) for (auto m : theirsB.mon.moves) if (auto* d = move(rom, m); damaging(d)) { theirs = *d; break; }
		float bestAvg = -1;
		size_t bestI = 0;
		for (int k = 0; k < 4; k++)
		{
			if (!move(rom, oursB.mon.moves[k])) continue;
			MoveVerdict v;
			v.move = oursB.mon.moves[k];
			const MoveUse u = moveUse(rom, oursB.mon, k, friendship, me, foe);
			const DamageRange r = damage(rom.game.gen, u, me, foe, spread(u.move));
			v.type = u.move.type;
			v.damages = u.move.cat != MoveCategory::STATUS && u.move.power > 0;
			v.quarters = r.quarters;
			const float hp = std::max<int>(1, foe.maxHp);
			v.dmgLo = 100.0f * r.lo / hp; v.dmgHi = 100.0f * r.hi / hp;
			v.movesFirst = movesFirst(u.move, me, theirs, foe) > 0;
			if (v.damages) v.note = r.note;		// (the KO and the number of hits: the page's words)
			if (oursB.mon.pp[k] == 0) v.note = "no PP left";
			else if (!u.faints && r.hi > 0 && (r.lo + r.hi) / 2.0f > bestAvg) { bestAvg = (r.lo + r.hi) / 2.0f; bestI = out.size(); }
			out.push_back(v);
		}
		if (bestAvg > 0) out[bestI].best = true;
	}

	// the Safari Zone: a ball's chance by the catch factor, which a rock or going near raises and bait lowers, and that the
	// wild one runs: 5% for each of its flee factor, which FireRed and LeafGreen double while it is angry and quarter while
	// it eats. It makes up its mind before the player does: what the player does counts from the next turn on
	static void safariAdvice(Gen g, const RomData& rom, const Live& l, Advice& a)
	{
		const Battle& b = l.battle;
		const Battle::Safari& z = b.safari;
		const Mon& wild = b.foes[0].mon;
		if (!b.foes[0].present) return;
		if (z.caught >= 0)
		{
			CatchContext c;
			c.badges = __builtin_popcount(l.badges & 0xff);
			c.safariFactor = z.caught;
			a.safariCatch = 100 * catchChance(g, rom, wild, I_SAFARI, c);
		}
		if (z.flee >= 0)
			a.safariFlee = 5.0f * (z.angry ? std::min(20, z.flee * 2) : z.eating ? std::max(1, z.flee / 4) : z.flee);
	}

	static void battleAdvice(Gen g, const RomData& rom, const Live& l, Advice& a)
	{
		const Battle& b = l.battle;
		if (b.kind == BattleKind::NONE) return;
		if (b.safari.on) { safariAdvice(g, rom, l, a); return; }
		auto stands = [&](const Battler& x) { return x.present && x.mon.hp; };
		const int ours = stands(b.ours[0]) + stands(b.ours[1]), foes = stands(b.foes[0]) + stands(b.foes[1]);
		// what a move that hits more than one keeps: three quarters. The GBA games' own: half, and all of it when it hits
		// its ally too; Gaia: all of it then as well (by its damage code)
		const bool old = oldEngine(rom), gaia = rom.game.hack == "gaia";
		auto spread = [&](const MoveData& m, int there, int here)
		{
			if (m.reach == Reach::ONE || there + (m.reach == Reach::ALL ? here - 1 : 0) < 2) return 4;
			return m.reach == Reach::ALL && (old || gaia) ? 4 : old ? 2 : 3;
		};
		// (a GBA battler comes without its friendship: the party has it)
		auto friendship = [&](const Mon& m) -> int
		{
			if (m.friendship) return m.friendship;
			for (auto& p : l.party) if (p.pid == m.pid) return p.friendship;
			return -1;
		};
		for (int i = 0; i < 2; i++)
			for (int j = 0; j < 2; j++)
				if (b.ours[i].present && b.foes[j].present)
					rateMoves(rom, b.ours[i], b.foes[j], friendship(b.ours[i].mon),
						[&](const MoveData& m) { return spread(m, foes, ours); }, a.moves[i][j]);
		// whom to switch to: its best move on a foe, and the worst a foe's known moves do to it
		float bestScore = 0;
		size_t best = 0;
		for (size_t n = 0; n < l.party.size(); n++)
		{
			const Mon& m = l.party[n];
			// (by its personality alone: a Ditto that transformed has another species in the battle)
			auto fights = [&](const Battler& x) { return x.present && x.mon.pid == m.pid; };
			if (m.egg || !m.hp || !m.species || fights(b.ours[0]) || fights(b.ours[1])) continue;
			const Fighter me = fighterOf(m, rom);
			SwitchVerdict v;
			v.party = (int)n;
			v.faster = true;
			for (int j = 0; j < 2; j++)
			{
				if (!stands(b.foes[j])) continue;
				const Fighter foe = fighterOf(b.foes[j], rom);
				v.faster = v.faster && effectiveSpeed(me) > effectiveSpeed(foe);
				for (int k = 0; k < 4; k++)
				{
					if (!m.moves[k] || !m.pp[k]) continue;
					const MoveUse u = moveUse(rom, m, k, m.friendship, me, foe);
					const DamageRange r = damage(g, u, me, foe, spread(u.move, foes, std::max(1, ours)));
					const float lo = 100.0f * r.lo / foe.maxHp, hi = 100.0f * r.hi / foe.maxHp;
					v.unsure = v.unsure || (u.move.cat != MoveCategory::STATUS && r.quarters && r.hi <= 0);
					if (u.faints || r.hi <= 0 || lo + hi <= v.dmgLo + v.dmgHi) continue;
					v.foe = j; v.move = m.moves[k]; v.type = u.move.type; v.quarters = r.quarters; v.dmgLo = lo; v.dmgHi = hi;
				}
				const Mon& f = b.foes[j].mon;
				v.theirsUnsure = v.theirsUnsure || !(f.moves[0] || f.moves[1] || f.moves[2] || f.moves[3]);
				for (int k = 0; k < 4; k++)
				{
					if (!f.moves[k]) continue;
					const MoveUse u = moveUse(rom, f, k, friendship(f), foe, me);
					const DamageRange r = damage(g, u, foe, me, spread(u.move, std::max(1, ours), foes));
					const float hi = 100.0f * r.hi / me.maxHp;
					v.theirsUnsure = v.theirsUnsure || (u.move.cat != MoveCategory::STATUS && r.quarters && r.hi <= 0);
					if (r.hi <= 0 || hi <= v.takesHi) continue;
					v.theirMove = f.moves[k]; v.takesLo = 100.0f * r.lo / me.maxHp; v.takesHi = hi; v.mayFall = r.hi >= m.hp;
				}
			}
			if (!foes) continue;
			const float score = std::min(100.0f, (v.dmgLo + v.dmgHi) / 2) - std::min(100.0f, v.takesHi * me.maxHp / m.hp);
			if (a.switches.empty() || score > bestScore) { bestScore = score; best = a.switches.size(); }
			a.switches.push_back(v);
		}
		if (!a.switches.empty()) a.switches[best].best = true;
		if (!b.ours[0].present && !b.ours[1].present) return;
		if (b.kind != BattleKind::WILD && b.kind != BattleKind::DOUBLE_WILD) return;
		// catching: each ball in the bag
		auto bi = l.bag.find(POCKET_BALLS);
		if (bi == l.bag.end()) return;
		// (of two, the one still standing: no ball can be thrown while both are)
		const bool two = b.kind == BattleKind::DOUBLE_WILD && foes == 2;
		if (b.kind == BattleKind::DOUBLE_WILD && !stands(b.foes[0]) && stands(b.foes[1])) a.catchFoe = 1;
		const Mon& wild = b.foes[a.catchFoe].mon;
		CatchContext c;
		bool darkMaybe;
		metHow(rom, l, b, wild, c, darkMaybe);
		c.turn = b.turn ? (int)b.turn : turnByPp(rom, wild, b.ours[0].mon);
		c.time = l.timeOfDay;
		c.caughtBefore = hasBit(l.dexCaught, wild.species);
		for (auto x : l.dexCaught) c.dexCaught += __builtin_popcount(x);
		c.ourLevel = b.ours[0].mon.level; c.ourSpecies = b.ours[0].mon.species; c.ourFemale = b.ours[0].mon.female;
		c.badges = __builtin_popcount(l.badges & 0xff);
		const BallRules rules = ballRules(g, rom.game);
		for (auto& ball : bi->second)
		{
			CatchChance cc;
			cc.ball = ball.item;
			float mult = 1;
			cc.percent = 100 * catchChance(g, rom, wild, ball.item, c, &mult);
			const bool plain = mult <= 1;		// (what it takes isn't so)
			if (ball.item == I_QUICK && c.turn <= 1) cc.tip = "on the first turn only";
			else if (ball.item == I_TIMER) cc.tip = "better the longer the battle lasts";
			else if (ball.item == I_DUSK && plain) cc.tip = times(rules.dusk) + (rules.duskAtNight ? " at night and in caves" : " in caves");
			else if (ball.item == I_DIVE && plain) cc.tip = rules.diveOnWater ? "x3.5 on water" : "x3.5 under water";
			else if (ball.item == I_LURE && plain) cc.tip = times(rules.lure) + " when fishing";
			a.catching.push_back(cc);
		}
		std::sort(a.catching.begin(), a.catching.end(), [](const CatchChance& x, const CatchChance& y) { return x.percent > y.percent; });
		// what would raise it
		std::string& t = a.catchHint;
		if (two) t = "only once one of the two is left";
		else if (!a.catching.empty() && a.catching[0].percent < 50)
		{
			const Mon& w = wild;
			if (!(w.status & 0xFF))
				t = rules.sleep == 2 ? "sleep or freeze doubles it" : rules.freeze == rules.sleep ? "sleep or freeze: x2.5" : "sleep: x2.5";
			if (w.hp * 2 > w.maxHp) t += std::string(t.empty() ? "" : "; ") + "lower its HP";
		}
		if (!two && (c.darkGrass || darkMaybe) && c.dexCaught <= 600)
			t += std::string(t.empty() ? "" : "; ") + (c.darkGrass ? "harder in dark grass" : "less in dark grass");
	}

	static void notices(const RomData& rom, const Live& l, const GuideData* g, const Milestone* next, const Advice& adv,
		const AdviceState& st, std::vector<Notice>& out)
	{
		auto add = [&](const std::string& id, const std::string& page, const std::string& title, const std::string& text)
		{
			if (!st.seen.count(id)) out.push_back({ id, page, title, text });
		};
		if (next) add("next:" + next->id, "guide", "Next: " + next->name, next->tips);
		// the best Pokémon to catch, when it lives right here
		for (auto& c : adv.catchNow)
			if (c.zone == l.zone)
			{
				add("catch:" + std::to_string(c.zone) + ":" + std::to_string(c.species), "team", speciesName(rom, c.species) +
					" lives here", c.why);
				break;
			}
		// a roamer on this route (Gen IV keeps its place) (not verified on a game yet: AdviceState::unverifiedNotices)
		if (st.unverifiedNotices)
			for (auto& r : l.roamers)
				if (r.active && r.zone && r.zone == l.zone)
					add("roamer:" + std::to_string(r.species) + ":" + std::to_string(r.zone), "here", speciesName(rom, r.species) + " is on this route", "");
		// secrets and hidden items here
		if (g)
		{
			int n = 0;
			for (auto& s : g->secrets)
			{
				// (one with a condition, "after Red", is not known to be reachable now: on the Here page, not the badge)
				if (!s.condition.empty()) continue;
				bool here = s.zone == l.zone && l.zone;
				for (auto z : s.zones) if (z == l.zone && l.zone) here = true;
				n += here;
			}
			if (n) add("secrets:" + std::to_string(l.zone), "here", std::to_string(n) + (n == 1 ? " secret here" : " secrets here"), "");
		}
		// a party Pokémon that can evolve now (not verified on a game yet: AdviceState::unverifiedNotices)
		if (st.unverifiedNotices)
			for (auto& m : l.party)
				for (auto& e : evolutionWatch(rom.game.gen, m, rom, l, g))
					if (e.ready)
						add("evolve:" + std::to_string(m.pid) + ":" + std::to_string(e.into), "party", m.nick + " can evolve",
							"into " + speciesName(rom, e.into));
	}

	Advice computeAdvice(const RomData& rom, const Live& live, const GuideData* guide, const AdviceState& st)
	{
		Advice a;
		if (!live.valid) return a;
		const Gen g = rom.game.gen;
		const Milestone* next = guide ? nextMilestone(*guide, live) : nullptr;
		a.next = next;
		if (guide)
			for (size_t i = 0; i < guide->milestones.size(); i++) a.done.push_back(milestoneDone(guide->milestones[i], live, *guide, i));
		const Foe foe = next ? foeOf(rom, *guide, live, *next) : Foe();
		battleAdvice(g, rom, live, a);
		teamScore(rom, live, next, foe, a);
		problems(rom, live, next, foe, a);
		catchNow(rom, live, guide, foe.team(), a);
		tmPlan(g, rom, live, foe.team(), a);
		notices(rom, live, guide, next, a, st, a.notices);
		return a;
	}
}
