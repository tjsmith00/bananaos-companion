// banana-ui: reading a GBA Pokémon ROM's texts and pictures (gbarom.h).
#include "gba/gbarom.h"
#include "pokemon.h"

namespace banana::gba
{
	std::string text(const uint8_t* rom, size_t n, long at, size_t max)
	{
		std::string s;
		if (at < 0) return s;
		// (the arguments of the FC control codes: pokeemerald's EXT_CTRL_CODE_*)
		static const uint8_t FC_ARGS[0x19] = { 0, 1, 1, 1, 3, 1, 1, 0, 1, 0, 0, 2, 1, 1, 1, 0, 2, 1, 1, 1, 1, 0, 0, 0, 0 };
		for (size_t i = 0; (size_t)at + i < n && i < max; i++)
		{
			uint8_t b = rom[at + i];
			if (b == 0xff) break;
			if (b == 0xfe || b == 0xfa || b == 0xfb)
			{
				if (!s.empty() && s.back() != ' ' && s.back() != '-') s += ' ';
				continue;
			}
			if (b == 0xfc)
			{
				uint8_t c = (size_t)at + i + 1 < n ? rom[at + i + 1] : 0;
				i += 1 + (c < sizeof FC_ARGS ? FC_ARGS[c] : 0);
				continue;
			}
			if (b == 0xfd) { i++; continue; }	// (a placeholder: the player's name, ...)
			static const char* const LIG[7] = { "PK", "MN", "PO", "Ké", "BL", "OC", "K" };
			if (b >= 0x53 && b <= 0x59) { s += LIG[b - 0x53]; continue; }
			s += pkmn::decodeText(&b, 1);
		}
		while (!s.empty() && s.back() == ' ') s.pop_back();
		return s;
	}

	std::vector<std::vector<uint8_t>> picFrames(const std::vector<uint8_t>& px, size_t max)
	{
		std::vector<std::vector<uint8_t>> out;
		for (size_t f = 0; f < max && f * 0x800 + 0x800 <= px.size(); f++)
		{
			std::vector<uint8_t> fr(64 * 64);
			const uint8_t* d = px.data() + f * 0x800;
			for (int t = 0; t < 64; t++)
				for (int y = 0; y < 8; y++)
					for (int x = 0; x < 8; x++)
						fr[(size_t)((t / 8 * 8 + y) * 64 + t % 8 * 8 + x)] = (uint8_t)(d[t * 32 + y * 4 + x / 2] >> (4 * (x & 1)) & 15);
			out.push_back(std::move(fr));
		}
		return out;
	}
}
