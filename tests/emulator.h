#pragma once
// The emulator's side of the memory link, for the tests: answers to the companion's READ_CORE_MEMORY lines.
#include <cstdint>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

// one answer: the bytes at an address, or (none) that there is no memory there
static std::string answerLine(uint32_t addr, const std::vector<uint8_t>& bytes)
{
	char b[32];
	snprintf(b, sizeof b, "READ_CORE_MEMORY %x", addr);
	std::string s = b;
	if (bytes.empty()) s += " -1 no descriptor for address";
	for (uint8_t v : bytes) { snprintf(b, sizeof b, " %02X", v); s += b; }
	return s + "\n";
}

// every line asked, answered with what read(address, length) gives
template <class Read> static std::string answerReads(const std::string& asked, Read read)
{
	std::istringstream in(asked);
	std::string line, out;
	while (std::getline(in, line))
	{
		unsigned addr = 0, len = 0;
		if (sscanf(line.c_str(), "READ_CORE_MEMORY %x %u", &addr, &len) == 2) out += answerLine(addr, read((uint32_t)addr, (size_t)len));
	}
	return out;
}
