#pragma once
// what the program's two halves share (main.cpp: beside a game; home.cpp: its tile's screen)
#include "nds/pages.h"
#include <csignal>
#include <string>

extern volatile sig_atomic_t gameOver;	// asked to end (SIGTERM)
std::string env(const char* k, const std::string& def = "");
std::string setting(const std::string& data, const std::string& key, const std::string& def);
std::string appDir();	// the app's folder (or $COMPANION_DIR, tests)

// its switches (switch.conf in its folder, "<name> = on" a line). Pokémon games and other games are on when nothing is
// kept: an install starts with them on. One that is off takes none of those games: they
// start without it. Challenge mode (Pokémon games, GBA and DS) is off, unless BananaOS's settings
// still have one of its own on, from when it had them: a run begun with the built-in companion goes on. The left stick on
// the pages is off: in most games it moves the player too. The font size is one of several ("font = large"); so is
// the button that opens and closes the pages ("button = l2"), off at first. The icon that opens them too is on. They are
// in the order the app's screen shows them in
enum Switch { SW_POKEMON, SW_GAMES, SW_CHALLENGE, SW_FONT, SW_STICK, SW_BUTTON, SW_ICON, SWITCHES };
bool switchedOn(Switch s, const std::string& data);
bool setSwitch(Switch s, bool on);
banana::nds::TextSize textSize();
bool setTextSize(banana::nds::TextSize t);
enum class OpenButton { OFF, L2, R2, L3, R3, COUNT };
extern const char* const OPEN_BUTTON_NAME[(int)OpenButton::COUNT];	// (as switch.conf and BananaOS's settings have them)
// width: the panel's, for the RG DS Plus (1024 px) has no R3: a card from an RG DS would have no way to the pages
OpenButton openButton(int width);
bool setOpenButton(OpenButton b);
// the icon is only ever hidden with a button set
bool iconShown(int width, const std::string& data);

// what the companion has for a game: nothing, the Pokémon pages, or a game file (games/, or the card's own)
enum class Kind { NONE, POKEMON, GAME };
Kind kindOf(const std::string& system, const std::string& rom);
extern const char* const CARD_GAMES;	// the card's own game files, looked at first
std::string gamesDir();

float homeScale(int argc, char** argv);
int runHome(int argc, char** argv, const std::string& data, const std::string& assets, bool light);
