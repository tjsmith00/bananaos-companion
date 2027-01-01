// the other games' pages (gamecomp.h: a game's file says what is read and shown), in the Pokémon pages' look and with
// their scrolling and touches. Part of pages.cpp (its Impl); BananaOS's settings_gamepanel.cpp had them built in.
namespace
{
	bool hpLike(std::string t)
	{
		for (auto& c : t) c = (char)tolower((unsigned char)c);
		return t.compare(0, 3, "hp ") == 0 || t == "hp" || t.find("health") != std::string::npos || t.find("life") != std::string::npos;
	}
	std::string plainNum(double v)
	{
		char b[48];
		if (std::fabs(v - std::round(v)) < 1e-9 && std::fabs(v) < 1e15) snprintf(b, sizeof b, "%lld", (long long)std::llround(v));
		else snprintf(b, sizeof b, "%.1f", v);
		return b;
	}
	// the game's colour where it marks text: lightened (a light theme: darkened) when it couldn't be read there
	Color gameInk(uint32_t rgb, bool light)
	{
		const float r = (rgb >> 16 & 255) / 255.0f, g = (rgb >> 8 & 255) / 255.0f, b = (rgb & 255) / 255.0f;
		const float l = 0.2126f * r + 0.7152f * g + 0.0722f * b;
		const float k = light ? (l > 0.45f ? -0.45f : 0) : (l < 0.45f ? 0.45f - l : 0);
		auto ch = [&](float c) { return (uint32_t)std::lround(std::min(1.0f, std::max(0.0f, k >= 0 ? c + (1 - c) * k : c * (1 + k))) * 255); };
		return Color::hex(ch(r) << 16 | ch(g) << 8 | ch(b));
	}
	std::string gameValue(const gcomp::Def& d, const gcomp::Val& v, const std::string& enumName, const std::string& format)
	{
		if (!v.ok) return "-";
		if (v.v.isStr) return v.v.s;
		const double n = v.v.n;
		const long long i = std::llround(n);
		if (!enumName.empty()) return d.enumLabel(enumName, (long)i);
		char b[64];
		if (format == "time60" || format == "secs")
		{
			const long long sec = format == "time60" ? i / 60 : i;
			if (sec >= 3600) snprintf(b, sizeof b, "%lld:%02lld:%02lld", sec / 3600, sec / 60 % 60, sec % 60);
			else snprintf(b, sizeof b, "%lld:%02lld", sec / 60, sec % 60);
			return b;
		}
		if (format == "hex") { snprintf(b, sizeof b, "0x%llX", (unsigned long long)i); return b; }
		if (format == "pad2" || format == "pad3" || format == "pad6") { snprintf(b, sizeof b, "%0*lld", format[3] - '0', i); return b; }
		const std::string t = plainNum(n);
		if (format == "thousands")
		{
			const bool neg = !t.empty() && t[0] == '-';
			const std::string digits = neg ? t.substr(1) : t;
			std::string r;
			for (size_t k = 0; k < digits.size(); k++) { if (k && (digits.size() - k) % 3 == 0) r += ','; r += digits[k]; }
			return (neg ? "-" : "") + r;
		}
		const size_t at = format.find("{}");
		return at == std::string::npos ? t : format.substr(0, at) + t + format.substr(at + 2);
	}
}

// a value at the right (cut to maxW), in the menu's words when it is one; its width
float Pages::Impl::gameRight(const std::string& t, bool digits, float size, float right, float y, float maxW, const Color& c)
{
	const float w = std::min(maxW, measure(t, true, size, digits));
	text(t, true, size, right - w, y, c, digits, w < maxW ? 0 : maxW);
	return w;
}

