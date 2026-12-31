// banana-ui: where the DS Pokémon companion finds the game's cartridge image (romfile.h).
#include "nds/romfile.h"
#include "nds/nitro.h"
#include "nds/rom.h"
#include "zip.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace banana::nds
{
	static bool endsWith(const std::string& s, const char* e)
	{
		const size_t n = strlen(e);
		return s.size() > n && !strcasecmp(s.c_str() + s.size() - n, e);
	}

	// the first DS game in a .zip (run-bananads takes the first too: a DSi game's .dsi or .cia as well)
	static int zippedGame(const std::vector<rnds::ZipMember>& ms)
	{
		for (size_t i = 0; i < ms.size(); i++)
			if (endsWith(ms[i].name, ".nds") || endsWith(ms[i].name, ".dsi") || endsWith(ms[i].name, ".cia")) return (int)i;
		return -1;
	}

	bool romZipped(const std::string& path) { return endsWith(path, ".zip") || endsWith(path, ".7z"); }

	bool romHeader(const std::string& path, uint8_t hdr[0x200])
	{
		if (!romZipped(path))
		{
			std::ifstream f(path, std::ios::binary);
			return f.read((char*)hdr, 0x200) && f.gcount() == 0x200;
		}
		// the DS game in it, streamed only as far as the header (a tester's Platinum .zip showed no companion: the zip's own bytes were read as a header)
		std::vector<uint8_t> h;
		readZip(path, zippedGame, [&](const uint8_t* p, size_t n)
		{
			h.insert(h.end(), p, p + std::min(n, 0x200 - h.size()));
			return h.size() < 0x200;
		});
		if (h.size() != 0x200) return false;
		memcpy(hdr, h.data(), 0x200);
		return true;
	}

	bool hgEngineRom(const std::string& path)
	{
		nitro::Rom rom;
		if (!romZipped(path)) return rom.open(path) && hgEngine(rom);
		// as far as the end of its two file tables (after the code: the first few MB), which the header places
		static const uint64_t MOST = 48u << 20;
		nitro::Bytes b;
		uint64_t upTo = 0x200;
		readZip(path, zippedGame, [&](const uint8_t* p, size_t n)
		{
			while (n && b.size() < upTo)
			{
				const size_t k = (size_t)std::min<uint64_t>(n, upTo - b.size());
				b.insert(b.end(), p, p + k);
				p += k; n -= k;
				if (b.size() == 0x200)
					upTo = std::max<uint64_t>((uint64_t)nitro::rd32(&b[0x40]) + nitro::rd32(&b[0x44]), (uint64_t)nitro::rd32(&b[0x48]) + nitro::rd32(&b[0x4c]));
			}
			return b.size() < upTo && upTo <= MOST;
		});
		return b.size() >= 0x200 && b.size() == upTo && rom.openMemory(std::move(b)) && hgEngine(rom);
	}

	std::string unzippedPath(const std::string& zip, const std::string& unzipDir)
	{
		// (run-bananads: N=${ROM##*/}; N=$C/${N%.*}.nds)
		std::string base = zip.substr(zip.find_last_of('/') + 1);
		base = base.substr(0, base.find_last_of('.'));
		return unzipDir + "/" + base + ".nds";
	}

	std::string waitUnzipped(const std::string& zip, const std::string& unzipDir, const uint8_t hdr[0x200],
		const std::atomic<bool>& stop, int timeoutMs)
	{
		const std::string path = unzippedPath(zip, unzipDir), busy = unzipDir + "/.unzip";
		// (a .7z's copy has the date the game had in the archive, 7zz's way: nearly always older than the archive, so it was
		// never taken and the game had no pages. run-bananads takes such a copy for an old one at every start, removes it
		// within moments and unpacks it again: the one that stays is the one it runs)
		const bool keepsDate = endsWith(zip, ".7z");
		int there = 0;	// how long it has been there, nothing being unpacked (ms)
		for (int waited = 0; ; waited += 100)
		{
			struct stat ns {}, zs {}, us {};
			// (the copy's time is when run-bananads unpacked it - busybox's unzip gives it the time of unpacking, checked on
			// the Plus - so a copy older than the zip is about to be unpacked again: whole seconds, as busybox's test -nt.
			// The header check covers a zip renamed onto another game's name)
			const bool whole = stat(path.c_str(), &ns) == 0 && ns.st_size > 0x200 && stat(busy.c_str(), &us) != 0 && stat(zip.c_str(), &zs) == 0;
			there = whole ? there + 100 : 0;
			if (whole && (zs.st_mtime <= ns.st_mtime || (keepsDate && there > 3000)))
			{
				uint8_t h[0x200];
				if (romHeader(path, h) && !memcmp(h, hdr, 0x200)) return path;
			}
			if (stop || waited >= timeoutMs) return "";
			usleep(100000);
		}
	}
}
