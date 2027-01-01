#pragma once
// What a test drew, as PNG files for a look by eye.
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../third_party/stb_image_write.h"
#include "nds/model.h"
#include "soft.h"
#include <string>
#include <vector>

// a screen as it is now
static bool savePng(const banana::SoftBackend& be, int screen, const std::string& path)
{
	const int w = be.width(), h = be.height();
	const uint32_t* p = be.pixels(screen);
	std::vector<uint8_t> rgb;
	rgb.reserve((size_t)w * h * 3);
	for (size_t i = 0; i < (size_t)w * h; i++) rgb.insert(rgb.end(), { (uint8_t)(p[i] >> 16), (uint8_t)(p[i] >> 8), (uint8_t)p[i] });
	return stbi_write_png(path.c_str(), w, h, 3, rgb.data(), w * 3) != 0;
}

// one frame of a Pokémon's picture, what is clear in it left clear
static bool savePng(const banana::nds::Sprite& s, bool shiny, const std::string& path, size_t frame = 0)
{
	std::vector<uint8_t> rgba;
	for (uint8_t c : s.frames[frame])
	{
		const uint32_t v = (shiny ? s.shiny : s.normal)[c];
		rgba.insert(rgba.end(), { (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v, (uint8_t)(c ? 255 : 0) });
	}
	return stbi_write_png(path.c_str(), s.w, s.h, 4, rgba.data(), s.w * 4) != 0;
}
