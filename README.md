# Pokémon companion

A companion for the Pokémon games on the Game Boy Advance and the Nintendo DS: your party, the battle, the team, what
can be caught here, the map, a guide, the Pokédex and a journey log. It holds no emulator and no game data: names,
sprites and tables are read from the player's own ROM, and the game's state from the emulator that runs it.

It is an app for [BananaOS](https://github.com/Bananalinux/BananaLinux) (Anbernic RG DS and RG DS Plus), where it began as
a built-in part, and it is updated on its own. BananaOS starts it with a game it knows, and its tile on the Apps
shelf lists those games says whether all it needs is on, and has its on/off switch
(off, it takes no game and BananaOS uses its built-in companion). Beside
a GBA game its pages have the second screen; in a DS game (BananaDS) they open from an icon over the bottom screen. It
needs a BananaOS with companion apps (`docs/COMPANION-APPS.md` there).

## Games

- GBA: Ruby, Sapphire, Emerald, FireRed, LeafGreen, and the ROM hacks Unbound, Gaia, Glazed, Heart & Soul, Lazarus,
  Seaglass and SoulGold (each known by its exact release)
- DS: Diamond, Pearl, Platinum, HeartGold, SoulSilver, Black, White, Black 2, White 2

## Building

`make` builds the app, `build/companion`; `make test` builds and runs the tests (g++, freetype, zlib, python3; add `-j6`
or so). `GBA_ROMS`, `GBA_HACKS` and `NDS_ROMS` name folders of your own games for more checks. Never commit a ROM.

For the handheld, with the compiler of a BananaOS build:

    CROSS=<BananaLinux>/output/rgds-plus/host/bin/aarch64-linux- make package

makes `dist/pokemon-companion-<version>.zip`. To try it, unpack it into `/data/store/apps/pokemon-companion` on the
handheld and start a Pokémon game; what it says is in `/data/banana/logs/companion-app.log`.

## A release

Raise `VERSION`, commit, `make package`, then a GitHub release tagged `v<version>` with that zip. The Store follows the
releases by itself once its catalog has the app; `store/entry.json` is the entry to propose (its `OWNER` parts filled in,
with `store/icon.png`, drawn by `tools/icon.py`, and a 320x240 picture beside it).

## Where things are

| Path | What |
|---|---|
| `app` | the program: which games it takes, its start and end, `companion.conf` for BananaOS |
| `src/nds` | the shared part - the model, the advice, the pages, the guide's loader - and the DS games' ROM and memory readers |
| `src/gba`, `src/pokemon.cpp`, `src/pokemap.cpp` | the GBA games' readers, handing the shared part what it needs |
| `src/complink.*`, `src/bcomp.*` | reading a running game's memory from an emulator (BananaFront, BananaDS) |
| `src/bovl.*`, `src/nds/overlay.*` | handing the pages to a program that shows them over a game's screen (BananaDS) |
| `src/soft.*`, `src/glass.*`, `src/theme.*`, `rnds` | the drawing and BananaOS's themes |
| `guides` | our own guide for each game (`tools/nds-validate.py` checks them) |
| `lang` | the translations, BananaOS's own files (their translators are named in them) |
| `tests/themes` | five of BananaOS's themes, for the pages' test |

## Licence and credits

MIT (`LICENSE`). The companion is by JorreFog and the BananaOS contributors; the git history here is theirs, taken from
BananaOS with each change's author. The idea is [PokeDaisy](https://github.com/lidor30/pokedaisy)'s, by Lidor Itzhari.
Fonts: Pixelify Sans, Fusion Pixel, Inter and Nunito, each SIL OFL 1.1 (their licences are beside them); `third_party`:
stb, public domain or MIT.

Not affiliated with Nintendo, Game Freak or The Pokémon Company.
