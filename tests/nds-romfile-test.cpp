// The DS Pokémon companion's ROM file (nds/romfile.h): the header of a game kept in a .zip (stored and deflated, the DS
// game not the first member), and the wait for run-bananads' unpacked copy (not there, being unpacked, older than the
// zip, another game's, whole; given up when the game ends); and a GBA game's bytes kept while it runs (gbafile.h: a file
// mapped, an archive's member unpacked)
#include "nds/romfile.h"
#include "gbafile.h"
#include "nds-romgen.h"
#include "test.h"
#include <cstring>
#include <functional>
#include <sys/stat.h>
#include <sys/time.h>
#include <thread>
#include <unistd.h>
#include <zlib.h>

using namespace banana::nds;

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
		const std::vector<uint8_t> name(m.name.begin(), m.name.end());
		add32(out, 0x04034b50); add16(out, 20); add16(out, 0); add16(out, method); add16(out, 0); add16(out, 0x21);
		add32(out, crc); add32(out, (uint32_t)body.size()); add32(out, (uint32_t)m.data.size()); add16(out, (uint16_t)name.size()); add16(out, 0);
		add(out, name);
		add(out, body);
		add32(cd, 0x02014b50); add16(cd, 20); add16(cd, 20); add16(cd, 0); add16(cd, method); add16(cd, 0); add16(cd, 0x21);
		add32(cd, crc); add32(cd, (uint32_t)body.size()); add32(cd, (uint32_t)m.data.size()); add16(cd, (uint16_t)name.size());
		add16(cd, 0); add16(cd, 0); add16(cd, 0); add16(cd, 0); add32(cd, 0); add32(cd, at);
		add(cd, name);
	}
	const uint32_t cdAt = (uint32_t)out.size();
	add(out, cd);
	add32(out, 0x06054b50); add16(out, 0); add16(out, 0); add16(out, (uint16_t)ms.size()); add16(out, (uint16_t)ms.size());
	add32(out, (uint32_t)cd.size()); add32(out, cdAt); add16(out, 0);
	return out;
}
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

// plain files, and names: a .zip by its ending in any case
static void testPlain(const std::string& dir, const std::vector<uint8_t>& pt)
{
	uint8_t h[0x200];
	writeFile(dir + "/plain.nds", pt);
	CHECK(romHeader(dir + "/plain.nds", h) && !memcmp(h, pt.data(), 0x200));
	CHECK(!romZipped(dir + "/plain.nds") && romZipped(dir + "/a.zip") && romZipped(dir + "/A.ZIP") && !romZipped(".zip"));
	writeFile(dir + "/short.nds", std::vector<uint8_t>(0x100));
	CHECK(!romHeader(dir + "/short.nds", h));
	CHECK(!romHeader(dir + "/none.nds", h));
	CHECK(!hgEngineRom(dir + "/plain.nds") && !hgEngineRom(dir + "/none.nds"));
}

// zipped: the DS game's header, not the zip's bytes; after a text member; stored and deflated; no DS game in it
static void testZipped(const std::string& dir, const std::vector<uint8_t>& pt, const std::vector<uint8_t>& hg)
{
	uint8_t h[0x200] = {};
	const std::string zs = dir + "/stored.zip", zd = dir + "/deflated.ZIP", zn = dir + "/none.zip";
	writeFile(zs, makeZip({ { "readme.txt", { 'h', 'i' }, false }, { "game.nds", pt, false } }));
	writeFile(zd, makeZip({ { "game.NDS", hg, true } }));
	writeFile(zn, makeZip({ { "readme.txt", { 'h', 'i' }, true } }));
	CHECK(romHeader(zs, h) && !memcmp(h, pt.data(), 0x200));
	CHECK(romHeader(zd, h) && !memcmp(h, hg.data(), 0x200));
	CHECK(!romHeader(zn, h));
	CHECK(!hgEngineRom(zs) && !hgEngineRom(zn));
}

// an hg-engine build, by its file names, plain and zipped; the game itself in the same language isn't one
static void testHgEngine(const std::string& dir)
{
	for (bool hge : { false, true })
	{
		const auto g = romgen::heartgold("IPKF", hge);
		const std::string f = dir + (hge ? "/hge" : "/french");
		writeFile(f + ".nds", g);
		writeFile(f + "-s.zip", makeZip({ { "game.nds", g, false } }));
		writeFile(f + "-d.zip", makeZip({ { "game.nds", g, true } }));
		CHECK(hgEngineRom(f + ".nds") == hge && hgEngineRom(f + "-s.zip") == hge && hgEngineRom(f + "-d.zip") == hge);
	}
}

