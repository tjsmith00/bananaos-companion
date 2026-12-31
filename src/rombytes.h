#pragma once
// a GBA game's bytes, read only: the file itself mapped, or a copy for one that came out of an archive. The companions
// look things up in it for as long as the game runs; a copy of a file was 16 or 32 MB held beside the emulator's own,
// where a mapped one's pages are the system's to drop and read again.
// (A mapped file cut short while the game runs - written over in place, or its card pulled out - ends the companion
// with SIGBUS at the next look-up there; one replaced by a new file, as rsync does, stays readable.)
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <fcntl.h>
#include <memory>
#include <string>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace banana
{
	class RomBytes
	{
	public:
		explicit RomBytes(std::vector<uint8_t> bytes) : own(std::move(bytes)), p(own.data()), n(own.size()) {}
		~RomBytes() { if (map) munmap(map, n); }
		RomBytes(const RomBytes&) = delete;
		RomBytes& operator=(const RomBytes&) = delete;
		const uint8_t* data() const { return p; }
		size_t size() const { return n; }
		bool mapped() const { return map != nullptr; }
		// the file's first limit bytes, mapped; null when it can't be (not there, empty, a file system without it)
		static std::shared_ptr<const RomBytes> mapFile(const std::string& path, size_t limit)
		{
			const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
			if (fd < 0) return nullptr;
			struct stat st;
			std::shared_ptr<RomBytes> r;
			if (fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0)
			{
				const size_t n = (size_t)std::min<unsigned long long>((unsigned long long)st.st_size, limit);
				void* m = mmap(nullptr, n, PROT_READ, MAP_PRIVATE, fd, 0);
				if (m != MAP_FAILED)
				{
					madvise(m, n, MADV_WILLNEED);	// (read through at once: its CRC-32, the search for its tables)
					r = std::make_shared<RomBytes>(std::vector<uint8_t>());
					r->map = m; r->p = (const uint8_t*)m; r->n = n;
				}
			}
			::close(fd);	// (the mapping stays)
			return r;
		}
	private:
		std::vector<uint8_t> own;
		void* map = nullptr;
		const uint8_t* p;
		size_t n;
	};
}
