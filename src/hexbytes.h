#pragma once
// the bytes of a READ_CORE_MEMORY answer as text (" 0f 80", what the readers are fed: complink.cpp) and back. A set is
// up to 10 KB, four times a second for as long as a game runs: by hand, as snprintf and strtoul a byte were nearly all
// of a poll's time
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace banana
{
	inline void putHexBytes(std::string& out, const uint8_t* p, size_t n)
	{
		static const char H[] = "0123456789abcdef";
		const size_t at = out.size();
		out.resize(at + 3 * n);
		char* q = &out[at];
		for (size_t i = 0; i < n; i++) { *q++ = ' '; *q++ = H[p[i] >> 4]; *q++ = H[p[i] & 15]; }
	}

	// the numbers in [s, end), one or two digits each with spaces between, added to out: up to the first that isn't one
	inline void takeHexBytes(const char* s, const char* end, std::vector<uint8_t>& out)
	{
		auto digit = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
		out.reserve(out.size() + (size_t)(end - s) / 3 + 1);
		for (;;)
		{
			while (s < end && *s == ' ') s++;
			int v = s < end ? digit(*s) : -1;
			if (v < 0) return;
			s++;
			for (int d; s < end && (d = digit(*s)) >= 0; s++) if ((v = v << 4 | d) > 0xff) return;
			out.push_back((uint8_t)v);
		}
	}
}
