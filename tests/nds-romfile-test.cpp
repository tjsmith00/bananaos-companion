// the DS Pokémon companion's ROM file (nds/romfile.h): the header of a game kept in a .zip (stored and deflated, the DS
// game not the first member), and the wait for run-bananads' unpacked copy (not there, being unpacked, older than the
// zip, another game's, whole; given up when the game ends); and a GBA game's bytes kept while it runs (gbafile.h: a file
// mapped, an archive's member unpacked)
#include "nds/romfile.h"
#include "gbafile.h"
#include "nds-romgen.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <sys/time.h>
#include <thread>
#include <unistd.h>
#include <vector>
#include <zlib.h>

using namespace banana::nds;
static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void p16(std::vector<uint8_t>& v, uint16_t x) { v.push_back((uint8_t)x); v.push_back((uint8_t)(x >> 8)); }
static void p32(std::vector<uint8_t>& v, uint32_t x) { p16(v, (uint16_t)x); p16(v, (uint16_t)(x >> 16)); }

// a .zip of the given members, each stored or deflated (raw deflate, as zip tools write it)
struct Member { std::string name; std::vector<uint8_t> data; bool deflate; };
static std::vector<uint8_t> makeZip(const std::vector<Member>& ms)
{
	std::vector<uint8_t> out, cd;
	for (auto& m : ms)
	{
		std::vector<uint8_t> body = m.data;
		if (m.deflate)
		{
			z_stream z{};
			deflateInit2(&z, 6, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY);
			body.resize(deflateBound(&z, m.data.size()));
			z.next_in = (Bytef*)m.data.data(); z.avail_in = (uInt)m.data.size();
			z.next_out = body.data(); z.avail_out = (uInt)body.size();
			deflate(&z, Z_FINISH);
			body.resize(z.total_out);
			deflateEnd(&z);
		}
		const uint32_t crc = (uint32_t)crc32(0, m.data.data(), (uInt)m.data.size()), at = (uint32_t)out.size();
		const uint16_t method = m.deflate ? 8 : 0;
		p32(out, 0x04034b50); p16(out, 20); p16(out, 0); p16(out, method); p16(out, 0); p16(out, 0x21);
		p32(out, crc); p32(out, (uint32_t)body.size()); p32(out, (uint32_t)m.data.size()); p16(out, (uint16_t)m.name.size()); p16(out, 0);
		out.insert(out.end(), m.name.begin(), m.name.end());
		out.insert(out.end(), body.begin(), body.end());
		p32(cd, 0x02014b50); p16(cd, 20); p16(cd, 20); p16(cd, 0); p16(cd, method); p16(cd, 0); p16(cd, 0x21);
		p32(cd, crc); p32(cd, (uint32_t)body.size()); p32(cd, (uint32_t)m.data.size()); p16(cd, (uint16_t)m.name.size());
		p16(cd, 0); p16(cd, 0); p16(cd, 0); p16(cd, 0); p32(cd, 0); p32(cd, at);
		cd.insert(cd.end(), m.name.begin(), m.name.end());
	}
	const uint32_t cdAt = (uint32_t)out.size();
	out.insert(out.end(), cd.begin(), cd.end());
	p32(out, 0x06054b50); p16(out, 0); p16(out, 0); p16(out, (uint16_t)ms.size()); p16(out, (uint16_t)ms.size());
	p32(out, (uint32_t)cd.size()); p32(out, cdAt); p16(out, 0);
	return out;
}
static void writeFile(const std::string& p, const std::vector<uint8_t>& v) { std::ofstream(p, std::ios::binary).write((const char*)v.data(), v.size()); }
static void setTime(const std::string& p, time_t t) { struct timeval tv[2] = { { t, 0 }, { t, 0 } }; utimes(p.c_str(), tv); }

// a cartridge image: a header with a game code and title, then some bytes
static std::vector<uint8_t> rom(const char* code, size_t n = 0x4000)
{
	std::vector<uint8_t> v(n);
	for (size_t i = 0x200; i < n; i++) v[i] = (uint8_t)(i * 7);
	memcpy(v.data(), "POKEMON PL", 10);
	memcpy(v.data() + 0x0C, code, 4);
	v[0x1E] = 1;
	return v;
}

