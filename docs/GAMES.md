# The game files

Each of the other Game Boy Advance games (not the Pokémon ones) is a JSON file in `games`. It says how to know the game,
which values to read from its memory, and what its seven pages show: **Status, Detail, Battle, Map, Bag, Collection,
Progress**. Every game there is: [SUPPORTED-GAMES.md](SUPPORTED-GAMES.md). The Pokémon games have readers of their own in
the code, and guides: [GUIDES.md](GUIDES.md).

- [Adding or mending a game](#adding-or-mending-a-game)
- [How it works](#how-it-works)
- [Translations](#translations)
- [The format](#the-format)

The idea is [PokeDaisy](https://github.com/lidor30/pokedaisy)'s, by Lidor Itzhari.

## Adding or mending a game

1. Write `games/<slug>.json`, in [the format below](#the-format). A game like yours is a good start: `golden-sun.json`
   and `castlevania-aria-of-sorrow.json` read live values, `tetris-worlds.json` has notes only.
2. Check it:

   ```sh
   python3 tools/games-validate.py games/<slug>.json
   ```

3. Try it on the handheld, without building anything: put the file in `/data/banana/companions` on the card and start the
   game. Files there are used before the app's own. `/data/banana/logs/companion-app.log` says which file was taken
   (`companion: <title> (<file>)`), or what is wrong with it.
4. For a new game, or when its `match` changed, put its line in `games/index.tsv`, in the order of the file names. Without
   it the app doesn't find the game. Its columns, with a tab between them:

   | file | codes | title12 | crc32s | exclusive | zip |
   |---|---|---|---|---|---|
   | `golden-sun.json` | `match.code`, commas between several | `match.title12` | `match.crc32`, lowercase, commas between several | `1` or `0` | `match.zip` |

5. Write the list of games again, and run the tests, which draw every page of every game:

   ```sh
   python3 tools/games-list.py
   make -j6 test
   ```

6. Open a pull request into `dev`.

Set `quality` to what you saw: `live-verified` is only for values seen changing in a running game.

## How it works

The engine is `src/gamecomp.cpp`, its pages `src/nds/gamepages.inc`, and `app/main.cpp` (`runGame`) runs them beside a game.

- **Matching**, before the game starts: by the ROM header's code (0xAC) and title (0xA0), and its CRC-32, which comes free
  with a `.zip` and is only worked out for a `.gba` when a file for one exact ROM could match. `games/index.tsv` has every
  file's keys, so this reads one small file. The folder on the card needs none: every file in it is read.
- **Reading**: the app asks the emulator through the memory export BananaOS makes (`src/complink.h`), a set of reads every
  250 ms, the next only once the last was answered. Only what the page on the screen needs (and every page's `when`) is
  read. A value behind a pointer is read where the pointer was in the last set; when it moves, the old value stays for one
  set and the set is asked again at once. ROM addresses (name tables) are read from the ROM file, on a thread.
- **Drawing**: only when a value changed. The pages scroll by a drag, and a tap on a list's row opens it in full. The
  game's buttons stay the game's.

## Translations

`games/<slug>.json` is in English, and is always the file that is matched and read. A translation is only words, in
`games/lang/<code>/<slug>.json`, where the code is that of BananaOS's language (`language` in
`/data/banana/settings.conf`). Spanish (`es`) has one for every game.

```json
{
  "strings": {
    "Castlevania: Aria of Sorrow": "Castlevania: Aria of Sorrow",
    "Status": "Estado",
    "Lives": "Vidas",
    "Lv {}": "Nv {}",
    "Jump high\nRun fast": "Salta alto\nCorre rápido"
  }
}
```

A text is looked up whole and exactly as written (case, spaces, punctuation and `\n` included). One without a translation,
or with an empty one, stays English. **So when you change an English text, change it in the translations too.** The texts
looked up are:

- the file's `title`;
- each page's `title` and `tab`;
- each widget's `label` (a static widget's or a list's `title` too), `text`, every one of its `items`, and both
  sides of every `rows` pair;
- a list's `fields[].label`;
- the labels in `enums` (the values, not the numbers); an enum used as a text's `charmap:` is letters, not words,
  and is left alone;
- a `format` that has `{}` in it (`"Lv {}"`), when the translation has as many `{}`. A named format (`thousands`,
  `time60`, `secs`, `hex`, `pad2`...) is not a word.

The same English text gets the same translation wherever it is in that file. To try a translation on the handheld, put it
in `/data/banana/companions/lang/<code>/<slug>.json` on the card: it is used instead of the app's, the whole of it (the two
aren't mixed). A file that isn't JSON, or has no `"strings"` object of texts, isn't used at all.

The app's own lines are in `lang/<code>.tsv`, by their English sentence.

## The format

This is schema 1, which every file in `games` has. `tools/games-validate.py` checks a file against it; with no file named,
it checks them all.

### File
One JSON file per game: `games/<slug>.json`, slug = the zip name without `.zip`, lowercased, every run of non
`[a-z0-9]` characters -> `-`, no leading/trailing `-` (v1's one-dash-per-character slug, `gauntlet---dark-legacy`, is accepted too) (e.g. `Advance Wars 2 - Black Hole Rising.zip` ->
`advance-wars-2-black-hole-rising.json`). Translations/ zips: the manifest's slug; on a clash with a main zip
(only `metroid-fusion`) prefix `tr-` (`tr-metroid-fusion.json`, matched by `crc32` with `"exclusive": true`).
UTF-8, plain JSON (no comments).

### Top level
| key | type | required | meaning |
|---|---|---|---|
| `schema` | 1 | yes | |
| `title` | string | yes | shown in the panel's header |
| `match` | object | yes | see Matching |
| `accent` | `"#rrggbb"` | yes | the game's colour (tab underline, bars, headings) |
| `quality` | `live-verified` / `live-unverified` / `reference-only` | yes | honest: verified = seen changing in a running game |
| `sources` | [string] | yes (may be empty) | where addresses/facts come from |
| `vars` | object | no (`{}`) | name -> Var; names `[A-Za-z_][A-Za-z0-9_]*` |
| `enums` | object | no | name -> {key: label}; keys decimal (`"12"`) or hex (`"0x0c"`) |
| `pages` | [Page] | yes | exactly the 7 page ids, each once (any order; the panel orders them) |
| `notes` | string | no | free text for maintainers, not shown |
| `genre`, `credit` | string | no | documentation (not shown) |

### Matching (`match`)
The engine reads the running ROM's header: game code (4 chars at 0xAC) and title (12 chars at 0xA0, trailing NULs
and spaces removed). CRC32 is of the whole `.gba` (as in No-Intro dats; for a zip the member's CRC from the zip
directory, so it costs nothing).
- `code`: string or [string] (several regions/revisions), e.g. `"AWRE"`.
- `title12`: string, the header title (optional, tightens `code`).
- `crc32`: [8-hex-digit string], lowercase or uppercase.
- `zip`: the collection's zip name (documentation; also matched against the ROM's file name).
- `exclusive`: bool (default false). True = match only by `crc32` (use for hacks/translations whose header is the
  base game's, so the base game's def doesn't take them, and vice versa).

Order: a def whose `crc32` lists the ROM's CRC wins; else `code` (+ `title12` if given) among non-exclusive defs; else
the ROM file name equal to `zip` (minus extension). Header codes of unlicensed/homebrew carts can be junk ("0000",
"    "): use `crc32` for those.

### Vars
A var is read from the game's memory (`addr`), or computed (`expr`), or a constant (`value`).
| key | meaning |
|---|---|
| `addr` | GBA bus address, `"0x0300_1A20"` style string (underscores allowed) or integer |
| `type` | `u8 u16 u32 s8 s16 s32 bcd8 bcd16 bcd32` (little endian; bcdN = N bits of packed BCD, low byte = lowest digits), `bool` (u8 != 0), `text` |
| `len` | `text` only: bytes (1-64, default 16) |
| `enc` | `text` only: `ascii` (default), or `charmap:<enum>` (each byte looked up in that enum; missing bytes -> `?`) |
| `term` | `text` only: terminator byte (default 0; -1 none) |
| `ptr` | `[pointerAddr, offset]` (then `addr` is optional, documentation only): read the u32 at pointerAddr, add offset, read there (pointer 0 or outside the readable ranges -> the var is "not available"). Offset may be negative. |
| `mask` `shift` `add` `mul` `div` | post-processing in this order: `(raw & mask) >> shift`, then `* mul`, `/ div` (integer, toward zero), `+ add`. `mask` hex string or int. |
| `expr` | computed from other vars, see Expressions. A var with `expr` has no `addr`. |
| `value` | a constant (number or string) |

Readable address ranges (what the emulators give, RetroArch's gpSP and mGBA cores too):
- EWRAM `0x02000000-0x0203FFFF`, IWRAM `0x03000000-0x03007FFF`: live, read about 4 times a second.
- ROM `0x08000000-0x09FFFFFF`: read from the ROM file by the app (constant: name tables, level names). A `ptr`
  whose pointer (in RAM) points into the ROM is followed too.
- Nothing else (no I/O, VRAM, OAM, palette, SRAM: gpSP doesn't map them).
A whole var (addr .. addr+size-1) must lie inside one range.

"Not available" (unreadable pointer, an error from the emulator, not yet read): numbers draw as `-`, bars empty, `when` false.

### Expressions
`expr`, page `when`, widget `when`, list `rowWhen`, and the numeric fields `max`/`total` (when given as a string) are
expressions in the language of BananaOS's layout themes (`src/expr.h`):
`+ - * / %`, `== != < <= > >=`, `&& || !`, `a ? b : c`, parentheses, numbers (decimal or `0x1F` hex), strings in `'single quotes'`, var names, and functions:
`min max clamp abs floor ceil round mod if` and, added for companions:
`band(a,b) bor(a,b) bxor(a,b) shl(a,n) shr(a,n) bit(v,n)` (0/1) `popcount(v)`.
`true`, `false`, `null` are reserved (not var names).
A string result is true when non-empty and not "0". Division is floating point (use `floor`).

### Enums
`"enums": {"areas": {"0": "Green Hill", "1": "Marble", "0x10": "Secret"}}` -> a `text` widget with `"enum": "areas"`
shows the label for the value (no label: the number). Also used by `charmap:` text encodings (key = byte).

### Pages
Exactly these 7 ids, each once:
| id | Pokémon analog | holds |
|---|---|---|
| `status` | party | the player/characters: HP, lives, level, stats, score, timer |
| `detail` | summary | one character/unit/vehicle in depth (a `list` the player taps a row of to open it) |
| `battle` | battle | the current enemy/boss/race: HP/state + a tip. Use `when` so it shows only in a fight |
| `map` | map | where: world/level/area, position, the game's structure |
| `bag` | bag | inventory, items, weapons, ammo, money, keys |
| `collection` | Pokédex | collectibles found/total |
| `progress` | badges | bosses beaten, stages cleared, completion, next goal |

Page keys: `id`, `title` (shown as the page heading), `tab` (optional short tab label, <= 9 chars; default = title),
`when` (expression; false -> the tab is greyed and the page says why; `battle` with a false `when` is hidden from the
tab bar like the Pokémon battle tab), `widgets` (non-empty list), `reference` (bool; default: true when no widget on
the page uses a memory var. A reference page carries a "Reference" badge).

Never an empty page: a page with nothing live holds static reference text (controls, item list, level list, boss
weaknesses) in your own words.

### Widgets
Every widget may have `when` (expression; false -> not drawn) and `label`.
| type | keys | draws |
|---|---|---|
| `number` | `value` (var name or expression), `format` | `label ......... 1234` |
| `text` | `value`, `enum` (optional) or a string var | `label ......... Green Hill` |
| `bar` | `value`, `max` (number, var or expression), `color` (`#rrggbb`, optional) | a labelled bar with `v/max` |
| `flags` | `value` (an int var), `items` [string] (bit 0 first; `""` skips a bit), `invert` (bool) | chips: lit = have |
| `count` | `value`, `total` (number/expression), `bits` (bool: popcount of value; default false) | `label  7 / 12` + a thin bar |
| `list` | `base`, `stride`, `n` (number or expression), `fields`, `rowWhen`, `title` | rows (tap one: its fields in full) |
| `static` | `text` (string; `\n` = new paragraph), `title` (optional) | wrapped paragraph |
| `grid` | as `flags`, drawn as a grid of small cells with the item names (for >12 bits) | |
| `kv` | `rows`: [[label, text], ...] static two-column table (controls, item effects) | |

`format` (number): a pattern with `{}` (`"${}"`, `"{}%"`, `"x{}"`), or a named one: `time60` (a frame count at
60/s -> `h:mm:ss`), `secs` (seconds -> `m:ss`), `hex`, `pad2`/`pad3`/`pad6` (zero padded), `thousands` (`12,345`).

`list`: `base` is an address (or `{"ptr": [pointerAddr, offset]}`), `stride` bytes per row, `n` rows (max 64).
`fields`: [{`name`, `label`, `off`, `type`, `len`/`enc` (text), `mask` `shift` `add` `mul` `div`, `enum`,
`format`}]; the first field is the row's name (drawn large at the left: put the name or id there). A field of
`"type": "index"` reads nothing: its value is the row's number (0 first; `add: 1` counts from one), e.g.
`{"name": "who", "type": "index", "enum": "charaboms"}` names a fixed array's rows. `rowWhen` sees each field by its `name` (and every var): e.g.
`"rowWhen": "hp > 0"`. The whole table (`stride * n` bytes, <= 4096) must lie in one readable range.

### Size and cost
The engine gathers vars into few reads (addresses within 512 bytes share one, up to 4 KB each), about 4 sets a second; a pointer var is read where the pointer pointed in the last set (one more set when it moved). Keep each def under ~64 distinct regions and a few KB read in total.

### Example
`tests/games` has three real files: Castlevania: Aria of Sorrow and Golden Sun read live values, Tetris Worlds is
reference pages.

### Schema 2: other systems
The engine can also read files for other systems (`"schema": 2`, with a `"system"`), whose memory maps are in
`games/systems` (gba, nds, nes, snes, gb, gbc). **The app doesn't use them yet**: BananaOS starts it for GBA and DS games
only, and of the DS games it takes the Pokémon ones. What differs from schema 1:

- The files are in a folder of the system's name, `games/<system>`.
- Matching: `crc32` (of the whole file, up to 32 MB), the header's id (`serial`, or `code`) and `header_title`, or the
  file's name (`zip`).
- Addresses are the system's own, inside a RAM region of its map; or `"ra": "0x..."`, an address as RetroAchievements'
  memory notes give it. `"endian": "be"` on a var (default: the system's). There are the types `u24` and `s24` too.
- `status` is the only page that is required. Tabs of pages left out aren't shown.
- ROM addresses can't be read.
