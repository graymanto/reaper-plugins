#!/bin/bash
# Runs a Lua script in REAPER and prints what it says: run.sh [--tab] script.lua [seconds]
# The script can use OUT (a folder for its files), ROOT (this repository) and say("text").
# A script that carries on with defer sets LATER = true, and calls finish() at the end.
# --tab runs it in a new project tab, and closes every tab it opened. Without it, it runs in the project that is open.
. "$(dirname "$0")/common.sh"
tab=false test=false
[ "$1" = --tab ] && { tab=true; shift; }
[ "$1" = --test ] && { tab=true test=true; shift; } # also waits for the result that a file in tests/ writes
script="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"; [ -f "$script" ] || { echo "No such script: $1"; exit 1; }
cat > "$OUT/run.lua" <<L
OUT, ROOT, NEW_TAB, TEST = [[$OUT/]], [[$ROOT/]], $tab, $test
RUN = [[$script]]
dofile(ROOT .. "tests/tools/run.lua")
L
in_reaper "$OUT/run.lua" "${2:-35}"
