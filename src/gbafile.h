#pragma once
// banana-ui: a GBA game's bytes from the card, for the companions' readers (pokemon.cpp, gamecomp.cpp): a .gba, or the
// one in a .zip or .7z (zip.h).
#include "rombytes.h"
#include "zip.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace banana
{
	// a name's end in any case (suf: in small letters)
	inline bool endsWithI(const std::string& s, const char* suf)
	{
		const size_t n = strlen(suf);
		if (s.size() < n) return false;
		for (size_t i = 0; i < n; i++) if (tolower((unsigned char)s[s.size() - n + i]) != suf[i]) return false;
		return true;
	}
	inline bool isArchive(const std::string& path) { return endsWithI(path, ".zip") || endsWithI(path, ".7z"); }

	// the archive's member that is the game: its first .gba, else its first (-1: it has none)
	inline int gbaMember(const std::vector<rnds::ZipMember>& ms)
	{
		for (size_t i = 0; i < ms.size(); i++) if (endsWithI(ms[i].name, ".gba")) return (int)i;
		return ms.empty() ? -1 : 0;
	}

	// the game's first limit bytes (all of it when it has fewer); empty: it can't be read
	inline std::vector<uint8_t> readGba(const std::string& path, size_t limit)
	{
		std::vector<uint8_t> out;
		if (isArchive(path))
		{
			readZip(path, gbaMember, [&](const uint8_t* p, size_t n)
			{
				out.insert(out.end(), p, p + std::min(n, limit - out.size()));
				return out.size() < limit;
			});
			return out;
		}
		FILE* f = fopen(path.c_str(), "rb");
		if (!f) return out;
		if (fseeko(f, 0, SEEK_END) == 0)
		{
			const long long n = ftello(f);
			if (n > 0) out.resize((size_t)std::min<long long>(n, (long long)limit));
		}
		if (fseeko(f, 0, SEEK_SET) != 0 || fread(out.data(), 1, out.size(), f) != out.size()) out.clear();
		fclose(f);
		return out;
	}
	// the same to keep while the game runs (never null; of no size: it can't be read)
	inline std::shared_ptr<const RomBytes> keepGba(const std::string& path, size_t limit)
	{
		std::shared_ptr<const RomBytes> r;
		if (!isArchive(path)) r = RomBytes::mapFile(path, limit);
		return r ? r : std::make_shared<const RomBytes>(readGba(path, limit));
	}
}
