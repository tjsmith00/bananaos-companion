#!/usr/bin/env python3
"""The list of the other GBA games in docs/SUPPORTED-GAMES.md, written from games/*.json.

  python3 tools/games-list.py           writes it (all that is under the marker line; what is above is written by hand)
  python3 tools/games-list.py --check   exit status 1 when it isn't up to date (tests/run.sh)
"""
import collections
import glob
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PAGE = os.path.join(ROOT, "docs", "SUPPORTED-GAMES.md")
MARKER = "<!-- From here on written by tools/games-list.py: don't edit -->\n"
QUALITY = {"live-verified": "Live", "live-unverified": "Live, unchecked", "reference-only": "Notes"}
# the last letter of a game's code
REGIONS = {"E": "USA", "P": "Europe", "J": "Japan", "F": "France", "S": "Spain", "D": "Germany", "I": "Italy"}


def listed(value):
    return [value] if isinstance(value, str) else list(value or [])


def version(match):
    if match.get("exclusive"):
        return "only the ROM with CRC-32 " + ", ".join("`%s`" % c.lower() for c in listed(match.get("crc32")))
    codes = listed(match.get("code"))
    return ", ".join(dict.fromkeys(REGIONS.get(c[3:4], "code `%s`" % c) for c in codes))


def sort_key(title):
    return re.sub(r"^(the|a) ", "", title.lower())


def build():
    games = []
    for path in glob.glob(os.path.join(ROOT, "games", "*.json")):
        with open(path, encoding="utf-8") as f:
            d = json.load(f)
        games.append((sort_key(d["title"]), d["title"], os.path.basename(path), QUALITY[d["quality"]], version(d["match"])))
    games.sort()
    count = collections.Counter(g[3] for g in games)
    letters = collections.OrderedDict()
    for g in games:
        letters.setdefault(g[0][0].upper() if g[0][0].isalpha() else "0-9", []).append(g)
    out = ["", "| Pages | Games | |", "|---|---|---|",
           "| **Live** | %d | read from the game as you play, and seen working in a running game |" % count["Live"],
           "| **Live, unchecked** | %d | read from the game too, but not seen working yet: some of it may be wrong |"
           % count["Live, unchecked"],
           "| **Notes** | %d | written notes about the game: nothing is read from it |" % count["Notes"],
           "", "%d games: " % len(games) + " · ".join("[%s](#%s)" % (k, k.lower()) for k in letters)]
    for letter, rows in letters.items():
        out += ["", "### " + letter, "", "| Game | Pages | Version |", "|---|---|---|"]
        out += ["| [%s](../games/%s) | %s | %s |" % (t.replace("|", "\\|"), f, q, v) for _, t, f, q, v in rows]
    return "\n".join(out) + "\n"


def main():
    with open(PAGE, encoding="utf-8") as f:
        page = f.read()
    head, marker, _ = page.partition(MARKER)
    if not marker:
        sys.exit("error: %s has no marker line" % PAGE)
    new = head + marker + build()
    if "--check" in sys.argv[1:]:
        if new != page:
            sys.exit("error: docs/SUPPORTED-GAMES.md is not up to date: run python3 tools/games-list.py")
        return
    with open(PAGE, "w", encoding="utf-8") as f:
        f.write(new)


main()