// a widget at y; returns where the next one goes
float Pages::Impl::gameWidget(const gcomp::Widget& wd, float x, float y, float w)
{
	using gcomp::Widget;
	const gcomp::Def& d = *game->game();
	const gcomp::Snapshot& sn = game->snapshot();
	const Color acc = gameInk(d.accent, light);
	auto digitsOf = [](const gcomp::Val& v, const std::string& enumName) { return !v.ok || (!v.v.isStr && enumName.empty()); };
	auto title = [&] { if (!wd.label.empty()) { text(wd.label, true, 14, x, y + 2, p.muted, false, w); y += 24; } };
	switch (wd.type)
	{
	case Widget::NUMBER: case Widget::TEXT_W:
	{
		const gcomp::Val v = game->eval(wd.value);
		const float vw = gameRight(gameValue(d, v, wd.enumName, wd.format), digitsOf(v, wd.enumName), 18, x + w, y + 4, w * 0.6f, v.ok ? p.ink : p.muted);
		text(wd.label, false, 16, x, y + 6, p.muted, false, w - vw - 16);
		fill(x, y + 31, w, 1, p.line);
		return y + 38;
	}
	case Widget::BAR: case Widget::COUNT:
	{
		const gcomp::Val v = game->eval(wd.value), m = game->eval(wd.type == Widget::BAR ? wd.max : wd.total);
		double a = v.ok ? v.v.num() : 0;
		const double z = m.ok ? m.v.num() : 0;
		if (wd.type == Widget::COUNT && wd.bits && v.ok) a = __builtin_popcount((uint32_t)(int64_t)a);
		const float vw = gameRight((v.ok ? plainNum(a) : "-") + " / " + (m.ok ? plainNum(z) : "-"), true, 16, x + w, y + 2, w * 0.6f, v.ok ? p.ink : p.muted);
		text(wd.label, false, 16, x, y + 2, p.muted, false, w - vw - 16);
		if (wd.type == Widget::BAR && !wd.color && hpLike(wd.label))
			hpBar(v.ok ? (int)std::lround(std::min(a, 1e9)) : 0, m.ok ? (int)std::lround(std::min(z, 1e9)) : 0, x, y + 27, w, 10);
		else bar(x, y + 27, w, 10, v.ok && z > 0 ? (float)(a / z) : 0, wd.color ? Color::hex(wd.color) : acc);
		return y + 50;
	}
	case Widget::FLAGS: case Widget::GRID:
	{
		title();
		const gcomp::Val v = game->eval(wd.value);
		uint32_t bits = v.ok ? (uint32_t)(int64_t)v.v.num() : 0;
		if (wd.invert) bits = ~bits;
		float cx = 0;
		int k = 0;
		for (size_t i = 0; i < wd.items.size() && i < 32; i++)
		{
			const std::string& it = wd.items[i];
			if (it.empty()) continue;
			const bool on = v.ok && (bits >> i & 1);
			if (wd.type == Widget::GRID)
			{
				const float gx = x + (k % 4) * (w / 4), gy = y + (k / 4) * 26;
				fill(gx, gy + 5, 11, 11, on ? acc : barTrack());
				text(it, false, 14, gx + 17, gy + 2, on ? p.ink : p.muted, false, w / 4 - 22);
				k++;
				continue;
			}
			const float cw = chip(it, 0, 0, 0, false, true, 20);
			if (cx > 0 && cx + cw > w) { cx = 0; y += 26; }
			chip(it, on ? d.accent : light ? 0xb8b0a0 : 0x4a4a52, x + cx, y, false, false, 20);
			cx += cw + 6;
		}
		return y + (wd.type == Widget::GRID ? (k + 3) / 4 * 26 : 26) + 6;
	}
	case Widget::STATIC:
	{
		title();
		for (size_t a = 0; a < wd.text.size();)
		{
			const size_t b = std::min(wd.text.find('\n', a), wd.text.size());
			if (b > a) y += wrap(wd.text.substr(a, b - a), 15, x, y, w, 0, p.ink) + 8;
			a = b + 1;
		}
		return y + 4;
	}
	case Widget::KV:
		title();
		for (auto& r : wd.rows)
		{
			const float a = wrap(r.first, 15, x, y, w * 0.36f, 0, acc, false, true), b = wrap(r.second, 15, x + w * 0.4f, y, w * 0.6f, 0, p.ink);
			y += std::max(a, b) + 7;
		}
		return y + 4;
	case Widget::LIST:
	{
		title();
		static const std::vector<std::vector<gcomp::Val>> none;
		const auto& rows = wd.listId >= 0 && wd.listId < (int)sn.lists.size() ? sn.lists[wd.listId] : none;
		if (rows.empty()) { text(sn.seen ? "None right now." : "-", false, 15, x, y + 2, p.muted); return y + 32; }
		for (size_t i = 0; i < rows.size(); i++, y += 36)
		{
			if (!visible(y, 36)) continue;
			// the name (the first field), then up to three others at the right, each "label value"; a tap shows them all
			const auto& row = rows[i];
			box("slot", x, y, w, 32);
			fill(x + 6, y + 8, 3, 16, acc);
			float right = x + w - 10;
			for (int f = std::min({ (int)wd.fields.size(), (int)row.size(), 4 }) - 1; f >= 1; f--)
			{
				const gcomp::Field& fd = wd.fields[f];
				right -= gameRight(gameValue(d, row[f], fd.enumName, fd.format), digitsOf(row[f], fd.enumName), 15, right, y + 6, 120, p.ink) + 6;
				right -= gameRight(fd.label, false, 13, right, y + 8, 90, p.muted) + 14;
			}
			if (!row.empty()) text(gameValue(d, row[0], wd.fields[0].enumName, wd.fields[0].format), true, 16, x + 16, y + 6, p.ink, false, std::max(40.0f, right - x - 22));
			const int list = wd.listId, n = (int)i;
			hit(x, y, w, 34, [this, list, n] { gameList = list; gameRow = n; scrolls[GAME_ROW].y = 0; });
		}
		return y + 6;
	}
	}
	return y;
}

