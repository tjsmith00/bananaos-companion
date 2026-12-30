#!/bin/sh
# run by the Store before it removes the app: its switch goes with it, so an install starts on (an update keeps it)
rm -f "$(dirname "$0")/switch.conf"
