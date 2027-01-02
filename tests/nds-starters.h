// Every rival's fight of a game's own guide, with the game's own ROM: the team shown is the one for the starter the player
// has (the real games: gba-rom-test, nds-rom-test).
#pragma once
#include "nds/guide.h"
#include "nds/logic.h"
#include "test.h"

// first: the region's first starter (1 Bulbasaur, 387 Turtwig); fights: how many of the guide's have a team for each
inline void checkRivals(const banana::nds::RomData& r, int first, int fights)
{
	using namespace banana::nds;
	GuideData g;
	std::string why;
	const GuideResolver res = guideResolver(r);
	CHECK(loadGuide(r.game, g, &why, &res), "%s: %s", r.game.title.c_str(), why.c_str());
	auto kindIn = [&](const Trainer& t)
	{
		for (auto& m : t.team) if (m.species >= first && m.species < first + 9) return (m.species - first) / 3;
		return -1;
	};
	for (int ours = 0; ours < 3; ours++)
	{
		Live l;
		l.valid = true;
		l.dexCaught.assign(82, 0);
		const int s = first + 3 * ours - 1;
		l.dexCaught[(size_t)s / 8] |= (uint8_t)(1 << (s % 8));
		int n = 0;
		for (auto& m : g.milestones)
		{
			bool starters = false;
			if (m.kind == "rival" || m.kind == "champion" || m.kind == "story")
				for (auto id : m.trainerIds) { auto t = r.trainers.find(id); starters |= t != r.trainers.end() && kindIn(t->second) >= 0; }
			if (!starters) continue;
			n++;
			const Foe f = foeOf(r, g, l, m);
			const Trainer* t = f.full;
			const int want = (ours + (m.foeName == "Bianca" ? 2 : 1)) % 3;
			CHECK(t && kindIn(*t) == want, "%s, %s: starter %d of ours, %d of theirs", r.game.title.c_str(), m.id.c_str(), ours, t ? kindIn(*t) : -1);
			const Foe early = foeOf(r, g, Live(), m);
			CHECK(f.byStarter && !early.full && (!early.shared || kindIn(*early.shared) < 0), "%s, %s: no starter yet", r.game.title.c_str(), m.id.c_str());
		}
		CHECK(n == fights, "%s: %d rival fights, not %d", r.game.title.c_str(), n, fights);
	}
}