// the wait for run-bananads' unpacked copy of a .zip or .7z: each in a folder of its own, so that those that take seconds
// can go on at the same time
struct Unpacking
{
	TempDir dir;
	std::atomic<bool> stop{ false };
	const time_t now = time(nullptr);
	const std::vector<uint8_t> game;
	const std::string zip, unz = dir.path + "/unzipped", busy = unz + "/.unzip", copy;
	std::string got;		// what wait gave
	double ms = 0;			// and after how long
	Unpacking(const std::string& name, const std::vector<uint8_t>& g) : game(g), zip(dir.path + "/" + name), copy(unzippedPath(zip, unz))
	{
		mkdir(unz.c_str(), 0755);
		writeFile(zip, { 'z' });
		setTime(zip, now - 100);
	}
	void put(const std::vector<uint8_t>& g, time_t t) { writeFile(copy, g); setTime(copy, t); }
	void unpacking(bool on) { if (on) mkdir(busy.c_str(), 0755); else rmdir(busy.c_str()); }
	const std::string& wait(int timeoutMs)
	{
		const auto t0 = std::chrono::steady_clock::now();
		got = waitUnzipped(zip, unz, game.data(), stop, timeoutMs);
		ms = msSince(t0);
		return got;
	}
	// wait, while something else happens: each step after so many ms
	void waitWhile(int timeoutMs, const std::vector<std::pair<int, std::function<void()>>>& steps)
	{
		std::thread t([&] { for (auto& s : steps) { std::this_thread::sleep_for(std::chrono::milliseconds(s.first)); s.second(); } });
		wait(timeoutMs);
		t.join();
	}
};

static void testWait(const std::vector<uint8_t>& pt, const std::vector<uint8_t>& hg)
{
	// the unpacked copy's name (run-bananads': the zip's name without its ending)
	CHECK(unzippedPath("/roms/Pokemon - Platinum Version (USA) (Rev 1).zip", "/u") == "/u/Pokemon - Platinum Version (USA) (Rev 1).nds");
	CHECK(unzippedPath("/x/a.b.zip", "/u") == "/u/a.b.nds");

	// not there yet: waits, then gives up
	Unpacking z("Platinum (USA).zip", pt);
	CHECK(z.wait(300) == "");
	CHECK(z.ms >= 300, "%.0f ms", z.ms);
	// an older copy (about to be unpacked again), another game's copy under the name, a copy being unpacked: not used
	z.put(pt, z.now - 200);
	CHECK(z.wait(0) == "");
	z.put(hg, z.now);
	CHECK(z.wait(0) == "");
	z.put(pt, z.now);
	z.unpacking(true);
	CHECK(z.wait(0) == "");
	// the unpacking ends while it waits: the copy is taken
	z.waitWhile(5000, { { 250, [&] { z.unpacking(false); } } });
	CHECK(z.got == z.copy);
	CHECK(z.ms < 2000, "%.0f ms", z.ms);
	// the same second as the zip counts as not older (busybox's test -nt compares whole seconds)
	setTime(z.copy, z.now - 100);
	CHECK(z.wait(0) == z.copy);
	// the game ended (run-bananads failed: a full card): the wait stops at once instead of holding the menu
	unlink(z.copy.c_str());
	z.waitWhile(120000, { { 200, [&] { z.stop = true; } } });
	CHECK(z.got == "");
	CHECK(z.ms < 1500, "%.0f ms", z.ms);
}

// a .7z's copy keeps the date the game has in the archive (7zz x), older than the archive: taken once it has stayed a
// while (it never was: no pages for a .7z game), not while it may still be last time's, about to be unpacked again
static void testWait7z(const std::vector<uint8_t>& pt, const std::vector<uint8_t>& hg)
{
	Unpacking fresh("Platinum.7z", pt), again("Platinum.7z", pt), other("Platinum.7z", pt);
	const time_t old = fresh.now - 100000;
	fresh.put(pt, old); again.put(pt, old); other.put(hg, old);
	std::thread a([&] { fresh.wait(1000); });
	// last time's copy goes, the new one comes: 3 s from then
	std::thread b([&]
	{
		again.waitWhile(10000, { { 1000, [&] { again.unpacking(true); unlink(again.copy.c_str()); } },
			{ 500, [&] { again.put(pt, old); again.unpacking(false); } } });
	});
	std::thread c([&] { other.wait(3500); });
	a.join(); b.join(); c.join();
	CHECK(fresh.got == "");
	CHECK(again.got == again.copy);
	CHECK(again.ms >= 4000, "%.0f ms", again.ms);
	CHECK(other.got == "");	// (another game's under the name)
}

int main()
{
	TempDir dir;
	const auto pt = rom("CPUE"), hg = rom("IPKE");
	testKeepGba(dir.path);
	testPlain(dir.path, pt);
	testZipped(dir.path, pt, hg);
	testHgEngine(dir.path);
	testWait(pt, hg);
	testWait7z(pt, hg);
	return report("nds-romfile-test");
}
