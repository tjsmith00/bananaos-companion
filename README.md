# BananaOS Companion

Pages about the game you are playing, on the other screen. For the Pokémon games on the Game Boy Advance and the Nintendo
DS: your party, the battle, the team, what can be caught here, the map, a guide, the Pokédex and a journey log. For 504
other Game Boy Advance games: status, battle, map, items and progress, from a file for each game (214 seen working in a
running game, 168 not yet, 122 notes only). It holds no emulator and no game data: names, sprites and tables are read from
the player's own ROM, and the game's state from the emulator that runs it.

It is an app for [BananaOS](https://github.com/Bananalinux/BananaLinux) (Anbernic RG DS and RG DS Plus), where it began as
built-in parts, and it is updated on its own. BananaOS starts it with a game it knows. Its tile on the Apps shelf has the
switches (Pokémon games, other games, and challenge mode: notes for a
Nuzlocke-style run of a Pokémon game), says whether all it needs is on, and
lists the games on the card it knows. Games switched off are played without its pages. Beside a GBA game its
pages have the second screen; in a DS game (BananaDS) they open from an icon over the bottom screen. It needs a BananaOS
with companion apps (`docs/COMPANION-APPS.md` there).

## Games

- GBA: Ruby, Sapphire, Emerald, FireRed, LeafGreen, and the ROM hacks Unbound, Gaia, Glazed, Heart & Soul, Lazarus,
  Seaglass and SoulGold (each known by its exact release)
- DS: Diamond, Pearl, Platinum, HeartGold, SoulSilver, Black, White, Black 2, White 2
- Other GBA games: a file each in `games` (how they are written: `docs/GAMES.md`). One in `/data/banana/companions` on the
  card is used before ours, to try one out

The game files and what reads them came from BananaOS, whose own copy goes with its built-in companions: mend them here.

## Building

`make` builds the app, `build/companion`; `make test` builds and runs the tests (g++, freetype, zlib, python3; add `-j6`
or so). `GBA_ROMS`, `GBA_HACKS` and `NDS_ROMS` name folders of your own games for more checks. Never commit a ROM.

For the handheld, with the compiler of a BananaOS build:

    CROSS=<BananaLinux>/output/rgds-plus/host/bin/aarch64-linux- make package

makes `dist/bananaos-companion-<version>.zip`. To try it, unpack it into `/data/store/apps/bananaos-companion` on the
handheld and start a game it knows; what it says is in `/data/banana/logs/companion-app.log`.

## A release

Work goes into `dev`, by pull requests. For a release, raise `VERSION` in `dev` and merge `dev` into `main`: GitHub
tests it, builds the zip and makes a draft release with it (`.github/workflows/build.yml`). Write its notes and publish
it; that makes the tag `v<version>`. The Store follows the releases by itself once its catalog has the app;
`store/entry.json` is the entry to propose, with `store/icon.png` (drawn by `tools/icon.py`), `store/screen.png` and
`store/screen-top.png` (the app's own page, its bottom and top screen: `companion --home-picture <out> 640x480`, at half
size). Its `requires` is 0.8.2, the BananaOS companion apps are meant for: if they come in a later one, put that one's
version there.

## Where things are

| Path | What |
|---|---|
| `app` | the program: which games it takes, its start and end, `companion.conf` for BananaOS |
| `src/nds` | the shared part - the model, the advice, the pages, the guide's loader - and the DS games' ROM and memory readers |
| `src/gba`, `src/pokemon.cpp`, `src/pokemap.cpp` | the GBA games' readers, handing the shared part what it needs |
| `src/complink.*`, `src/bcomp.*` | reading a running game's memory from an emulator (BananaFront, BananaDS) |
| `src/bovl.*`, `src/nds/overlay.*` | handing the pages to a program that shows them over a game's screen (BananaDS) |
| `src/soft.*`, `src/glass.*`, `src/theme.*`, `rnds` | the drawing and BananaOS's themes |
| `src/gamecomp.*`, `src/expr.*`, `games`, `src/nds/gamepages.inc` | the other games: the reader, their files, their pages |
| `guides` | our own guide for each game (`tools/nds-validate.py` checks them) |
| `lang` | the translations, BananaOS's own files (their translators are named in them) |
| `tests/themes` | five of BananaOS's themes, for the pages' test |

## Licence and credits

MIT (`LICENSE`). The companion is by JorreFog and the BananaOS contributors; the git history here is theirs, taken from
BananaOS with each change's author (the game files' is in BananaOS, up to commit c997331). The idea is [PokeDaisy](https://github.com/lidor30/pokedaisy)'s, by Lidor Itzhari.
Fonts: Pixelify Sans, Fusion Pixel, Inter and Nunito, each SIL OFL 1.1 (their licences are beside them); `third_party`:
stb, public domain or MIT.

Not affiliated with Nintendo, Game Freak or The Pokémon Company.