void Pages::Impl::gameHeader(const std::string& title, const std::string& sub, bool reference)
{
	float right = backTop() ? backArea().x0 - 14 : 628;
	if (reference) right -= chip("Reference", 0x6a6a74, right - chip("Reference", 0, 0, 0, false, true, 20), 14, false, false, 20) + 12;
	text(title, true, 20, 16, 9, p.ink, false, right - 16);
	text(sub, false, 12, 16, 35, gameInk(game->game()->accent, light), true, right - 16);
}

void Pages::Impl::gamePage()
{
	const gcomp::Def& d = *game->game();
	const gcomp::Snapshot& sn = game->snapshot();
	const gcomp::Page& pg = d.pages[gameView];
	const float X0 = 28, W0 = 580;
	// a list's row in full
	if (gameRow >= 0)
	{
		const gcomp::Widget* lw = nullptr;
		for (auto& w : pg.widgets) if (w.type == gcomp::Widget::LIST && w.listId == gameList) lw = &w;
		if (lw && gameList < (int)sn.lists.size() && gameRow < (int)sn.lists[gameList].size() && !sn.lists[gameList][gameRow].empty())
		{
			const auto& row = sn.lists[gameList][gameRow];
			gameHeader(gameValue(d, row[0], lw->fields[0].enumName, lw->fields[0].format), tr("Tap: back"), false);
			box("bubble", 12, 58, 616, 356);
			float y = beginScroll(GAME_ROW, 12, 64, 612, 342) + 10;
			for (size_t f = lw->fields.size() > 1 ? 1 : 0; f < std::min(lw->fields.size(), row.size()); f++, y += 38)
			{
				const gcomp::Field& fd = lw->fields[f];
				const float vw = gameRight(gameValue(d, row[f], fd.enumName, fd.format), !row[f].ok || (!row[f].v.isStr && fd.enumName.empty()), 18, X0 + W0, y + 4, W0 * 0.6f, p.ink);
				text(fd.label, false, 16, X0, y + 6, p.muted, false, W0 - vw - 16);
				fill(X0, y + 31, W0, 1, p.line);
			}
			endScroll(GAME_ROW, y + 6);
			hit(0, 0, 500, 418, [this] { gameList = gameRow = -1; });
			hit(500, 58, 140, 360, [this] { gameList = gameRow = -1; });
			return;
		}
		gameList = gameRow = -1;	// (the row is gone)
	}
	gameHeader(pg.title, d.title, pg.reference);
	if (!pg.reference && !sn.seen)
	{
		std::string why = tr("Waiting for the game...");
		if (!sn.error.empty())
		{
			// (one line with its placeholder: looked up as that)
			why = tr("RetroArch can't read the game's memory with this emulator: %s");
			const size_t at = why.find("%s");
			if (at != std::string::npos) why.replace(at, 2, sn.error);
		}
		box("bubble", 12, 58, 616, 356);
		wrap(why, 16, X0, 78, W0, 5, p.muted, true);
		return;
	}
	if (pg.when.set && !game->pageOn(gameView))
	{
		box("bubble", 12, 58, 616, 356);
		wrap("Nothing here right now: this page fills in when the game gets to it.", 16, X0, 78, W0, 3, p.muted);
		return;
	}
	box("bubble", 12, 58, 616, 356);
	const int id = gameView;
	float y = beginScroll(id, 12, 64, 612, 342) + 10;
	for (auto& w : pg.widgets)
	{
		if (w.when.set)
		{
			const gcomp::Val on = game->eval(w.when);
			if (!on.ok || !on.v.truthy()) continue;
		}
		y = gameWidget(w, X0, y, W0);
	}
	endScroll(id, y + 6);
}

