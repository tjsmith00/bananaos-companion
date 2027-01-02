#pragma once
// banana-ui: the DS companion's overlay, the painter's side of the companion overlay (COMPANION-SPEC section 10,
// ~/banana-emu/common/COMPANION-SPEC.md; bovl.h/bovl.c from common, copied as bcomp's are). A DS game takes both panels,
// so the companion has none of its own: banana-ui draws its pages off-screen at the bottom panel's size and hands each
// changed picture to BananaDS through /run/banana/companion-overlay.shm (BANANA_COMPANION_OVERLAY in the game's
// environment). BananaDS blends banana-ui's icon (with its red badge) into the corner of the game's bottom screen; a
// tap on it opens the companion: BananaDS then shows the picture instead of the game's bottom screen and passes every
// touch on that panel here, while the game keeps running with all of its buttons. A tap where the icon was ("Back to
// game") closes it again. The design: docs/superpowers/specs/2026-11-02-nds-pokemon-companion-design.md.
//
// The pages draw on screen 1 of backend() (a SoftBackend of the panel's size: its own, the menu's stays as it was)
// between begin() and end(); end() sends what changed. Nothing is drawn or sent while the companion is closed.
#include "../bovl.h"
#include "../soft.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace banana::nds
{
	struct Rect
	{
		int x = 0, y = 0, w = 0, h = 0;
		bool empty() const { return w <= 0 || h <= 0; }
		bool in(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; }
	};
	// a touch on the companion's picture (its pixels: the bottom panel's), from BananaDS
	struct Touch
	{
		enum Type { DOWN = BOVL_TOUCH_DOWN, MOVE = BOVL_TOUCH_MOVE, UP = BOVL_TOUCH_UP } type = DOWN;
		int x = 0, y = 0;
		uint32_t ms = 0;	// CLOCK_MONOTONIC
	};

	// the icon's corner: top-right. The games put Back/Cancel/close in the bottom-right corner of nearly every touch menu
	// (HGSS party/bag/Pokégear, Gen V menu X and bag arrow, battle submenus) and SoulSilver's touch-only "A Touch" there;
	// the top-right one holds the least (validate-plus, validate-rgds). Pages put Close where it is
	constexpr uint32_t ICON_CORNER = BOVL_CORNER_TR;
	// a tap counts this far past the icon's plate (a fingertip, ~8 mm across, touching it), on both panel sizes
	constexpr float ICON_SLOP_MM = 4.0f;

	class Overlay
	{
	public:
		~Overlay() { close(); }
		// the file BananaOS made for the companion app (its docs/COMPANION-APPS.md), left in place by close(). false: none
		bool attach(const std::string& path);
		void close();
		int width() const { return W; }
		int height() const { return H; }
		float scale() const { return H / 480.0f; }	// CSS px -> panel px (as Settings')

		// BananaDS attached and can show the picture
		bool presenter() const;
		// the picture is on the panel instead of the game's bottom screen (or about to be: the first frame for this
		// opening is drawn and sent as soon as it is seen)
		bool shown() const { return shm && bovl_is_open(shm); }
		uint32_t openSeq() const { return shm ? bovl_open_seq(shm) : 0; }
		void requestOpen(bool open);	// (a page's own Close, or a test: BananaDS opens or closes)

		// the icon over the game: drawn here in BananaOS's look (the accent plate with a cream lip, a page glyph, the red
		// badge with the count when badge > 0), half see-through, in ICON_CORNER
		void setIcon(int badge);
		// whether it is drawn at all (the player's setting); hidden, Close is still where it would be
		void showIcon(bool on) { iconOn = on; }
		// how far around the icon's picture a tap still counts (panel px; BananaDS takes it while closed)
		int iconSlop() const;
		// where the icon is, in picture pixels (BananaDS placed it): Close goes there. Before BananaDS placed it,
		// where it will be
		Rect iconRect() const;

		// the off-screen render target and the frame around a page's drawing
		rnds::Backend& backend() { return *be; }
		void begin();
		void compose();		// the frame's end: the screen composed, what changed marked to send
		// what changed since the last frame sent: false when no slot was free (BananaDS copying the last one): call it
		// again shortly, the picture is kept
		bool send();
		bovl_rect dirtyRect() const { return dirty; }
		bool pending() const { return dirtyPending || seqPending; }

		// the next touch from BananaDS: false when none
		bool pollTouch(Touch& t);
		uint64_t framesSent = 0;

	private:
		bovl_shm* shm = nullptr;
		int W = 0, H = 0;
		std::unique_ptr<SoftBackend> be;
		bovl_rect dirty{ 0, 0, 0, 0 };
		bool dirtyPending = false, seqPending = false;
		uint32_t sentSeq = 0, touchTail = 0;
		int iconW = 0, iconH = 0, iconBadge = -1;
		bool iconOn = true, iconWas = true;	// (as asked, as the file has it)
	};

	// what the companion shows (pages_page.h: the companion's pages)
	class OverlayPage
	{
	public:
		virtual ~OverlayPage() {}
		virtual void opened() {}						// shown again (after an open)
		virtual bool tick(double nowMs) = 0;			// true: something to draw again (new data, an animation)
		// the whole page, on screen 1 of be (beginScreen/endScreen are the overlay's), w x h panel pixels; back: where
		// Close is (the icon's place; a tap there closes without coming here)
		virtual void draw(rnds::Backend& be, int w, int h, const Rect& back) = 0;
		virtual void touch(const Touch& t) = 0;
		virtual bool wantsClose() { return false; }		// a page's own close (a wider Close button)
		virtual int badge() const { return 0; }
		// a piece of work for a quiet moment (no touch for a while, nothing to draw): true when one was done
		virtual bool warm() { return false; }
	};

	// the theme's folder (the Pixelify fonts in <dir>/fonts) for the icon's badge
	void setAssets(const std::string& dir);

	// the companion's loop until done says so (BananaOS tells the app when the game is over): touches to the page, the page
	// drawn and sent while open (at most 60 times a second), the icon's badge. idle: called each turn (the memory reads'
	// pump: CompLink), may be empty. With no presenter there it only looks for one now and then (DraStic never shows a
	// companion): away is called then, in idle's place
	void runUntil(Overlay& ov, OverlayPage& page, const std::function<bool()>& done, const std::function<void(double)>& idle = {},
		const std::function<void()>& away = {});
}
