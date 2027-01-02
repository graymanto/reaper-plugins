#!/bin/bash
# Puts our windows and actions in REAPER's Extensions > User menu, on toolbar 2 and on MIDI toolbar 1, as listed in menu.txt: menu.sh [--check]
# It only adds what is missing, and takes out what menu.txt says to. Anything you moved, renamed or added yourself stays.
# REAPER reads its menus when it starts, so it is restarted if something changes. --check only says what would change.
. "$(dirname "$0")/common.sh"
here="$ROOT/tests/tools" ini="$RESOURCES/reaper-menu.ini"
ids="$("$here/run.sh" "$here/menu.lua")" || { echo "$ids"; exit 1; }
printf '%s\n' "$ids" > "$OUT/menu-ids.txt"
change="$(python3 "$here/menu.py" "$ini" "$here/menu.txt" "$OUT/menu-ids.txt")" || { echo "$change"; exit 1; }
[ -n "$change" ] || { echo "The menu and toolbars are up to date"; exit 0; }
echo "$change"
[ "$1" = --check ] && exit 0
quit_reaper
cp "$ini" "$ini.before-grayman" # the last one, in case
python3 "$here/menu.py" "$ini" "$here/menu.txt" "$OUT/menu-ids.txt" --write >/dev/null
open_reaper
