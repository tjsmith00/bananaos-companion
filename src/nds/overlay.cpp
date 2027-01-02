// banana-ui: the DS companion's overlay (overlay.h).
#include "overlay.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <unistd.h>

namespace banana::nds
{
	using rnds::Bitmap;
	using rnds::Color;

	static double monoMs()
	{
		timespec t;
		clock_gettime(CLOCK_MONOTONIC, &t);
		return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
	}

	// ---- the file ----

	bool Overlay::attach(const std::string& path)
	{
		close();
		shm = bovl_open(path.c_str());
		if (!shm) return false;
		W = (int)shm->width;
		H = (int)shm->height;
		be = std::make_unique<SoftBackend>(W, H);
		bovl_painter_start(shm);
		dirty = { 0, 0, 0, 0 };
		dirtyPending = seqPending = false;
		sentSeq = 0;
		touchTail = 0;
		iconBadge = -1;
		iconW = iconH = 0;
		framesSent = 0;
		return true;
	}

	void Overlay::close()
	{
		if (!shm) return;
		bovl_painter_stop(shm);
		bovl_unmap(shm);
		shm = nullptr;
		be.reset();
	}

	bool Overlay::presenter() const
	{
		return shm && __atomic_load_n(&shm->presenter_state, __ATOMIC_ACQUIRE) == BOVL_PRESENTER_READY;
	}

	void Overlay::requestOpen(bool open)
	{
		if (shm) bovl_request_open(shm, open ? 1 : 0);
	}

	// ---- the icon: the mockup's (icon-rgds-badge.png) at the panel's scale ----

	static Bitmap box(int w, int h, float radius, Color bg, float border = 0, Color edge = Color(), int* ox = nullptr, int* oy = nullptr,
		const std::vector<rnds::Shadow>& shadows = {})
	{
		rnds::BoxStyle st;
		st.radius = radius;
		st.bg = bg;
		st.border = border;
		st.borderColor = edge;
		st.shadows = shadows;
		rnds::PaintedBox pb = rnds::paintBox(st, w, h);
		if (ox) *ox = pb.originX;
		if (oy) *oy = pb.originY;
		return pb.bmp;
	}

	// coverage (A8) to straight-alpha RGBA in one colour
	static Bitmap tint(const Bitmap& a8, uint32_t rgb)
	{
		Bitmap o;
		o.w = a8.w;
		o.h = a8.h;
		o.px.resize((size_t)o.w * o.h * 4);
		for (size_t i = 0; i < (size_t)o.w * o.h; i++)
		{
			o.px[i * 4] = (uint8_t)(rgb >> 16);
			o.px[i * 4 + 1] = (uint8_t)(rgb >> 8);
			o.px[i * 4 + 2] = (uint8_t)rgb;
			o.px[i * 4 + 3] = a8.px[i];
		}
		return o;
	}

	static std::string assetsDir = "/usr/share/banana/rnds";
	static std::shared_ptr<rnds::Font> badgeFont;
	void setAssets(const std::string& dir)
	{
		if (dir == assetsDir) return;
		assetsDir = dir;
		badgeFont = nullptr;
	}
	static std::shared_ptr<rnds::Font> font()
	{
		if (!badgeFont) badgeFont = rnds::Font::load(assetsDir + "/fonts/PixelifySans-Medium.ttf");
		return badgeFont;
	}

	// a line of text as an A8 bitmap at size (CSS px) drawn at scale k; pad: where its pen origin is in it
	static Bitmap textA8(const std::string& t, float size, float k, int& padX, int& padY, float& width)
	{
		rnds::TextStyle st;
		st.font = font();
		st.size = size;
		if (!st.font || t.empty()) return Bitmap();
		rnds::TextLine l = rnds::layoutLine(rnds::utf8to32(t), st);
		rnds::TextBitmap tb = rnds::renderLine(l, st, k, st.font->ascent(size));
		padX = tb.padX;
		padY = tb.padY;
		width = l.width * k;
		return tb.bmp;
	}

