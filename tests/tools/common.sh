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
in_reaper() {
  rm -f "$OUT/result.txt"
  running || { open -a REAPER; sleep 7; }
  "$REAPER" -nonewinst "$1" >/dev/null 2>&1 &
  await "$2"
}
await() {
  for _ in $(seq $(($1 * 5))); do grep -qx DONE "$OUT/result.txt" 2>/dev/null && { grep -vx DONE "$OUT/result.txt"; return 0; }; sleep .2; done
  cat "$OUT/result.txt" 2>/dev/null
  echo "No answer after $1 seconds. Look for an open dialog in REAPER, such as \"ReaScript Error\" or \"Render Warning\"."
  return 1
}
