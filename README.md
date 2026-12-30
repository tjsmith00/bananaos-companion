# Pokémon companion

A companion for the Pokémon games on the Game Boy Advance and the Nintendo DS: your party, the battle, the team, what
can be caught here, the map, a guide, the Pokédex and a journey log. It holds no emulator and no game data: names,
sprites and tables are read from the player's own ROM, and the game's state from the emulator that runs it.

It was made as a part of [BananaOS](https://github.com/Bananalinux/BananaLinux), and is being made into an app that is
updated on its own. **So far this is the companion as a library, with its tests; there is no app to install yet.**

## Games

- GBA: Ruby, Sapphire, Emerald, FireRed, LeafGreen, and the ROM hacks Unbound, Gaia, Glazed, Heart & Soul, Lazarus,
  Seaglass and SoulGold (each known by its exact release)
- DS: Diamond, Pearl, Platinum, HeartGold, SoulSilver, Black, White, Black 2, White 2

## Building

`make` builds `build/libcompanion.a`; `make test` builds and runs the tests (g++, freetype, zlib, python3; add `-j6`
or so). `GBA_ROMS`, `GBA_HACKS` and `NDS_ROMS` name folders of your own games for more checks. Never commit a ROM.

## Where things are

| Path | What |
|---|---|
| `src/nds` | the shared part - the model, the advice, the pages, the guide's loader - and the DS games' ROM and memory readers |
| `src/gba`, `src/pokemon.cpp`, `src/pokemap.cpp` | the GBA games' readers, handing the shared part what it needs |
| `src/complink.*`, `src/bcomp.*` | reading a running game's memory from an emulator (BananaFront, BananaDS) |
| `src/bovl.*`, `src/nds/overlay.*` | handing the pages to a program that shows them over a game's screen (BananaDS) |
| `src/soft.*`, `src/glass.*`, `src/theme.*`, `rnds` | the drawing and BananaOS's themes |
| `guides` | our own guide for each game (`tools/nds-validate.py` checks them) |
| `tests/themes` | five of BananaOS's themes, for the pages' test |

## Licence and credits

MIT (`LICENSE`). The companion is by JorreFog and the BananaOS contributors; the git history here is theirs, taken from
BananaOS with each change's author. The idea is [PokeDaisy](https://github.com/lidor30/pokedaisy)'s, by Lidor Itzhari.
Fonts: Pixelify Sans, Fusion Pixel, Inter and Nunito, each SIL OFL 1.1 (their licences are beside them); `third_party`:
stb, public domain or MIT.

Not affiliated with Nintendo, Game Freak or The Pokémon Company.
