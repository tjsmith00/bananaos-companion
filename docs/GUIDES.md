# The guide files

(From BananaOS's docs/COMPANIONS.md. In this repo the files are in `guides/nds-pokemon` and `guides/gba-pokemon`, the check is `tools/nds-validate.py`.)

## DS Pokémon guide data (the DS Pokémon companion)
The DS Pokémon companion (design: `docs/superpowers/specs/2026-11-02-nds-pokemon-companion-design.md`) reads names, trainer
teams, encounter tables, learnsets, items and Pokédex text from the player's own ROM at run time. What a ROM can't say, the
story order, level caps, what opens up when, secrets, how to evolve things in this game, version exclusives, is ours: one
file per game in `/usr/share/banana/companions/nds-pokemon/<game>.json` (`diamond pearl platinum heartgold soulsilver
black white black2 white2`), written from facts in our own words, never copied. Every entry names its source on ONE line
and has a quality: `reference-only` (written from web research) or `live-verified` (checked on a running game, with a
`checked` line). The companion marks reference-only advice as such and drops anything a ROM or a running game contradicts.

Tools: `tools/companions/nds-validate.py` (the schema is in its header; `--stats` counts the entries and lists the places that
still lack a game id), the loader `ui/src/nds/guide.{h,cpp}` into `GuideData` (`ui/src/nds/model.h`), its host test
`ui/tests/guide-test.cpp` (`make test`). Files allow `//` and `/* */` comments and trailing commas.

### File
```
{ "schema": 1, "kind": "nds-pokemon-guide", "game": "platinum", "code": "CPUE", "title": "Pokemon Platinum", "revision": 1,
  "sources": ["Bulbapedia ...", "Serebii ..."],
  "places":     { "oreburgh-city": { "name": "Oreburgh City", "zone": null } },
  "milestones": [ { "id": "gym-1", "name": "Gym 1: Roark", "kind": "gym", "place": "oreburgh-city", "leader": "Roark",
                    "theme": "rock", "level_cap": 14, "foe": { "name": "Roark", "class": "Leader", "ace_level": 14 },
                    "done_when": "badge:1", "opens": ["route-207"], "tips": "...", "quality": "reference-only", "source": "Bulbapedia: Roark" } ],
  "steps": [], "secrets": [], "evolutions": [], "notes": [] }
```
- **places**: every place the file mentions, by key. `name` is the place as the game shows it in English; `zone` is the game's own
  map/zone id, or `null` while it is not known (`zones`: more ids, e.g. interiors). The loader resolves a `null` by the place's
  name against the ROM's location names (`GuideResolver`, `guideResolver(rom)`); names it can't find end in
  `GuideData::unresolved`. Ids are never invented: the shipped files carry the ids read from the supported releases'
  ROMs (all places resolved on all nine), and the place names are the ROM's spelling (HeartGold's "Lighthouse", Black 2's "PWT").
- **milestones**, in story order: `kind` gym / rival / team / elite4 / champion / postgame / legendary / story; `level_cap` the
  highest level on the foe's side (a legendary's own level; a recommended level for story steps, which may leave it out); `theme` a type (gyms, Elite Four); `foe` how the trainer is found in the ROM (name + class
  text, `ace_level` picks the right team when several share the name) or `trainer_ids` when known (name/class are the ROM's text: a player-named rival is stored as a placeholder, "Cedric" in Gen IV and "Rival" in Black 2/White 2; `foe` may be a list: a fight with several possible opponents, e.g. the starter-dependent first gym; all their ids are kept); `done_when` is `badge:N`
  (the Nth badge bit, 1-8, 1-16 in HeartGold/SoulSilver with Johto first), `flag:N` (a story flag: the GBA games', and the DS games' when the RAM reader has it),
  `champion` (the game clear flag, set at the first Hall of Fame: FireRed and LeafGreen clear the Champion's trainer flags there),
  `later` (done once any later milestone is) or `none`; `done_flags` are the game's own flags for that one alone (a legend fought, a
  Frontier symbol: done when all are set). A `none` the save can't show done (no foe, no flags) with no story goal after it is passed
  over for the first that can be, and stays unticked; `opens` lists the places that become reachable while it is the goal
  (the loader adds them up, so a milestone's `reachableZones` is everything opened up to and including it); `tips` is the preparation.
- **steps** (tips tied to a `stage` milestone and `places`), **secrets** (`kind` hidden-item / gift / event / trade / tip /
  legendary / shiny, a `place`, `x`/`y` tiles when known (`grid` "map" = the place's own grid, the default; "world" = the overworld's global tile grid, which the Gen IV decompilations use), a `condition`), **evolutions** (`species` = national number plus its
  English `name`, which the validator checks; several per species are joined into `evolutionNotes`), **notes** (`kind` exclusive /
  roamer / grotto / gift / legendary / trade / version / tip; `species` + `names`).
- Every entry: unique `id` (`[a-z0-9-]+`), `quality`, `source` (one line, at most 160 characters). Text fields at most 480 characters:
  a hint, not a guide page.

### Loader
`loadGuide(game, out, &why, &resolver)` (or `loadGuideFile`). A file of another game or schema is refused; a broken entry is
skipped and counted in `why`. `$BANANA_NDS_GUIDE` redirects the folder for tests.

### The GBA games (the GBA Pokémon companion)
On the game panel the companion and the panel's menu (its tiles) switch as the DS companion and the game's bottom screen
do: one button in the top-right corner - the DS companion's icon on the menu's header (with the red count of new
notices), the pages' **Menu** in the same place - and the back button beside F (Settings > Other systems > Buttons > Game
Boy Advance > Back, job **Companion**; L2/R2/L3/R3 can take it too). F always shows the menu, where its combos are
printed. The companion shows first; a battle starting shows its Battle page while it is open. The Game companion
(other GBA games) switches the same way.

The GBA Pokémon companion reuses the DS pages (design: `docs/superpowers/specs/2026-11-03-gba-pokemon-companion-design.md`), so
its guide data is the same schema (`"kind": "nds-pokemon-guide"`), one file per game in
`/usr/share/banana/companions/gba-pokemon/<game>.json`: `ruby` (AXVE), `sapphire` (AXPE), `emerald` (BPEE), `firered` (BPRE),
`leafgreen` (BPGE), English. `tools/companions/nds-validate.py` checks them too (national numbers up to 386; a game's file must
sit in its own folder).
- **places**: the name is the region map section's name as the ROM has it, upper case (`"ROUTE 101"`, `"MT. MOON"`,
  `"POKéMON TOWER"`, `"DIGLETT’S CAVE"`), and `zone` / `zones` are the section ids (MAPSEC) that carry that name, read from
  the supported ROMs (duplicates such as FireRed's two `ROUTE 4` sections are both listed). Ruby/Sapphire's hideout section
  (66) is spelled `{EVIL_TEAM} HIDEOUT` in the ROM, a placeholder the game fills in, so it decodes as `" HIDEOUT"`: the files
  name it `MAGMA HIDEOUT` / `AQUA HIDEOUT` and give the id.
- **secrets**: hidden items carry `x`/`y` (grid `map`) only when the section has one outdoor map; they are that map's own tile
  coordinates as the decompilations list them (`map.json` `bg_events`, no camera offset). Caves and multi-area sections say
  the floor or area in `condition` instead.
- **foe**: names and classes are the ROM's (upper case). FireRed/LeafGreen's player-named rival is stored as `TERRY`
  (class `RIVAL`, `CHAMPION` at the league); the Ruby/Sapphire/Emerald rival is listed as both `MAY` and `BRENDAN`.
- **trainer_ids** stand beside every foe: the names are the English ROM's, and the Spanish releases' are their own (the ids are the
  same; the validator asks for them). The flags in `done_flags` and `flag:N` are pret's (`include/constants/flags.h`).
- Levels, teams and place names were checked against the ROMs' own tables; the story facts are `reference-only`.

### The GBA ROM hacks
The pages read the hacks in `ui/src/gba/hacks.cpp`'s list, each told by its whole ROM's CRC-32 (one release of it: another
version is another ROM, added once its guide is checked against it). Any other ROM hack isn't supported: the panel shows
"Not supported" alone, and its tiles without the pages' tabs (2026-11-06, the owner). A milestone is done by its rule, or
when its foe is beaten (the save's trainer flags, 0x500 + the trainer's id; `tests/gba-rom-test` with
`BANANA_GBA_GUIDE` checks every guide's foes and places against its ROM).

A hack's guide is `gba-pokemon/<key>.json` with `"game": "<key>"` and its base game's code (`ui/src/gba/hacks.cpp`, the
GAMES table in `ui/src/nds/guide.cpp`): `glazed`, `golden-glazed`, `glazed-unofficial`, `heart-and-soul`, `lazarus`,
`seaglass`, `soulgold` (BPEE) and `gaia` (BPRE); national numbers up to 1500 (the validator checks names to 649), the
`fairy` theme allowed, badges 1-16 for the Glazed releases (Tunod + Johto) and Heart & Soul (Johto + Kanto).
- **places** carry a `name` only: the loader resolves it against that ROM's region map section names (case and punctuation
  ignored). Every name was checked to be a section with at least one map in that ROM (the expansion builds' tables are
  read at the base their code points at; SoulGold's map headers keep a 16-bit section id). Names are written as the ROM
  has them, in its own case (`"Mt Mortar"` in SoulGold, `"Dragon‘s Den"` in Glazed).
- **foe**: names and levels from that ROM's trainer table, by name and the team's top level; leaders with several teams
  (Normal/Hard, or Heart & Soul's and SoulGold's gyms 5-7 that scale with your badges) list each variant. The Heart & Soul
  and SoulGold rival is stored under the player-named placeholder (a control code), so those fights give a level cap and
  no foe.
