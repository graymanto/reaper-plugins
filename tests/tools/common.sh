# Shared by the tools in this folder. macOS only.
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
REAPER="${REAPER:-/Applications/REAPER.app/Contents/MacOS/REAPER}"
RESOURCES="${REAPER_RESOURCES:-$HOME/Library/Application Support/REAPER}"
VST3="$HOME/Library/Audio/Plug-Ins/VST3"
OUT="${OUT:-${TMPDIR:-/tmp}/grayman-tests}"; OUT="${OUT//\/\///}"
mkdir -p "$OUT"
printf '<REAPER_PROJECT 0.1 "7.0" 0\n>\n' > "$OUT/blank.RPP"

running() { pgrep -x REAPER >/dev/null; }

# in_reaper <wrapper> <seconds>: runs a Lua file in REAPER and waits for the line DONE in result.txt
# REAPER can lose a script that arrives while it is busy. So the file removes "waiting" when it starts, and is sent again if it hasn't.
in_reaper() {
  local sent="$OUT/sent-$(basename "$1")" # a name of its own: running the same file again closes a window it opened
  rm -f "$OUT/result.txt"
  running || { open -a REAPER; sleep 7; }
  { echo 'if not os.remove([['"$OUT"'/waiting]]) then return end'; cat "$1"; } > "$sent"; : > "$OUT/waiting"
  "$REAPER" -nonewinst "$sent" >/dev/null 2>&1 &
  for _ in $(seq 30); do [ -f "$OUT/waiting" ] || break; sleep .2; done
  [ -f "$OUT/waiting" ] && { "$REAPER" -nonewinst "$sent" >/dev/null 2>&1 & }
  await "$2"
}
await() {
  for _ in $(seq $(($1 * 5))); do grep -qx DONE "$OUT/result.txt" 2>/dev/null && { grep -vx DONE "$OUT/result.txt"; return 0; }; sleep .2; done
  cat "$OUT/result.txt" 2>/dev/null
  echo "No answer after $1 seconds. Look for an open dialog in REAPER, such as \"ReaScript Error\" or \"Render Warning\"."
  return 1
}

# REAPER reads plugins and menus only when it starts. quit_reaper closes it, and open_reaper opens it with the same projects.
# It isn't closed while a project has unsaved changes. Undo history is lost, so ask first if someone is using REAPER.
quit_reaper() {
  projects=""
  running || return 0
  projects="$("$ROOT/tests/tools/run.sh" "$ROOT/tests/tools/quit.lua")" || { echo "$projects"; exit 1; }
  case "$projects" in *"NOT QUIT"*|*ERROR*) echo "$projects"; exit 1;; esac
  for _ in $(seq 60); do running || return 0; sleep .5; done
  echo "REAPER is still running. Look for an open dialog."; exit 1
}
open_reaper() {
  local first=true p
  while IFS= read -r p; do
    [ -f "$p" ] || continue
    if $first; then open -a REAPER "$p"; sleep 7; first=false; else echo "Was also open: $p"; fi
  done <<< "$projects"
  $first && open -a REAPER
  return 0
}
