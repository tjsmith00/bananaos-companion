# BananaOS Companion

Live pages about the game you are playing, on the other screen of an Anbernic RG DS or RG DS Plus. An app for
[BananaOS](https://github.com/Bananalinux/BananaLinux).

<img src="store/screen-top.png" alt="The app's own screen: the companion is on and ready for Game Boy Advance and DS games"> <img src="store/screen.png" alt="The app's switches, and the games it knows on the card">

- **Pokémon games (GBA and DS):** your party, the battle, your team, what you can catch here, the map, a guide, the
  Pokédex and a journey log. Challenge mode adds notes for a Nuzlocke-style run.
- **504 other GBA games:** status, battle, map, items and progress.

It comes with no emulator and no games. Names, sprites and tables are read from your own ROM, and the game's state from
the emulator that runs it.

## Using it

**It needs a BananaOS with companion apps, which no BananaOS release has yet**, and it isn't in the BananaOS Store yet.

To try it on a BananaOS that has them, unpack the zip of the
[latest release](https://github.com/tjsmith00/bananaos-companion/releases/latest) into
`/data/store/apps/bananaos-companion` on the handheld. Then start a game it knows:

- **GBA games:** the pages are on the second screen.
- **DS games (in BananaDS):** tap the icon in the corner of the bottom screen to open them.

Beside a GBA game, **Close** shows the game's own menu there, and the icon in the corner brings the pages back. In a DS
game, it goes back to the game. You can also set a button of the handheld to open and close them: see **Open button**
below.

In Pokémon games, tap a place on the **Map** to see its wild Pokémon, and those of the caves there where the game's map
tells. The **Dex** lists the region's own order or the national one, and each game remembers which. GBA ROM hacks only have
the national one.

The app's own tile, on the Apps shelf, lists the games on your card that it knows, and has the settings:

- **Pokémon games**, **Other games** and **Challenge mode:** on or off.
- **Font size:** Normal, Large or Extra large, on every page. Text with no room for it stays smaller.
- **Left stick:** off at first. When on, left and right change the page, and up and down scroll it. In the Party and Dex
  lists, up and down pick, right goes into the details and left comes back. The game gets the stick too, so it also moves
  there in games that use it.
- **Open button:** off at first. L2, R2, L3 or R3 opens the pages, and closes them again, in GBA and DS games. BananaOS
  has its own job for these buttons, so set the one you chose to **Nothing** there too, or it does both: Settings >
  Nintendo DS > Buttons, and Settings > Other systems > Buttons > Game Boy Advance. While this setting is picked, the top
  screen says what the button still does in each. With F held, the button stays the emulator's. The RG DS Plus has no R3.
- **Corner icon:** on at first. Off, no icon is drawn over the game. It can only be turned off once an open button is
  chosen, so there is always a way to the pages.

If something goes wrong, look in `/data/banana/logs/companion-app.log`.

## Games

**[The full list of supported games](docs/SUPPORTED-GAMES.md)** has every game, with the versions it knows.

| | |
|---|---|
| **Pokémon, GBA** | Ruby, Sapphire, Emerald, FireRed, LeafGreen |
| **Pokémon, DS** | Diamond, Pearl, Platinum, HeartGold, SoulSilver, Black, White, Black 2, White 2 |
| **Pokémon ROM hacks** | Gaia, Glazed, Golden Glazed, Heart & Soul, Lazarus, Seaglass, SoulGold, Unbound, Origin HeartGold (particular versions) |
| **Other GBA games** | 504, among them Metroid Fusion, Golden Sun, Advance Wars 2 and Castlevania: Aria of Sorrow |

The Pokémon games work in English and Spanish.

To add or mend one of the other GBA games, see [`docs/GAMES.md`](docs/GAMES.md). A file in `/data/banana/companions` on
the card is used before the app's own, so you can try yours without building anything.

## Building

You need g++, make, pkg-config, python3, and the development files of freetype, zlib and libdrm.

```sh
make -j6            # the app, for this computer: build/companion
make -j6 test       # build and run the tests
```

Some checks need real games, and are skipped without them. `GBA_ROMS`, `GBA_HACKS` and `NDS_ROMS` name folders of your
own. Never commit a ROM.

The zip for the handheld needs an aarch64 compiler, such as the one of a BananaOS build:

```sh
CROSS=<BananaLinux>/output/rgds-plus/host/bin/aarch64-linux- make package    # dist/bananaos-companion-<version>.zip
```

Without one, GitHub can build it: Actions > Build > Run workflow.

## Contributing

Open pull requests into `dev`; GitHub runs the tests on each. [`CLAUDE.md`](CLAUDE.md) says where things are in the code
and what to look out for.

## Releasing

1. Raise `VERSION` in `dev`.
2. Merge `dev` into `main` by a pull request. GitHub tests it, builds the zip and makes a draft release with it.
3. Write the draft's notes and publish it, which also makes the tag `v<version>`.

Once the app is in the BananaOS Store, the Store follows these releases by itself. It offers pre-releases to everyone too,
so keep a test version as a draft. `store` has the entry to propose for its catalog, with its pictures.

## Licence and credits

MIT, see [`LICENSE`](LICENSE).

- The companion is by JorreFog and the BananaOS contributors. It began as a part of BananaOS, and the git history here is
  theirs, with each change's author. The game files' earlier history is in BananaOS, up to commit c997331.
- The idea is [PokeDaisy](https://github.com/lidor30/pokedaisy)'s, by Lidor Itzhari.
- The translations are BananaOS's; each file in [`lang`](lang) names its translators.
- Fonts: Pixelify Sans, Fusion Pixel, Inter and Nunito, each under the SIL OFL 1.1, with their licences beside them.
- `third_party`: stb, public domain or MIT.

Not affiliated with Nintendo, Game Freak or The Pokémon Company.
