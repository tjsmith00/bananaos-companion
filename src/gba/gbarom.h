#pragma once
// banana-ui: reading a GBA Pokémon ROM's bytes: numbers, the pointers its tables are made of, its texts, and the
// pictures' pixels. One place for the readers of its data (pokemon.cpp, pokemap.cpp, gen3rom.cpp, gen3map.cpp,
// expansion.cpp).
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace banana::gba
{
	inline uint16_t le16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
	inline uint32_t le32(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

	// a ROM pointer at rom[at] to len bytes inside the ROM: its offset, -1 not one
	inline long ptrAt(const uint8_t* rom, size_t n, size_t at, size_t len = 1)
	{
		if (at + 4 > n) return -1;
		const uint32_t v = le32(rom + at);
		if (v < 0x08000000u || (size_t)(v - 0x08000000u) + len > n) return -1;
		return (long)(v - 0x08000000u);
	}

	// the game's text at rom[at] (no more than max bytes) as UTF-8: line breaks as spaces (one after a hyphen
	// joined), control codes left out, the PK MN and POKéBLOCK ligatures spelled out
	std::string text(const uint8_t* rom, size_t n, long at, size_t max);

	// a front picture's frames, 64 x 64 one under the other (4 bits a pixel in 8 x 8 tiles), a byte a pixel: no more
	// than max of them
	std::vector<std::vector<uint8_t>> picFrames(const std::vector<uint8_t>& px, size_t max);
}
