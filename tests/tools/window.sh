#!/bin/bash
# Drives one of our ReaImGui windows with a simulated mouse, which also works while the window is in the background.
#   window.sh open Envelope_Editor.lua     opens a test copy of the window, for the project that is open
#   window.sh do 'click{40,120} shot()'    runs Lua in it. With no text, reads it from standard input.
#   window.sh close
# window.lua lists what "do" can use.
. "$(dirname "$0")/common.sh"
case "$1" in
  open)
    printf 'OUT, ROOT, WINDOW = [[%s/]], [[%s/]], [[%s]]\ndofile(ROOT .. "tests/tools/window.lua")\n' "$OUT" "$ROOT" "$2" > "$OUT/window.lua"
    rm -f "$OUT/job.lua"; in_reaper "$OUT/window.lua" 20;;
  do)
    rm -f "$OUT/result.txt"; if [ $# -gt 1 ]; then printf '%s\n' "$2"; else cat; fi > "$OUT/job.tmp"; mv "$OUT/job.tmp" "$OUT/job.lua"; await 30;;
  close) "$0" do 'quit()';;
  *) sed -n '2,7p' "$0";;
esac