	// the companion's icon (the accent plate with a cream lip, a page glyph, the red badge with the count when badge > 0)
	// at scale k (CSS px -> device px): straight RGBA
	static Bitmap iconPicture(float k, int badge)
	{
		const int S = (int)std::lround(44 * k), O = (int)std::lround(9 * k), D = (int)std::lround(3 * k);
		// the plate in ICON_CORNER itself (the top-right one), the badge over its inner corner, down and left, so the badge
		// never hangs off the panel
		const int plateX = O, plateY = 0;
		Bitmap pic;
		pic.w = O + S;
		pic.h = S + std::max(O, D);
		pic.px.assign((size_t)pic.w * pic.h * 4, 0);
		const Color cream(236 / 255.0f, 228 / 255.0f, 210 / 255.0f, 1), ink = Color::hex(0x1c1b21);
		int ox, oy;
		// the plate: the theme's accent, a cream lip, a drop under it; see-through so the game shows under the corner
		Color plate = Color::hex(rnds::accent.base, 0.75f);
		Color edge = cream;
		edge.a = 0.86f;
		Bitmap b = box(S, S, 10 * k, plate, std::max(1.0f, std::round(3 * k)), edge, &ox, &oy,
			{ rnds::Shadow{ 0, (float)D, 0, Color(12 / 255.0f, 11 / 255.0f, 15 / 255.0f, 0.6f), false } });
		rnds::blit(pic, b, plateX - ox, plateY - oy);
		// the glyph: two pages, the front one with three lines (the companion's pages)
		Color back = ink;
		back.a = 0.9f;
		rnds::blit(pic, box((int)std::lround(18 * k), (int)std::lround(22 * k), 0, back), plateX + (int)std::lround(12 * k), plateY + (int)std::lround(10 * k));
		Color page = cream;
		page.a = 0.94f;
		rnds::blit(pic, box((int)std::lround(18 * k), (int)std::lround(22 * k), 0, page), plateX + (int)std::lround(16 * k), plateY + (int)std::lround(14 * k));
		for (int i = 0; i < 3; i++)
			rnds::blit(pic, box((int)std::lround(12 * k), std::max(1, (int)std::lround(2 * k)), 0, ink),
				plateX + (int)std::lround(19 * k), plateY + (int)std::lround((19 + 5 * i) * k));
		// the badge: a red dot with the count over the plate's inner corner
		if (badge > 0)
		{
			const int B = (int)std::lround(22 * k);
			const int bx = 0, by = S + O - B;
			rnds::blit(pic, box(B, B, B / 2.0f, Color::hex(0xe8574d), std::max(1.0f, std::round(2 * k)), cream), bx, by);
			int px = 0, py = 0;
			float tw = 0;
			const std::string n = badge > 9 ? "9+" : std::to_string(badge);
			Bitmap t = textA8(n, badge > 9 ? 12 : 15, k, px, py, tw);
			if (!t.empty())
			{
				rnds::TextStyle st;
				st.font = font();
				const float asc = st.font ? st.font->ascent(badge > 9 ? 12 : 15) * k : 0, desc = st.font ? st.font->descent(badge > 9 ? 12 : 15) * k : 0;
				rnds::blit(pic, tint(t, 0xffffff), bx + (int)std::lround((B - tw) / 2) - px, by + (int)std::lround((B - (asc + desc)) / 2) - py);
			}
		}
		return pic;
	}

	void Overlay::setIcon(int badge)
	{
		if (!shm) return;
		badge = iconOn ? std::max(0, badge) : 0;	// (hidden: no picture made for each new count)
		if (badge == iconBadge && iconOn == iconWas && iconW) return;
		iconBadge = badge;
		iconWas = iconOn;
		const float k = scale();
		const Bitmap pic = iconPicture(k, badge);
		// premultiplied 0xAARRGGBB for the file
		std::vector<uint32_t> px((size_t)pic.w * pic.h);
		for (size_t i = 0; i < px.size(); i++)
		{
			const uint32_t a = pic.px[i * 4 + 3];
			const uint32_t r = (pic.px[i * 4] * a + 127) / 255, g = (pic.px[i * 4 + 1] * a + 127) / 255, bl = (pic.px[i * 4 + 2] * a + 127) / 255;
			px[i] = a << 24 | r << 16 | g << 8 | bl;
		}
		iconW = pic.w;
		iconH = pic.h;
		// in its corner, 2 px in; taps reach iconSlop() around the picture (BananaDS: while closed)
		bovl_set_icon(shm, px.data(), (uint32_t)pic.w, (uint32_t)pic.h, iconOn, (uint32_t)badge, ICON_CORNER,
			(uint32_t)std::lround(2 * k), (uint32_t)iconSlop());
	}

