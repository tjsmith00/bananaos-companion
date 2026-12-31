#pragma once
// banana-ui: the decode cache's bytes (rom.cpp's file on the card, townmap.cpp's part of it): numbers low byte first,
// a text with its length before it. Reading past the end gives zeros and sets ok to false.
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace banana::nds
{
	struct CacheWriter
	{
		std::vector<uint8_t> b;
		void u8(uint8_t v) { b.push_back(v); }
		void u16(uint16_t v) { u8((uint8_t)v); u8((uint8_t)(v >> 8)); }
		void u32(uint32_t v) { u16((uint16_t)v); u16((uint16_t)(v >> 16)); }
		void f(float x) { uint32_t v; memcpy(&v, &x, 4); u32(v); }
		void str(const std::string& s) { u32((uint32_t)s.size()); b.insert(b.end(), s.begin(), s.end()); }
		void strs(const std::vector<std::string>& v) { u32((uint32_t)v.size()); for (auto& s : v) str(s); }
	};
	struct CacheReader
	{
		const uint8_t* p; size_t n, at = 0; bool ok = true;
		bool need(size_t k) { if (!ok || k > n - at) ok = false; return ok; }
		uint8_t u8() { return need(1) ? p[at++] : 0; }
		uint16_t u16() { uint16_t v = u8(); return (uint16_t)(v | u8() << 8); }
		uint32_t u32() { uint32_t v = u16(); return v | (uint32_t)u16() << 16; }
		float f() { uint32_t v = u32(); float x; memcpy(&x, &v, 4); return x; }
		std::string str() { uint32_t k = u32(); if (!need(k)) return ""; std::string s((const char*)p + at, k); at += k; return s; }
		size_t count(size_t each) { uint32_t k = u32(); if (!ok || (each && k > (n - at) / each)) { ok = false; return 0; } return k; }
		std::vector<std::string> strs() { std::vector<std::string> v(count(4)); for (auto& s : v) s = str(); return v; }
	};
}
