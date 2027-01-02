#!/bin/sh
# Every test of the companion, GBA and DS, or only the ones named:   sh tests/run.sh [name...]
# (make test builds them first; for one: make build/tests/<name>-test). What each prints, and its pictures: tests/out.
# The tests don't depend on each other, so all are started at once (a few seconds in all), but for app: it needs the
# game that pokemon makes, and comes after it.
# With the player's own games more is checked. These name folders of them (never in the repo):
#   GBA_ROMS        the GBA Pokémon games: gba-rom, gba-pages
#   GBA_HACKS       the ROM hacks of them, each in it or one folder down: gba-rom, gba-exp
#   NDS_ROMS        the DS Pokémon games: nds-rom, nds-townmap
#   NDS_RAM_DUMPS   a DS's RAM as recorded while playing: nds-ram, nds-rom
# PAD=1 makes up a gamepad for a few seconds (needs the right to write /dev/uinput), and app presses its buttons.
cd "$(dirname "$0")/.." || exit 1
OUT=$PWD/tests/out; T=build/tests; ONLY=$*; KNOWN=
[ -n "$ONLY" ] || rm -rf "$OUT"
mkdir -p "$OUT"; rm -f "$OUT"/*.failed
export TMPDIR="$OUT" BANANA_GBA_GUIDE="$PWD/guides/gba-pokemon" BANANA_NDS_GUIDE="$PWD/guides/nds-pokemon"
wanted() { # <name>   ("games" is all of games-0, games-1...)
    [ -z "$ONLY" ] && return
    case " $ONLY " in *" $1 "*|*" ${1%-[0-9]} "*) return 0;; esac
    return 1
}
check() { # <name> <command...>
    n=$1; shift
    "$@" > "$OUT/$n.log" 2>&1; status=$?
    [ $status = 0 ] && { echo "ok   $n"; return; }
    why=$(grep -m3 -E 'FAIL|error' "$OUT/$n.log")
    # (one that crashed has often said nothing of it)
    [ $status -gt 128 ] && why="stopped by signal $((status - 128)), after: $(tail -n 1 "$OUT/$n.log")"
    echo "FAIL $n: ${why:-exit status $status: $(tail -n 1 "$OUT/$n.log")}   (tests/out/$n.log)"
    : > "$OUT/$n.failed"
}
run() { # <name> <command...>
    case "$KNOWN " in *" ${1%-[0-9]} "*) ;; *) KNOWN="$KNOWN ${1%-[0-9]}";; esac
    wanted "$1" && check "$@" &
}
run guides python3 -I tools/nds-validate.py -q
run guide $T/guide-test tests/nds-guide "$BANANA_NDS_GUIDE"
run complink $T/complink-test
run soft-base $T/soft-base-test
# the other games: their files, the engine that reads them, and every page of every one drawn (in four parts)
run games-files python3 -I tools/games-validate.py -q
run games-list python3 -I tools/games-list.py --check
run gamecomp $T/gamecomp-test tests/games games
for i in 0 1 2 3; do run games-$i $T/games-test "$OUT" assets/rnds games $i 4; done
# GBA, and the app itself beside a made-up game
KNOWN="$KNOWN pokemon app"
{
    if wanted pokemon || wanted app; then check pokemon $T/pokemon-test "$OUT"; fi
    wanted app && check app $T/app-test build/companion "$OUT"
} &
run gba-rom $T/gba-rom-test
run gba-exp $T/gba-exp-test
run gba-live $T/gba-live-test
[ -z "$GBA_ROMS" ] || run gba-pages $T/gba-pages-test "$OUT" assets/rnds "$GBA_ROMS" "$BANANA_GBA_GUIDE"
# DS
run nds-rom $T/nds-rom-test
run nds-romfile $T/nds-romfile-test
run nds-ram $T/nds-ram-test
run nds-townmap $T/nds-townmap-test
run nds-logic $T/nds-logic-test
# the pages both share, drawn at both panel sizes
run nds-pages $T/nds-pages-test "$OUT" assets/rnds tests/themes
wait
bad=0
for n in $ONLY; do
    case "$KNOWN " in *" ${n%-[0-9]} "*) ;; *) echo "FAIL no test called $n (gba-pages needs GBA_ROMS); there are:$KNOWN"; bad=1;; esac
done
if [ -z "$ONLY" ]; then
    [ -n "$GBA_ROMS" ] || echo "SKIP gba-pages, and the real games in gba-rom: no GBA_ROMS"
    [ -n "$GBA_HACKS" ] || echo "SKIP the ROM hacks in gba-rom and gba-exp: no GBA_HACKS"
    [ -n "$NDS_ROMS" ] || echo "SKIP the real games in nds-rom and nds-townmap: no NDS_ROMS"
    [ -n "$NDS_RAM_DUMPS" ] || echo "SKIP the recorded RAM in nds-ram and nds-rom: no NDS_RAM_DUMPS"
    [ -n "$PAD" ] || echo "SKIP the button that opens the pages, pressed on a made-up gamepad, in app: no PAD=1"
fi
for f in "$OUT"/*.failed; do [ -e "$f" ] && bad=1; done
exit $bad