	int Overlay::iconSlop() const
	{
		// a fingertip is ~8 mm across: a tap whose finger touches the plate counts, so the tap area reaches half of that
		// (4 mm) past the plate's edge. The picture already holds the badge's room (9 px of the look) on the plate's inner
		// sides; the slop is what is still missing to 4 mm (BananaDS takes it only while closed: open, around the icon is
		// the page)
		// (the panels' width, from the board's device trees: RG DS 81 mm at 640 px, RG DS Plus 87 mm at 1024 px)
		const float k = scale();
		const int fromPlate = (int)std::lround(ICON_SLOP_MM * W / (W >= 1024 ? 87.0 : 81.0));
		return std::max((int)std::lround(6 * k), fromPlate - (int)std::lround(9 * k));
	}

	Rect Overlay::iconRect() const
	{
		if (!shm) return Rect();
		const bovl_rect r = shm->icon_rect;
		if (r.w > 0 && r.h > 0) return Rect{ r.x, r.y, r.w, r.h };
		const int m = (int)std::lround(2 * scale());
		return Rect{ W - m - iconW, m, iconW, iconH };
	}

	// ---- frames ----

	void Overlay::begin()
	{
		be->beginScreen(1);
	}

	void Overlay::compose()
	{
		be->endScreen();
		const Damage d = be->takeDamage(1);
		if (!d.empty())
		{
			dirty = bovl_union(dirty, bovl_rect{ d.x0, d.y0, d.x1 - d.x0, d.y1 - d.y0 });
			dirtyPending = true;
		}
	}

	bool Overlay::send()
	{
		if (!shm) return false;
		const uint32_t seq = openSeq();
		seqPending = seq != sentSeq;
		if (!dirtyPending && !seqPending) return true;
		// (a new opening with nothing changed still gets its own frame: BananaDS shows only a picture made for it)
		if (!bovl_paint_xrgb(shm, be->pixels(1), (uint32_t)W, dirty, seq)) return false;
		framesSent++;
		dirty = { 0, 0, 0, 0 };
		dirtyPending = seqPending = false;
		sentSeq = seq;
		return true;
	}

	bool Overlay::pollTouch(Touch& t)
	{
		bovl_touch b;
		if (!shm || !bovl_touch_next(shm, &touchTail, &b, nullptr)) return false;
		t.type = (Touch::Type)b.type;
		t.x = b.x;
		t.y = b.y;
		t.ms = b.ms;
		return true;
	}

	// ---- the loop ----

