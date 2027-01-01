#!/bin/bash
# Runs the Lua tests: test.sh [names], such as test.sh Envelope Chain
# Each one that can runs by itself, all at once, and then every one runs in REAPER in a project tab of its own.
. "$(dirname "$0")/common.sh"
names=("$@"); [ $# -gt 0 ] || for f in "$ROOT"/tests/*_test.lua; do n=$(basename "$f"); names+=("${n%_test.lua}"); done
bad=0
report() { if grep -q " 0 failed" "$2" && ! grep -q "ERROR" "$2"; then echo "ok    $1  $(grep -a "checks passed\|passed, " "$2" | tail -1)"; else echo "FAIL  $1"; tail -12 "$2"; bad=1; fi; }
only_reaper=" Chain Device Key Modulation Remote Sidechain "
if command -v lua >/dev/null; then
  for n in "${names[@]}"; do [[ $only_reaper == *" $n "* ]] || lua "$ROOT/tests/${n}_test.lua" > "$OUT/alone_$n.txt" 2>&1 & done; wait
  for n in "${names[@]}"; do [[ $only_reaper == *" $n "* ]] || report "$n by itself" "$OUT/alone_$n.txt"; done
fi
for n in "${names[@]}"; do "$(dirname "$0")/run.sh" --test "$ROOT/tests/${n}_test.lua" 90 > "$OUT/reaper_$n.txt"; report "$n in REAPER" "$OUT/reaper_$n.txt"; done
exit $bad
