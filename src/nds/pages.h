#pragma once
// banana-ui: the DS Pokémon companion's pages (docs/superpowers/specs/2026-11-02-nds-pokemon-companion-design.md):
// Battle, Party, Team, Here, Guide, Dex and Log, drawn for the DS bottom screen while the companion is open. They are
// drawn with the menu's own engine (rnds boxes and Pixelify Sans, banana-ui's palette and the theme's accent) into a
// screen of an off-screen rnds::Backend at the bottom panel's size (the overlay owns it: a banana::SoftBackend, whose
// pixels go into the shared image BananaDS shows instead of the game's bottom screen).
//
// Made for touch: the game keeps every button while the companion is open, so tabs, rows, scrolling (drag), the
// Normal/Shiny switch and Close are taps and drags. (stick(): the left stick for the tabs, lists and scrolling, when
// the player turned that on.) Close covers the corner where BananaDS draws the icon, so the same spot opens and
// closes.
//
// Layout in CSS px of a 640x480 screen, scaled to the panel (x1.6 on the RG DS Plus), as the rest of banana-ui.
// Everything of the games (names, sprites, text) comes from RomData/Live, read from the player's own ROM and RAM.
#include "model.h"
#include "../../rnds/RndsUI.h"
#include "../gamecomp.h"
#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace banana::nds
{
	// what the pages draw from (any may be null: the pages say what is missing)
	struct PageData
	{
		std::shared_ptr<const RomData> rom;
		std::shared_ptr<const Live> live;
		std::shared_ptr<const GuideData> guide;
		std::shared_ptr<const Advice> advice;
		std::shared_ptr<const Journey> journey;
		// the ROM still being read (decoded once, in the background): 0..1 and what it is on, shown instead of the pages
		bool reading = false;
		float readProgress = 0;
		std::string readWhat;
		std::string waitWhy;	// no save yet and why, when the host knows ("" the usual "load your save")
		bool unsupported = false;	// a ROM hack the companion doesn't support: that message alone, no tabs
		std::vector<std::string> seenNotices;	// notice ids the player has already seen (no count on the tabs for them)
	};

	// the player's font size on every page (the app's own setting)
	enum class TextSize : uint8_t { NORMAL, LARGE, LARGEST, COUNT };

	// the app's own screen (its tile on the Apps shelf: app/home.cpp), drawn in the pages' look
	struct HomeInfo
	{
		std::string version;
		struct Check { std::string name, value, help; bool ok = false; };
		std::vector<Check> checks;		// the top screen: what has to be on, and whether it is
		std::string title, intro;		// over them, when they are about one setting ("": about the app)
		struct Game { std::string name; bool ds = false; };
		struct Switch { std::string name, note; bool on = false; std::string value; };	// value: of more than on and off, the one it is
		std::vector<Switch> switches;	// the bottom one: the switches, in rows of two, one, two and two
		TextSize textSize = TextSize::NORMAL;
		int focus = 0;					// the one A turns (-1: the buttons are on the list)
		std::string problem;			// (a switch that couldn't be kept)
		std::vector<Game> pokemon, others;	// under them the games on the card it knows
		bool pokemonOn = true, othersOn = true;	// (whether it starts with them: quieter when not)
		bool looking = false;			// (still going through them)
		float scroll = 0;				// CSS px
		static constexpr float ROW = 42, HEAD = 34, SWITCH_Y = 58, SWITCH_H = 54, SWITCH_STEP = 62, LIST_Y = 312, LIST_H = 126;
		float listH() const { return (pokemon.empty() ? 0 : HEAD + pokemon.size() * ROW) + (others.empty() ? 0 : HEAD + others.size() * ROW); }
		float scrollMax() const { return std::max(0.0f, listH() - LIST_H); }
		static float switchW(int i) { return i == 2 ? 600.0f : i == 3 ? 236.0f : i == 4 ? 356.0f : 296.0f; }
		static float switchX(int i) { return i == 1 || i == 6 ? 324.0f : i == 4 ? 264.0f : 20.0f; }
		static int switchRow(int i) { return i < 2 ? 0 : i == 2 ? 1 : i < 5 ? 2 : 3; }
		static int rowStart(int row) { return row <= 0 ? 0 : row == 1 ? 2 : row == 2 ? 3 : 5; }
		static float switchY(int i) { return SWITCH_Y + switchRow(i) * SWITCH_STEP; }
		int switchAt(float x, float y) const	// -1 none
		{
			for (int i = 0; i < (int)switches.size(); i++)
				if (x >= switchX(i) && x < switchX(i) + switchW(i) && y >= switchY(i) && y < switchY(i) + SWITCH_H) return i;
			return -1;
		}
	};

	enum class Page : uint8_t { BATTLE, PARTY, TEAM, HERE, MAP, GUIDE, DEX, LOG, COUNT };	// (MAP: the game's town map, live; 2026-11-03)

	class Pages
	{
	public:
		// be: the off-screen target; screen: the screen index to draw (beginScreen/endScreen); w x h: the panel's
		// device px (640x480 or 1024x768); assets: the rnds assets folder (fonts/PixelifySans-*.ttf); light: the
		// theme's palette (banana::pal(light), with the user theme's colours and the accent set by the host)
		Pages(rnds::Backend* be, int screen, int w, int h, const std::string& assets, bool light = false);
		~Pages();

		void setData(const PageData& d);
		// a game that isn't a Pokémon game: its file's pages (gamepages.inc) in place of these. The engine is the caller's,
		// and has a game open; gameChanged() after each change of its values
		void setGame(gcomp::Engine* e);
		void gameChanged();
		void showGamePage(int p, int list = -1, int row = -1);	// (tests)
		int gamePage() const;
		// the species' pictures decoded on a thread of their own (drawn as a ring until they are; update() is true when
		// some came), and the ones the pages will show decoded ahead at each setData. Off (the default, the tests):
		// decoded when first drawn
		void setDecoderThread(bool on);
		// the next page not drawn since the last new data (or new sprites) drawn through a backend that draws nothing, so
		// its showing finds its texts and pictures ready; false when all are (or there is no save to draw yet). For idle
		// moments
		bool warmNext();
		void setTextSize(TextSize t);	// (NORMAL unless set)
		void setLook(bool light);		// the theme changed (the host has applied it): everything drawn anew
		// the icon's rectangle on the bottom panel (device px): Close covers it. Default: the bottom-right
		// 48x48 CSS px
		void setCorner(int x, int y, int w, int h);

		// the companion opened: lands on the page an unseen notice is for, else Battle in a battle, else where it was
		void opened(double nowMs);
		void show(Page p);
		Page page() const { return cur; }
		void showSpecies(uint16_t species);	// the Dex at that species

		// touches, in device px of the panel
		enum class Action { NONE, REDRAW, CLOSE };
		Action touchDown(int x, int y, double nowMs);
		Action touchMove(int x, int y, double nowMs);
		Action touchUp(int x, int y, double nowMs);
		// the left stick, which way it is held (-1, 0, 1 each), at every turn of the loop while it is: left and right the
		// tabs (and a list's details), up and down through a list or to scroll. Nothing closes or is tapped by it
		Action stick(int x, int y, double nowMs);

		// animation: true when something moved since the last render; nextWake: ms until it next will (-1 never)
		bool update(double nowMs);
		int nextWake(double nowMs) const;
		void render();		// the page between the screen's beginScreen/endScreen
		void draw();		// the same within a frame the caller began (the overlay's begin()/end())

		void drawHome(const HomeInfo& h, bool top);	// within a frame the caller began

		int unseen() const;	// notices not yet seen (the icon's red count)

		// Gen V's season for the Here page's odds: the game's own is not read (not found in its RAM), so the page shows
		// which season the odds are for - the handheld's month (Live::season) until the player taps the one their game
		// shows (a game resumed from a state keeps the season it started in). season(): -1 when the game has none
		int season() const;
		int seasonPick() const { return pickedSeason; }	// -1: not picked (the logic may take it: Session::setSeason)

		// the Dex in the region's own order in place of the national one, where the game's is known (RomData::regional): the
		// player's pick, for the host to keep
		bool dexRegional() const { return regionalDex; }
		void setDexRegional(bool on);

		// notices shown since the last call (their page was opened): the logic marks them seen
		std::vector<std::string> takeSeen();

		// (tests) the scroll of the page's main list and its most
		float scrollOf(Page p) const;
		float scrollOf(Page p, int list) const;		// (the page's list'th scroll area: Dex 0 = the list)
		float scrollMax(Page p) const;
		bool shiny() const { return dexShiny; }
		uint16_t dexSpecies() const { return dexSel; }
		int partySel() const { return partyIdx; }
		int placeShown() const;		// (the zone the Here page shows for the Map's; -1: where the player is)

	private:
		struct Impl;
		std::unique_ptr<Impl> d;
		Page cur = Page::PARTY;
		bool dexShiny = false;
		uint16_t dexSel = 1;
		int partyIdx = 0;
		int pickedSeason = -1;
		bool regionalDex = false;
		bool allBalls = false;		// the Battle page: every ball's chance shows in place of the catch panel and the moves
		int mover = 0;				// the Battle page: whose moves show, of our two in a double battle
		uint32_t switchFor = 0;		// the Battle page: the party shows as whom to switch to, in place of this one (its pid)
		int matchFoe = -1;			// the Battle page: the foe whose type matchups show in place of the moves (-1 the moves)
		friend struct Impl;
	};

	// the companion's names for things the ROM has no text for (English; drawn through the menu's translations)
	uint32_t typeColor(Type t);		// 0xRRGGBB for a type's chip
	const char* pageName(Page p);
	// the experience a level needs for the games' six growth rates (personal data's growth byte: 0 medium fast,
	// 1 erratic, 2 fluctuating, 3 medium slow, 4 fast, 5 slow)
	uint32_t expForLevel(uint8_t growth, int level);
	// a goal's name and its place for one line: "Gardenia, Eterna City"; the place left out when the name has it already
	// ("Rival Barry: Route 203")
	std::string goalWithPlace(const Milestone& m);
}