	void runUntil(Overlay& ov, OverlayPage& page, const std::function<bool()>& done, const std::function<void(double)>& idle, const std::function<void()>& away)
	{
		// (BANANA_NDS_PERFLOG=<file>: a line per loop turn that did any work, for the companion's speed checks: the time
		// (CLOCK_MONOTONIC ms), then the stages' times in us: idle (the Session), touches (count, the newest one's age in ms), tick,
		// draw (the page's draw calls), compose (the backend's), send (convert + copy into the file), the rectangle
		// sent, the gap since the last picture)
		// (the menu runs from an init script: on a handheld the file /run/banana/nds-perflog holding the log's path does
		// the same; /run is gone at the next boot)
		FILE* perf = nullptr;
		std::string perfPath;
		if (const char* pl = getenv("BANANA_NDS_PERFLOG")) perfPath = pl;
		else { std::ifstream f("/run/banana/nds-perflog"); std::getline(f, perfPath); }
		if (!perfPath.empty() && (perf = fopen(perfPath.c_str(), "w"))) setvbuf(perf, nullptr, _IOLBF, 0);
		double lastPic = 0;
		const double started = monoMs();
		uint32_t seenSeq = ov.openSeq();
		bool wasShown = false, want = true;
		double lastTouch = -1e9;
		double lastDraw = 0;
		const char* CMD = "/run/banana/companion-cmd";	// (tests over SSH: "open", "close", "tap x y"; looked for 4 times a second)
		double cmdAt = -1e9;
		for (;;)
		{
			if (done()) break;
			if (!ov.presenter())
			{
				if (away) away();
				ov.setIcon(page.badge());
				// (10 s without one: an emulator that has none, or a game that takes long to start)
				usleep(monoMs() - started < 10000 || ov.framesSent ? 20000 : 250000);
				continue;
			}
			const double now = monoMs();
			if (idle) idle(now);
			const double tIdle = monoMs();
			ov.setIcon(page.badge());
			int nTouch = 0;
			uint32_t newestTouch = 0;
			const bool cmdDue = now - cmdAt >= 250;
			if (cmdDue) cmdAt = now;
			if (cmdDue && access(CMD, F_OK) == 0)
			{
				std::ifstream f(CMD);
				std::string c;
				f >> c;
				unlink(CMD);
				if (c == "open" || c == "close") ov.requestOpen(c == "open");
				else if (c == "tap")
				{
					Touch t;
					f >> t.x >> t.y;
					t.type = Touch::DOWN;
					page.touch(t);
					t.type = Touch::UP;
					page.touch(t);
					want = true;
				}
			}
			const bool shown = ov.shown();
			if (shown && (!wasShown || ov.openSeq() != seenSeq))
			{
				seenSeq = ov.openSeq();
				page.opened();
				want = true;
			}
			wasShown = shown;
			Touch t;
			while (ov.pollTouch(t))
			{
				page.touch(t);
				want = true;
				nTouch++;
				newestTouch = t.ms;
				lastTouch = now;
			}
			const double tTouch = monoMs();
			if (page.wantsClose()) ov.requestOpen(false);
			const bool ticked = page.tick(now);
			if (ticked) want = true;
			const double tTick = monoMs();
			double tDraw = tTick, tComp = tTick, tSend = tTick;
			bool pic = false;
			bovl_rect sentRect{ 0, 0, 0, 0 };
			// a look a frame, so a tap on the icon and the first touch on a page are answered within one (neither has a
			// wake-up of its own: at 50 ms it was 32-43 ms on the RG DS before the first picture was even begun); every 4 ms
			// while a finger is about, for BananaDS's touches. (It was 8 ms closed and 4 open all the time: 120-250
			// wake-ups a second for as long as a game ran)
			int timeout = shown && now - lastTouch < 2000 ? 4 : 16;
			// (60 pictures a second at most: a picture is only made when something changed. It was 30 once the finger
			// lifted, so a fling's glide ran at half the drag's rate)
			const double gap = 16;
			if (shown && (want || ov.pending()) && now - lastDraw >= gap)
			{
				if (want)
				{
					ov.begin();
					page.draw(ov.backend(), ov.width(), ov.height(), ov.iconRect());
					tDraw = monoMs();
					ov.compose();
					tComp = monoMs();
					sentRect = ov.dirtyRect();
					ov.send();
					want = false;
				}
				else { tDraw = tComp = monoMs(); sentRect = ov.dirtyRect(); ov.send(); }
				tSend = monoMs();
				pic = true;
				lastDraw = now;
			}
			// a quiet moment (no touch for 300 ms; closed, or open with nothing to draw): the page's warming, one piece a
			// turn (a page drawn off-screen: up to ~120 ms on the Plus, so never while a finger is about)
			bool warmed = false;
			if (!pic && (!shown || (!want && !ov.pending())) && now - lastTouch > 300)
			{
				warmed = page.warm();
				if (warmed) timeout = 1;
			}
			// the next picture is due a gap after the last one began: no longer a whole gap after it was done (a picture
			// taking 13 ms on the Plus came every 29 ms). After a picture too: a page that glides or animates wants one
			// again at the next look
			if (shown && (want || ov.pending())) timeout = std::max(1, (int)std::ceil(lastDraw + gap - monoMs()));
			else if (pic) timeout = std::max(1, std::min(timeout, (int)std::ceil(lastDraw + gap - monoMs())));
			if (perf && warmed) fprintf(perf, "%.1f warm %.0f\n", now, (monoMs() - tTick) * 1000);
			if (perf && (pic || nTouch || tIdle - now > 1 || tTick - tTouch > 1))
			{
				const uint32_t nowMsU = (uint32_t)(uint64_t)tTouch;
				fprintf(perf, "%.1f idle %.0f touch %d %d tick %.0f%s draw %.0f comp %.0f send %.0f rect %d,%d %dx%d gap %.1f\n", now,
					(tIdle - now) * 1000, nTouch, nTouch ? (int)(nowMsU - newestTouch) : -1, (tTick - tTouch) * 1000, ticked ? "+" : "",
					(tDraw - tTick) * 1000, (tComp - tDraw) * 1000, (tSend - tComp) * 1000, sentRect.x, sentRect.y, sentRect.w, sentRect.h,
					pic ? now - lastPic : 0.0);
				if (pic) lastPic = now;
			}
			usleep(timeout * 1000);
		}
		if (perf) fclose(perf);
	}
}
