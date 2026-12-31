#pragma once
// A made-up DS cartridge image, for the tests: files by path, and a small Platinum with enough of them for loadRom (no
// game data in it).
#include "nds/nitro.h"
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace romgen
{
	using banana::nds::nitro::Bytes;
	inline void p16(Bytes& b, size_t at, uint16_t v) { b[at] = (uint8_t)v; b[at + 1] = (uint8_t)(v >> 8); }
	inline void p32(Bytes& b, size_t at, uint32_t v) { p16(b, at, (uint16_t)v); p16(b, at + 2, (uint16_t)(v >> 16)); }
	inline void add(Bytes& b, const Bytes& x) { b.insert(b.end(), x.begin(), x.end()); }
	inline void align(Bytes& b) { while (b.size() % 4) b.push_back(0); }

	inline Bytes narc(const std::vector<Bytes>& members)
	{
		Bytes fat(12 + 8 * members.size(), 0), img;
		memcpy(fat.data(), "BTAF", 4); p32(fat, 4, (uint32_t)fat.size()); p32(fat, 8, (uint32_t)members.size());
		for (size_t i = 0; i < members.size(); i++)
		{
			p32(fat, 12 + 8 * i, (uint32_t)img.size());
			add(img, members[i]);
			p32(fat, 16 + 8 * i, (uint32_t)img.size());
			align(img);
		}
		Bytes o(16, 0), g(8, 0);
		memcpy(o.data(), "NARC", 4); p16(o, 12, 16);
		add(o, fat);
		add(o, { 'B', 'T', 'N', 'F', 16, 0, 0, 0, 4, 0, 0, 0, 0, 0, 1, 0 });
		memcpy(g.data(), "GMIF", 4); p32(g, 4, (uint32_t)(8 + img.size()));
		add(o, g); add(o, img);
		return o;
	}

	// a Gen IV text bank
	inline Bytes textBank(const std::vector<std::string>& lines)
	{
		auto code = [](char c) -> uint16_t
		{
			for (uint16_t i = 1; i < 0x1eb; i++) { const char* s = banana::nds::nitro::gen4Char(i); if (s[0] == c && !s[1]) return i; }
			return 0x1de;
		};
		Bytes b(4 + 8 * lines.size(), 0);
		p16(b, 0, (uint16_t)lines.size());
		for (size_t i = 0; i < lines.size(); i++)
		{
			const size_t len = lines[i].size() + 1;
			p32(b, 4 + 8 * i, (uint32_t)b.size()); p32(b, 8 + 8 * i, (uint32_t)len);
			uint16_t key = (uint16_t)((i + 1) * 596947u);
			for (size_t j = 0; j < len; j++)
			{
				b.resize(b.size() + 2);
				p16(b, b.size() - 2, (uint16_t)((j < len - 1 ? code(lines[i][j]) : 0xffff) ^ key));
				key = (uint16_t)(key + 18749);
			}
		}
		return b;
	}

	inline Bytes rom(const std::string& gameCode, const Bytes& arm9, const std::map<std::string, Bytes>& files)
	{
		struct Dir { std::map<std::string, size_t> dirs; std::map<std::string, Bytes> files; size_t parent = 0; };
		std::vector<Dir> d(1);
		for (auto& f : files)
		{
			size_t cur = 0, s;
			std::string p = f.first;
			while ((s = p.find('/')) != std::string::npos)
			{
				const std::string n = p.substr(0, s);
				p = p.substr(s + 1);
				if (!d[cur].dirs.count(n)) { d[cur].dirs[n] = d.size(); d.push_back(Dir()); d.back().parent = cur; }
				cur = d[cur].dirs[n];
			}
			d[cur].files[p] = f.second;
		}
		std::vector<Bytes> all;
		Bytes fnt(8 * d.size(), 0);
		for (size_t i = 0; i < d.size(); i++)
		{
			p32(fnt, 8 * i, (uint32_t)fnt.size()); p16(fnt, 8 * i + 4, (uint16_t)all.size());
			p16(fnt, 8 * i + 6, (uint16_t)(i ? 0xf000 + d[i].parent : d.size()));
			for (auto& f : d[i].files) { fnt.push_back((uint8_t)f.first.size()); add(fnt, Bytes(f.first.begin(), f.first.end())); all.push_back(f.second); }
			for (auto& s : d[i].dirs)
			{
				fnt.push_back((uint8_t)(0x80 | s.first.size())); add(fnt, Bytes(s.first.begin(), s.first.end()));
				fnt.push_back((uint8_t)s.second); fnt.push_back((uint8_t)(0xf0 | s.second >> 8));
			}
			fnt.push_back(0);
		}
		Bytes r(0x4000, 0);
		memcpy(&r[0], "POKEMON", 7); memcpy(&r[12], gameCode.data(), 4);
		p32(r, 0x20, 0x4000); p32(r, 0x28, 0x02000000); p32(r, 0x2c, (uint32_t)arm9.size());
		add(r, arm9); align(r);
		p32(r, 0x40, (uint32_t)r.size()); p32(r, 0x44, (uint32_t)fnt.size());
		add(r, fnt); align(r);
		const size_t fat = r.size();
		p32(r, 0x48, (uint32_t)fat); p32(r, 0x4c, (uint32_t)(all.size() * 8));
		r.resize(fat + 8 * all.size());
		for (size_t i = 0; i < all.size(); i++) { p32(r, fat + 8 * i, (uint32_t)r.size()); add(r, all[i]); p32(r, fat + 8 * i + 4, (uint32_t)r.size()); }
		return r;
	}

	// a small Platinum whose Pokémon all have this many base HP
	inline Bytes platinum(uint8_t hp)
	{
		std::vector<Bytes> banks(712, textBank({}));
		banks[412] = textBank(std::vector<std::string>(496, "Mon"));
		banks[647] = textBank(std::vector<std::string>(200, "Move"));
		banks[392] = textBank(std::vector<std::string>(20, "Item"));
		banks[433] = textBank({ "Nowhere", "Twinleaf Town" });
		Bytes personal(44, 0);
		personal[0] = hp; personal[6] = personal[7] = 12;
		Bytes arm9(0x1000, 0);
		for (int k = 0; k < 100; k++) p16(arm9, 0x100 + 2 * k, (uint16_t)(k + 1));	// the machines' moves
		for (int m = 0; m < 3; m++)													// the map headers
		{
			const size_t e = 0x400 + 24 * m;
			p16(arm9, e + 10, 1000); p16(arm9, e + 12, 1000); p16(arm9, e + 14, m ? 0 : 0xffff); arm9[e + 18] = 1;
		}
		Bytes enc(424, 0);
		p32(enc, 0, 30);
		for (int k = 0; k < 12; k++) { p32(enc, 4 + 8 * k, 5); p32(enc, 8 + 8 * k, (uint32_t)k + 1); }
		Bytes trainer(20, 0), team(8, 0);
		trainer[3] = 1; p16(team, 2, 5); p16(team, 4, 1);
		return rom("CPUE", arm9, { { "msgdata/pl_msg.narc", narc(banks) },
			{ "poketool/personal/pl_personal.narc", narc(std::vector<Bytes>(496, personal)) },
			{ "poketool/personal/wotbl.narc", narc(std::vector<Bytes>(10, Bytes{ 1, 2, 0xff, 0xff })) },
			{ "poketool/personal/evo.narc", narc(std::vector<Bytes>(10, Bytes{ 4, 0, 16, 0, 2, 0 })) },
			{ "poketool/waza/pl_waza_tbl.narc", narc(std::vector<Bytes>(200, Bytes(16, 1))) },
			{ "itemtool/itemdata/pl_item_data.narc", narc(std::vector<Bytes>(20, Bytes(36, 1))) },
			{ "fielddata/encountdata/pl_enc_data.narc", narc({ enc }) },
			{ "poketool/trainer/trdata.narc", narc({ trainer, trainer }) }, { "poketool/trainer/trpoke.narc", narc({ team, team }) },
			{ "fielddata/maptable/mapname.bin", Bytes(48, 0) } });
	}

	// a HeartGold or SoulSilver by its code, with only its own files' names, or an hg-engine build's too
	inline Bytes heartgold(const std::string& gameCode, bool hgEngine)
	{
		std::map<std::string, Bytes> f = { { "a/0/0/2", Bytes(64, 0) }, { "data/sound/gs_sound_data.sdat", Bytes(64, 0) } };
		if (hgEngine) f["extra/new_move_data.narc"] = f["data/pokepic_m.narc"] = narc({ Bytes(16, 0) });
		return rom(gameCode, Bytes(0x1000, 0), f);
	}
}
