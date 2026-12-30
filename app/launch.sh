#!/bin/sh
# the tile on the Apps shelf (the Store writes it): the app's own screen. Beside a game BananaOS starts it by companion.conf
exec "$(dirname "$0")/companion" --home