// a GBA game's bytes: the same out of the file (mapped) and out of a .zip (a copy), no more than asked for
static void testKeepGba(const std::string& dir)
{
	std::vector<uint8_t> g(70001);	// (not a whole number of pages)
	for (size_t i = 0; i < g.size(); i++) g[i] = (uint8_t)(i * 31 >> 3);
	writeFile(dir + "/g.gba", g);
	writeFile(dir + "/g-s.zip", makeZip({ { "readme.txt", { 'h', 'i' }, false }, { "g.GBA", g, false } }));
	writeFile(dir + "/g-d.zip", makeZip({ { "g.gba", g, true } }));
	for (const char* f : { "/g.gba", "/g-s.zip", "/g-d.zip" })
		for (size_t limit : { (size_t)32 << 20, g.size(), (size_t)0x400 })
		{
			const auto r = banana::keepGba(dir + f, limit);
			CHECK(r->size() == std::min(limit, g.size()) && !memcmp(r->data(), g.data(), r->size()));
			CHECK(r->mapped() == !strcmp(f, "/g.gba"));
		}
	// one replaced by a new file, or taken away, stays as it was for who has it
	const auto was = banana::keepGba(dir + "/g.gba", 32u << 20);
	writeFile(dir + "/new.gba", std::vector<uint8_t>(100, 7));
	CHECK(rename((dir + "/new.gba").c_str(), (dir + "/g.gba").c_str()) == 0);
	CHECK(was->size() == g.size() && !memcmp(was->data(), g.data(), g.size()));
	CHECK(banana::keepGba(dir + "/g.gba", 32u << 20)->size() == 100);
	// nothing to read: no bytes, not null
	writeFile(dir + "/empty.gba", {});
	for (const char* f : { "/empty.gba", "/none.gba", "/none.zip", "" }) { const auto r = banana::keepGba(dir + f, 32u << 20); CHECK(r && r->size() == 0); }
}

