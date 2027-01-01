// The software backend's background copy (soft.h: a screen's first draws kept composed when they stay the same) must
// never stand in for another screen's draws: after invalidate() (a game gave the panel back) the next frame is the new
// draws only. Found 2026-11-03 on the RG DS Plus: the GBA companion's pages lingered on the bottom panel after the game,
// the library drawn over them in pieces.
#include "soft.h"
#include "test.h"

using namespace banana;

static const int W = 160, H = 120;
static const rnds::Color GREEN(0, 1, 0, 1), RED(1, 0, 0, 1), BLUE(0, 0, 1, 1), WHITE(1, 1, 1, 1);

static void frame(SoftBackend& be, const rnds::Color& back, const rnds::Color& top, float x)
{
	be.beginScreen(0);
	be.fill(0, 0, W, H, back);		// two full-screen layers: a background worth keeping composed
	be.fill(0, 0, W, H, back);
	be.fill(x, 10, 8, 8, top);		// something small that moves
	be.endScreen();
}
// a page that stays the same long enough for its background to be kept (the companion's, during a game)
static void keepPage(SoftBackend& be) { for (int i = 0; i < 200; i++) frame(be, GREEN, RED, (float)(i % 2)); }
static uint32_t colourAt(const SoftBackend& be, int x, int y) { return be.pixels(0)[y * W + x] & 0xffffff; }

int main()
{
	SoftBackend be(W, H);
	keepPage(be);
	EQ(colourAt(be, 80, 60), 0x00ff00);
	// the game gives the panel back: everything again, another screen's draws (the library)
	be.invalidate();
	frame(be, BLUE, WHITE, 100);
	EQ(colourAt(be, 80, 60), 0x0000ff);
	EQ(colourAt(be, W - 1, H - 1), 0x0000ff);
	EQ(colourAt(be, 104, 14), 0xffffff);
	// and the frames after it (drawn by what changed) stay the new screen's
	for (int i = 0; i < 5; i++) frame(be, BLUE, WHITE, 100 + (float)i);
	EQ(colourAt(be, 80, 60), 0x0000ff);
	EQ(colourAt(be, 101, 14), 0x0000ff);	// (where the small one was)
	// a new screen without invalidate (the same backend drawn by another view): its own background, never the old one
	keepPage(be);
	frame(be, BLUE, WHITE, 50);
	EQ(colourAt(be, 80, 60), 0x0000ff);
	return report("soft-base-test");
}
