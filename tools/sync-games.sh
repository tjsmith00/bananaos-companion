#!/bin/sh
# The game files (games/: one for each game that isn't a Pokémon game) and what reads them, taken from a BananaOS checkout,
# where people add and mend them too:   tools/sync-games.sh <BananaLinux checkout> [commit, default origin/main]
# Look at the difference before committing it: a change made here and not there would be undone.
set -eu
cd "$(dirname "$0")/.."
SRC=${1:?usage: tools/sync-games.sh <BananaLinux checkout> [commit]}
REV=$(git -C "$SRC" rev-parse "${2:-origin/main}")
C=system/rootfs/usr/share/banana/companions
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
git -C "$SRC" archive "$REV" $C ui/src/gamecomp.cpp ui/src/gamecomp.h ui/src/expr.cpp ui/src/expr.h \
    ui/tests/gamecomp-test.cpp ui/tests/companions tools/companions/validate.py docs/COMPANIONS.md | tar x -C "$T"
# (the Pokémon guides in the same folder: guides/ here)
rm -rf "$T/$C/gba-pokemon" "$T/$C/nds-pokemon" "$T/$C"/lang/*/gba-pokemon "$T/$C"/lang/*/nds-pokemon games tests/games
cp -r "$T/$C" games
cp "$T"/ui/src/gamecomp.* "$T"/ui/src/expr.* src/
cp "$T/docs/COMPANIONS.md" docs/GAMES.md
cp "$T/ui/tests/gamecomp-test.cpp" tests/
cp -r "$T/ui/tests/companions" tests/games
# (the files are in games/ here)
python3 -I - "$T/tools/companions/validate.py" tools/games-validate.py <<'EOF'
import re, sys
s = open(sys.argv[1], encoding="utf-8").read()
s, n = re.subn(r'"\.\.", "\.\.", "system", "rootfs", "usr", "share", "banana",\s*"companions"', '"..", "games"', s)
assert n == 2, "validate.py: its paths have changed (%d)" % n
open(sys.argv[2], "w", encoding="utf-8").write(s)
EOF
echo "$REV" > games/FROM
python3 -I tools/games-validate.py -q
git status --short games src docs tools | wc -l
