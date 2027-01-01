#pragma once
// What every test here shares: CHECK and EQ, little-endian bytes, files, a folder of its own to work in, and how it ends
// (report). Each test is one .cpp with a main of its own: what goes wrong is printed and counted, and the rest still runs.
#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

static int checks = 0, fails = 0;

// (what CHECK and EQ are made of)
namespace checking
{
	static void failed(const char* file, int line, const char* what)
	{
		fails++;
		fprintf(stderr, "FAIL %s:%d: %s\n", file, line, what);
	}
	__attribute__((format(printf, 4, 5))) static void failed(const char* file, int line, const char* what, const char* more, ...)
	{
		fails++;
		fprintf(stderr, "FAIL %s:%d: %s: ", file, line, what);
		va_list a;
		va_start(a, more);
		vfprintf(stderr, more, a);
		va_end(a);
		fputc('\n', stderr);
	}

	template <class T> constexpr bool isNumber = std::is_integral_v<T> || std::is_enum_v<T>;
	template <class T> constexpr bool isText = std::is_convertible_v<T, std::string>;
	template <class A, class B> static bool same(const A& a, const B& b)
	{
		if constexpr (isNumber<A> && isNumber<B>) return (long long)a == (long long)b;
		else if constexpr (isText<A> && isText<B>) return std::string(a) == std::string(b);
		else return a == b;
	}
	template <class T> static std::string shown(const T& v)
	{
		if constexpr (isText<T>) return "\"" + std::string(v) + "\"";
		else if constexpr (isNumber<T>) return std::to_string((long long)v);
		else return std::to_string(v);
	}
}

// CHECK(what must be true), or with more to say when it isn't, as printf takes it: CHECK(n > 0, "%d games", n)
#define CHECK(c, ...) do { checks++; if (!(c)) checking::failed(__FILE__, __LINE__, #c __VA_OPT__(,) __VA_ARGS__); } while (0)
// EQ(what it is, what it must be): both are printed when they differ. Numbers and enums of any size compare by their
// value, and texts as texts, without a cast
#define EQ(a, b) do { checks++; const auto a_ = (a); const auto b_ = (b); \
	if (!checking::same(a_, b_)) checking::failed(__FILE__, __LINE__, #a " == " #b, "%s, not %s", checking::shown(a_).c_str(), \
		checking::shown(b_).c_str()); } while (0)

// a test's last line, and its exit status
static int report(const char* name)
{
	fprintf(stderr, "%s: %d checks, %d failed\n", name, checks, fails);
	return fails ? 1 : 0;
}

static double msSince(std::chrono::steady_clock::time_point t)
{
	return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
}

// ---- little-endian bytes, as the games keep them: over what is there (a vector grows to hold them), or added at its end
static void put16(uint8_t* p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t* p, uint32_t v) { put16(p, (uint16_t)v); put16(p + 2, (uint16_t)(v >> 16)); }
static void put16(std::vector<uint8_t>& b, size_t at, uint16_t v) { if (b.size() < at + 2) b.resize(at + 2); put16(&b[at], v); }
static void put32(std::vector<uint8_t>& b, size_t at, uint32_t v) { if (b.size() < at + 4) b.resize(at + 4); put32(&b[at], v); }
static void add16(std::vector<uint8_t>& b, uint16_t v) { put16(b, b.size(), v); }
static void add32(std::vector<uint8_t>& b, uint32_t v) { put32(b, b.size(), v); }
static void add(std::vector<uint8_t>& b, const std::vector<uint8_t>& more) { b.insert(b.end(), more.begin(), more.end()); }

// one of a game's flags (bit 0 of byte 0 is the first), set or cleared
static void setBit(std::vector<uint8_t>& b, size_t n, bool on = true)
{
	if (b.size() <= n / 8) b.resize(n / 8 + 1);
	const uint8_t bit = (uint8_t)(1 << (n % 8));
	if (on) b[n / 8] |= bit; else b[n / 8] &= (uint8_t)~bit;
}

// ---- files (one that can't be read: empty)
static std::vector<uint8_t> readFile(const std::string& path)
{
	std::ifstream f(path, std::ios::binary);
	return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}
static std::string readText(const std::string& path)
{
	std::ifstream f(path, std::ios::binary);
	return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}
static void writeFile(const std::string& path, const std::vector<uint8_t>& b)
{
	std::ofstream(path, std::ios::binary).write((const char*)b.data(), (std::streamsize)b.size());
}
static void writeText(const std::string& path, const std::string& text) { std::ofstream(path, std::ios::binary) << text; }

// a folder of its own for a test, gone with what is in it when the test is done with it
struct TempDir
{
	std::string path;
	TempDir()
	{
		const char* in = getenv("TMPDIR");
		path = std::string(in && *in ? in : "/tmp") + "/companion-test-XXXXXX";
		if (!mkdtemp(&path[0])) { fprintf(stderr, "FAIL no folder to work in: %s\n", path.c_str()); exit(2); }
	}
	~TempDir() { std::error_code e; std::filesystem::remove_all(path, e); }
	TempDir(const TempDir&) = delete;
	TempDir& operator=(const TempDir&) = delete;
};

// ---- the player's own games: a folder of them, from the command line or an environment variable ("": none given)
static std::string folderOf(int argc, char** argv, int i, const char* variable)
{
	const char* v = argc > i ? argv[i] : getenv(variable);
	return v ? v : "";
}
// the files in a folder with this ending, and in the folders in it (deeper: how far down), in order. One that was given
// and isn't there is a mistake, not a reason to check less
static std::vector<std::string> gamesIn(const std::string& dir, const std::string& ending, int deeper = 0)
{
	std::vector<std::string> out;
	if (dir.empty()) return out;
	std::error_code e;
	CHECK(std::filesystem::is_directory(dir, e), "no folder %s", dir.c_str());
	for (auto& f : std::filesystem::directory_iterator(dir, e))
	{
		std::error_code e2;
		// (a folder may be named like a game: "pokemon_gaia_v3.2.gba")
		if (f.is_directory(e2)) { if (deeper > 0) for (auto& g : gamesIn(f.path().string(), ending, deeper - 1)) out.push_back(g); }
		else if (f.path().extension() == ending) out.push_back(f.path().string());
	}
	std::sort(out.begin(), out.end());
	return out;
}
