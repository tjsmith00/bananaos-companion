#!/bin/sh
# Every test of the companion, GBA and DS (make test builds them first). Output and pictures: tests/out.
# The tests don't depend on each other: all are started at once (a few seconds in all).
# With the player's own games more is checked: GBA_ROMS, GBA_HACKS and NDS_ROMS name folders of them (never in the repo).
cd "$(dirname "$0")/.." || exit 1
OUT=$PWD/tests/out; T=build/tests
rm -rf "$OUT"; mkdir -p "$OUT"
export TMPDIR="$OUT" BANANA_GBA_GUIDE="$PWD/guides/gba-pokemon" BANANA_NDS_GUIDE="$PWD/guides/nds-pokemon"
run() { # <name> <command...>
    n=$1; shift
    ( if "$@" > "$OUT/$n.log" 2>&1; then echo "ok   $n"
      else echo "FAIL $n: $(grep -m3 -E 'FAIL|error' "$OUT/$n.log")"; : > "$OUT/$n.failed"; fi ) &
}
run guides python3 -I tools/nds-validate.py -q
run guide $T/guide-test tests/nds-guide "$BANANA_NDS_GUIDE"
run complink $T/complink-test
run soft-base $T/soft-base-test
# the other games: their files, the engine that reads them, and every page of every one drawn (in four parts)
run games-files python3 -I tools/games-validate.py -q
run games-list python3 -I tools/games-list.py --check
run gamecomp $T/gamecomp-test "$OUT" "$PWD/tests/games" "$PWD/games"
for i in 0 1 2 3; do run games-$i $T/games-test "$OUT" assets/rnds tests/themes games $i 4; done
# GBA
run pokemon $T/pokemon-test "$OUT"
run gba-rom $T/gba-rom-test
run gba-exp $T/gba-exp-test
run gba-live $T/gba-live-test
# the app itself, beside a made-up game (after the test that makes the game)
wait
run app $T/app-test build/companion "$OUT"
# DS
run nds-rom $T/nds-rom-test
run nds-romfile $T/nds-romfile-test
run nds-ram $T/nds-ram-test
run nds-townmap $T/nds-townmap-test
run nds-logic $T/nds-logic-test
# the pages both share, drawn at both panel sizes
run pages $T/nds-pages-test "$OUT" assets/rnds tests/themes
if [ -n "$GBA_ROMS" ]; then run gba-pages $T/gba-pages-test "$OUT" assets/rnds "$GBA_ROMS" "$BANANA_GBA_GUIDE"
else echo "SKIP gba-pages, and the real-ROM parts of gba-rom: no GBA_ROMS"; fi
[ -n "$NDS_ROMS" ] || echo "SKIP the real-ROM part of nds-townmap: no NDS_ROMS"
wait
for f in "$OUT"/*.failed; do [ -e "$f" ] && exit 1; done
exit 0
