#pragma once
// what the program's two halves share (main.cpp: beside a game; home.cpp: its tile's screen)
#include <csignal>
#include <string>

extern volatile sig_atomic_t gameOver;	// asked to end (SIGTERM)
std::string env(const char* k, const std::string& def = "");
std::string setting(const std::string& data, const std::string& key, const std::string& def);
std::string appDir();	// the app's folder (or $COMPANION_DIR, tests)

// its switches (switch.conf in its folder, "<name> = on" a line). Pokémon games and other games are on when nothing is
// kept: an install starts with them on. One that is off takes none of those games, and BananaOS uses its built-in
// companion for them as that is set. The challenge modes, when nothing is kept, are as BananaOS's own settings have them,
// so a run begun with the built-in companion goes on
enum Switch { SW_POKEMON, SW_GAMES, SW_CHALLENGE_GBA, SW_CHALLENGE_NDS, SWITCHES };
bool switchedOn(Switch s, const std::string& data);
bool setSwitch(Switch s, bool on);

// what the companion has for a game: nothing, the Pokémon pages, or a game file (games/, or the card's own)
enum class Kind { NONE, POKEMON, GAME };
Kind kindOf(const std::string& system, const std::string& rom);
extern const char* const CARD_GAMES;	// the card's own game files, looked at first
std::string gamesDir();

float homeScale(int argc, char** argv);
int runHome(int argc, char** argv, const std::string& data, const std::string& assets, bool light);
