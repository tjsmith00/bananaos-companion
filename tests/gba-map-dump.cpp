// The region map pictures the companion finds in a GBA Pokémon ROM, for looking at by eye: each one as a PNG, the sections
// of the grids on it outlined (does the grid line up with the map?), with a checksum of it. [grid]: that one's only.
// Never commit its output: it is the game's own data.
//   make build/tests/gba-map-dump && build/tests/gba-map-dump <rom.gba> <out-dir> [grid]
#include "pictures.h"
#include "pokemon.h"
#include "test.h"

using namespace banana::pkmn;

int main(int argc, char** argv)
{
	if (argc < 3) { fprintf(stderr, "usage: %s <rom.gba> <out-dir> [grid]\n", argv[0]); return 2; }
	const int only = argc > 3 ? atoi(argv[3]) : -1;
	const std::vector<uint8_t> rom = readFile(argv[1]);
	RomTables t = findTables(rom.data(), rom.size());
	printf("%s: %zu grids, %zu map pictures\n", argv[1], t.grids.size(), t.mapImages.size());
	for (size_t i = 0; i < t.mapImages.size(); i++)
	{
		auto im = t.mapImages[i];
		uint32_t sum = 2166136261u;
		for (uint8_t b : im.rgba) sum = (sum ^ b) * 16777619u;
		for (size_t g = 0; g < t.grids.size(); g++)
		{
			if (t.gridImage[g] != (int)i || (only >= 0 && only != (int)g)) continue;
			const auto& gr = t.grids[g];
			for (int y = 0; y < gr.h; y++)
				for (int x = 0; x < gr.w; x++)
				{
					int v = gr.cells[y * gr.w + x];
					if (v == t.mapsecNone || v == 0xff) continue;
					for (int k = 0; k < 8; k++)
						for (int e = 0; e < 4; e++)
						{
							int nx = x + (e == 0) - (e == 1), ny = y + (e == 2) - (e == 3);
							bool edge = nx < 0 || ny < 0 || nx >= gr.w || ny >= gr.h || gr.cells[ny * gr.w + nx] != v;
							if (!edge) continue;
							int px = im.cellX + x * 8 + (e == 0 ? 7 : e == 1 ? 0 : k), py = im.cellY + y * 8 + (e == 2 ? 7 : e == 3 ? 0 : k);
							if (px < 0 || py < 0 || px >= im.w || py >= im.h) continue;
							uint8_t* d = &im.rgba[((size_t)py * im.w + px) * 4];
							d[0] = 255; d[1] = 0; d[2] = 255;
						}
				}
		}
		const std::string out = std::string(argv[2]) + "/map-" + std::to_string(i) + ".png";
		std::vector<uint8_t> rgb;
		for (size_t p = 0; p < im.rgba.size(); p += 4) rgb.insert(rgb.end(), { im.rgba[p], im.rgba[p + 1], im.rgba[p + 2] });
		stbi_write_png(out.c_str(), im.w, im.h, 3, rgb.data(), im.w * 3);
		printf("map %zu %dx%d cell origin %d,%d fnv %08x -> %s\n", i, im.w, im.h, im.cellX, im.cellY, sum, out.c_str());
	}
	for (size_t g = 0; g < t.grids.size(); g++)
	{
		std::string secs;
		for (uint8_t v : t.grids[g].cells) if (v != t.mapsecNone && v != 0xff && secs.find(t.mapName(v)) == std::string::npos && secs.size() < 160) 
			{
				char hx[8];
				snprintf(hx, sizeof hx, "=%x,", v);
				secs += t.mapName(v) + hx;
			}
		printf("  grid %zu %dx%d -> picture %d: %s\n", g, t.grids[g].w, t.grids[g].h, t.gridImage[g], secs.c_str());
	}
	return 0;
}
