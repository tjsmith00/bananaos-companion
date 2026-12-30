#pragma once
// what the program's two halves share (main.cpp: beside a game; home.cpp: its tile's screen)
#include <csignal>
#include <string>

extern volatile sig_atomic_t gameOver;	// asked to end (SIGTERM)
std::string env(const char* k, const std::string& def = "");
std::string setting(const std::string& data, const std::string& key, const std::string& def);
std::string appDir();	// the app's folder (or $COMPANION_DIR, tests)
// its switch (switch.conf in its folder: "companion = off"; no file: on). Off, it takes no game, and BananaOS uses its
// built-in companion as it is set
bool switchedOn();
bool setSwitch(bool on);
bool takes(const std::string& system, const std::string& rom);
float homeScale(int argc, char** argv);
int runHome(int argc, char** argv, const std::string& data, const std::string& assets, bool light);
