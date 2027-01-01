#pragma once
// A RomData with nothing in it, for a test to fill in what it needs: no pictures.
#include "nds/model.h"

struct FakeRom : banana::nds::RomData
{
	std::shared_ptr<const banana::nds::Sprite> sprite(uint16_t, bool, uint8_t) const override { return nullptr; }
};
