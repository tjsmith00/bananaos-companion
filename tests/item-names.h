#pragma once
// An item's name as gba/gen3rom.cpp and gba/expansion.cpp look it up: no names are kept, only a hash of each. For the
// generators of the tables they look in (gba-items-gen, gba-expitems-gen).
#include <cctype>
#include <cstdint>
#include <string>

// a name to compare: letters and digits only, lower case, é as e ("POKé BALL" = "Poké Ball", "KINGS ROCK" = "King's Rock")
static std::string norm(const std::string& s)
{
	std::string o;
	for (size_t i = 0; i < s.size(); i++)
	{
		unsigned char c = (unsigned char)s[i];
		if (c == 0xc3 && i + 1 < s.size() && ((unsigned char)s[i + 1] == 0xa9 || (unsigned char)s[i + 1] == 0x89)) { o += 'e'; i++; continue; }
		if (isalnum(c)) o += (char)tolower(c);
	}
	return o;
}
// FNV-1a
static uint32_t fnv(const std::string& s) { uint32_t h = 2166136261u; for (unsigned char c : s) { h ^= c; h *= 16777619u; } return h; }
