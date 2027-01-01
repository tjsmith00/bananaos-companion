# BananaOS Companion

A C++17 app for BananaOS (Anbernic RG DS and RG DS Plus, aarch64 Linux). BananaOS starts it beside a game; it reads the
game's memory through shared memory and paints pages about it for the other screen. What it does for a player is in
`README.md`.

## Commands

```sh
make -j6                # build/libcompanion.a and build/companion
make -j6 test           # every test; each one's output and pictures are in tests/out
python3 -I tools/games-validate.py [file...]    # games/*.json
python3 -I tools/nds-validate.py [file...]      # guides/*/*.json (Pokémon)
build/companion --takes gba <rom>               # exit status 0: a game it knows
build/companion --home-picture <out> 640x480    # the app's own screen: <out>-top.ppm, <out>-bot.ppm
```

- For one test, `make build/tests/<name>-test`, then run it with the arguments and environment `tests/run.sh` gives it.
  `app` also needs the made-up game `pokemon` leaves in `tests/out`.
- `GBA_ROMS`, `GBA_HACKS` and `NDS_ROMS` (folders of real games) turn on more checks. GitHub has no ROMs, so it skips
  them: say so when a change to a ROM or memory reader was only tested without.
- `make package` needs an aarch64 compiler (`CROSS`). GitHub's `build` job makes the same zip on an ARM machine.

## Branches and releases

- Work on a branch and open the pull request into `dev`, the default branch. `main` only gets `dev`, for a release.
- Pull requests are merged by merge commits. `dev` and `main` can't be force-pushed or deleted.
- A pull request into `dev` runs `test` only. One into `main` also runs `build`, and fails if `VERSION` is already released.
- Merging into `main` makes a draft release (`tools/draft-release.sh`); publishing it makes the tag. Don't tag by hand.
- The BananaOS Store finds releases by the tag `v<version>` and the zip's name `bananaos-companion-<version>.zip`, and
  checks the `VERSION` file inside. Don't change these without `store/entry.json` and BananaOS's catalog.

## Where things are

| Path | What |
|---|---|
| `app/main.cpp` | beside a game: which games it takes, its start and end |
| `app/home.cpp` | the app's own screen: switches, and the games on the card |
| `app/companion.conf` | what tells BananaOS this app is a companion |
| `src/nds` | the shared part (model, advice, pages, guide loader, session), and the DS games' ROM and memory readers |
| `src/gba`, `src/pokemon.cpp`, `src/pokemap.cpp` | the GBA Pokémon games' readers, which fill the shared model |
| `src/gba/hacks.cpp` | the ROM hacks it knows, each one release by its CRC-32 |
| `src/gamecomp.*`, `src/expr.*`, `src/nds/gamepages.inc` | the other GBA games: the engine that reads their files, and their pages |
| `games`, `guides`, `lang` | the data: game files, Pokémon guides, translations |
| `src/complink.*`, `src/bcomp.*` | reading a running game's memory from an emulator |
| `src/bovl.*`, `src/nds/overlay.*` | handing the pages to the program that shows them |
| `src/soft.*`, `src/glass.*`, `src/theme.*`, `rnds` | drawing, and BananaOS's themes |

GBA Pokémon games use the DS pages: a change in `src/nds/pages.cpp`, `logic.cpp` or `model.h` is for both.

## Look out for

- **Never commit a ROM, a save, or anything taken from a game.** Names, sprites and tables are read from the player's ROM.
  Guide texts are in our own words, with their source named.
- **`src/bcomp.*` and `src/bovl.*` are formats shared with BananaOS and its emulators.** A change to a layout on this side
  alone breaks the app on the handheld.
- **`rnds` is imported from ROCKNIXDS.** Read `rnds/UPSTREAM` before touching it, and note any local change there.
- **The handheld is slow and runs on a battery.** The app shares it with an emulator: no polling, copying or redrawing
  without need.
- **The program may need only glibc 2.38 or older, and freetype, zlib and libdrm.** The `build` job checks this.
- **A new file in `games` needs its line in `games/index.tsv`,** or the game isn't found. No tool here writes it; the
  columns are in its first line, and `makeIndex` in `src/gamecomp.cpp` is the form.
- **`docs/SUPPORTED-GAMES.md` lists every game.** After a change in `games`, run `python3 tools/games-list.py`: a test fails
  when the list is behind. Its Pokémon part is written by hand, from `src/nds/model.cpp`, `src/pokemon.cpp` and
  `src/gba/hacks.cpp`.
- **`quality` in a game file or guide is a claim.** `live-verified` is only for what was seen in a running game.
- **Text on a page is looked up in `lang/*.tsv` by its English words.** Changing the English loses its translations.

`docs/GAMES.md` and `docs/GUIDES.md` have the data formats. They came from BananaOS and still name its paths and settings:
`tools/companions/validate.py` is `tools/games-validate.py` here, `ui/src` is `src`, `ui/tests` is `tests`, and
`/usr/share/banana/companions` is `games` and `guides`. Comments that name `docs/superpowers` or `COMPANION-SPEC.md` mean
files that aren't in this repo.

## Style

- Tabs, braces on their own line for functions and blocks, lines of about 120 characters at most. Follow the file you are in.
- Comments say why, in plain words.
- Commit titles say what changed for the app, often with the part first: `DS: ...`, `GBA: ...`, `Pages: ...`.
