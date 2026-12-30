#!/bin/sh
# run by the Store before it removes the app: its switches go with it, so an install starts on (an update keeps them), and
# the list of the card's games it made
rm -f "$(dirname "$0")/switch.conf" "${BANANA_DATA:-/data/banana}/cache/companion-games.tsv"