int main()
{
	char tmpl[] = "/tmp/nds-romfile-XXXXXX";
	const std::string dir = mkdtemp(tmpl), unz = dir + "/unzipped";
	mkdir(unz.c_str(), 0755);
	testKeepGba(dir);
	const auto pt = rom("CPUE"), hg = rom("IPKE");
	uint8_t h[0x200];

	// plain files, and names: a .zip by its ending in any case
	writeFile(dir + "/plain.nds", pt);
	CHECK(romHeader(dir + "/plain.nds", h) && !memcmp(h, pt.data(), 0x200));
	CHECK(!romZipped(dir + "/plain.nds") && romZipped(dir + "/a.zip") && romZipped(dir + "/A.ZIP") && !romZipped(".zip"));
	writeFile(dir + "/short.nds", std::vector<uint8_t>(0x100));
	CHECK(!romHeader(dir + "/short.nds", h));
	CHECK(!romHeader(dir + "/none.nds", h));

	// zipped: the DS game's header, not the zip's bytes; after a text member; stored and deflated; no DS game in it
	const std::string zs = dir + "/Pokemon - Platinum Version (USA) (Rev 1).zip", zd = dir + "/deflated.ZIP", zn = dir + "/none.zip";
	writeFile(zs, makeZip({ { "readme.txt", { 'h', 'i' }, false }, { "Pokemon - Platinum Version (USA) (Rev 1).nds", pt, false } }));
	writeFile(zd, makeZip({ { "game.NDS", hg, true } }));
	writeFile(zn, makeZip({ { "readme.txt", { 'h', 'i' }, true } }));
	memset(h, 0, sizeof h);
	CHECK(romHeader(zs, h) && !memcmp(h, pt.data(), 0x200));
	CHECK(romHeader(zd, h) && !memcmp(h, hg.data(), 0x200));
	CHECK(!romHeader(zn, h));

	// an hg-engine build, by its file names, plain and zipped; the game itself in the same language isn't one
	for (bool hge : { false, true })
	{
		const auto g = romgen::heartgold("IPKF", hge);
		const std::string f = dir + (hge ? "/hge" : "/french");
		writeFile(f + ".nds", g);
		writeFile(f + "-s.zip", makeZip({ { "game.nds", g, false } }));
		writeFile(f + "-d.zip", makeZip({ { "game.nds", g, true } }));
		CHECK(hgEngineRom(f + ".nds") == hge && hgEngineRom(f + "-s.zip") == hge && hgEngineRom(f + "-d.zip") == hge);
	}
	CHECK(!hgEngineRom(dir + "/plain.nds") && !hgEngineRom(zs) && !hgEngineRom(zn) && !hgEngineRom(dir + "/none.nds"));

	// the unpacked copy's name (run-bananads': the zip's name without its ending)
	CHECK(unzippedPath(zs, unz) == unz + "/Pokemon - Platinum Version (USA) (Rev 1).nds");
	CHECK(unzippedPath("/x/a.b.zip", "/u") == "/u/a.b.nds");

	std::atomic<bool> stop{ false };
	const std::string copy = unzippedPath(zs, unz);
	const time_t now = time(nullptr);
	setTime(zs, now - 100);
	// not there yet: waits, then gives up
	auto t0 = std::chrono::steady_clock::now();
	CHECK(waitUnzipped(zs, unz, pt.data(), stop, 300) == "");
	CHECK(std::chrono::steady_clock::now() - t0 >= std::chrono::milliseconds(300));
	// an older copy (about to be unpacked again), another game's copy under the name, a copy being unpacked: not used
	writeFile(copy, pt); setTime(copy, now - 200);
	CHECK(waitUnzipped(zs, unz, pt.data(), stop, 0) == "");
	writeFile(copy, hg); setTime(copy, now);
	CHECK(waitUnzipped(zs, unz, pt.data(), stop, 0) == "");
	writeFile(copy, pt); setTime(copy, now);
	mkdir((unz + "/.unzip").c_str(), 0755);
	CHECK(waitUnzipped(zs, unz, pt.data(), stop, 0) == "");
	// the unpacking ends while it waits: the copy is taken
	std::thread done([&] { usleep(250000); rmdir((unz + "/.unzip").c_str()); });
	t0 = std::chrono::steady_clock::now();
	CHECK(waitUnzipped(zs, unz, pt.data(), stop, 5000) == copy);
	CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(2000));
	done.join();
	// the same second as the zip counts as not older (busybox's test -nt compares whole seconds)
	setTime(copy, now - 100);
	CHECK(waitUnzipped(zs, unz, pt.data(), stop, 0) == copy);
	// a .7z's copy keeps the date the game has in the archive (7zz x), older than the archive: taken once it has stayed a
	// while (it never was: no pages for a .7z game), not while it may still be last time's, about to be unpacked again
	{
		const std::string sz = dir + "/Platinum.7z", c7 = unzippedPath(sz, unz);
		writeFile(sz, { '7', 'z' }); setTime(sz, now - 100);
		writeFile(c7, pt); setTime(c7, now - 100000);
		CHECK(waitUnzipped(sz, unz, pt.data(), stop, 1000) == "");
		// last time's copy goes, the new one comes: 3 s from then
		std::thread again([&]
		{
			usleep(500000); mkdir((unz + "/.unzip").c_str(), 0755); unlink(c7.c_str());
			usleep(500000); writeFile(c7, pt); setTime(c7, now - 100000); rmdir((unz + "/.unzip").c_str());
		});
		t0 = std::chrono::steady_clock::now();
		CHECK(waitUnzipped(sz, unz, pt.data(), stop, 10000) == c7);
		CHECK(std::chrono::steady_clock::now() - t0 >= std::chrono::milliseconds(3500));
		again.join();
		writeFile(c7, hg); setTime(c7, now - 100000);
		CHECK(waitUnzipped(sz, unz, pt.data(), stop, 3500) == "");	// (another game's under the name)
	}
	// the game ended (run-bananads failed: a full card): the wait stops at once instead of holding the menu
	unlink(copy.c_str());
	std::thread end([&] { usleep(200000); stop = true; });
	t0 = std::chrono::steady_clock::now();
	CHECK(waitUnzipped(zs, unz, pt.data(), stop, 120000) == "");
	CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(1500));
	end.join();

	if (system(("rm -rf '" + dir + "'").c_str()) != 0) {}
	if (fails) { fprintf(stderr, "%d failed\n", fails); return 1; }
	fprintf(stderr, "nds-romfile-test: all passed\n");
	return 0;
}