// the pages the game has (Battle only in a fight, when the game can tell)
std::vector<int> Pages::Impl::gameTabs() const
{
	const gcomp::Def& d = *game->game();
	std::vector<int> show;
	for (int i = 0; i < gcomp::NUM_PAGES; i++)
		if (d.pages[i].present && (i != gcomp::P_BATTLE || !d.pages[i].when.set || game->pageOn(i))) show.push_back(i);
	return show;
}

void Pages::Impl::gameDock()
{
	// the game's pages, then Close in the corner
	const gcomp::Def& d = *game->game();
	const float end = backTop() ? 628 : backArea().x0 - 8;
	box("dock", 12, 424, end - 12, 48);
	const std::vector<int> show = gameTabs();
	static const char* const GENERIC[gcomp::NUM_PAGES] = { "Status", "Detail", "Battle", "Map", "Bag", "Collect", "Progress" };
	const float cell = (end - 24) / std::max<size_t>(1, show.size()), size = show.size() > 6 ? 13 : 14;
	for (size_t n = 0; n < show.size(); n++)
	{
		const int i = show[n];
		const gcomp::Page& pg = d.pages[i];
		const float tx = 18 + n * cell;
		const bool on = gameView == i, dim = pg.when.set && !game->pageOn(i);
		// the tab's own name, else the page's title when it fits, else what the page is
		std::string l = pg.tab.empty() ? pg.title : pg.tab;
		if (pg.tab.empty() && measure(l, true, size) > cell - 8) l = GENERIC[i];
		if (on) box("tab", tx + 1, 430, cell - 2, 36);
		const float lw = measure(l, true, size, false, cell - 6);
		text(l, true, size, tx + cell / 2 - lw / 2, 439, on ? p.onPick : dim ? p.line : p.ink, false, cell - 6);
		hit(tx, 424, cell, 52, [this, i] { gameShow(i); });
	}
}

void Pages::Impl::gameShow(int page)
{
	if (page != gameView) stopFling();
	gameView = page;
	gameList = gameRow = -1;
}

// a fight starting shows its page, its end the status (unless another page was picked meanwhile)
void Pages::Impl::gameFight()
{
	const gcomp::Def& d = *game->game();
	const bool fight = d.pages[gcomp::P_BATTLE].present && d.pages[gcomp::P_BATTLE].when.set && game->pageOn(gcomp::P_BATTLE);
	if (fight && !gameFighting) gameShow(gcomp::P_BATTLE);
	else if (!fight && gameFighting && gameView == gcomp::P_BATTLE) gameShow(gcomp::P_STATUS);
	gameFighting = fight;
}

void Pages::Impl::gameRender()
{
	game->want(gameView, gameList);
	gamePage();
	gameDock();
	backPlate();
}
