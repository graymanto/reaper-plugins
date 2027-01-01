#!/bin/bash
# Builds compiled plugins and runs their tests, up to three at once: build.sh [folders], such as build.sh NoteFX RackManager
# Prints our own warnings and errors, and the test results. Pictures from the tests are in compiled/<folder>/build.
. "$(dirname "$0")/common.sh"
cd "$ROOT/compiled" || exit 1
names=("$@"); [ $# -gt 0 ] || for f in */CMakeLists.txt; do names+=("${f%/*}"); done
juce="$PWD/CurveShaper/build/_deps/juce-src" # one copy of JUCE for every build. CurveShaper's build fetches it.
one() {
  local smoke=$(grep -o "[A-Z]*_BUILD_SMOKE" "$1/CMakeLists.txt" | head -1) log="$OUT/build_$1.log" use=()
  [ -d "$juce" ] && [ "$1" != CurveShaper ] && use=("-DJUCE_DIR=$juce")
  cmake -S "$1" -B "$1/build" -DCMAKE_BUILD_TYPE=Release "-D$smoke=ON" "${use[@]}" > "$log" 2>&1 && cmake --build "$1/build" --parallel 4 >> "$log" 2>&1
  local failed=$?
  { echo "== $1"; grep -aE "error|warning: |\*\*\*" "$log" | grep -v juce-src | sort -u | head -20
    if [ $failed -ne 0 ]; then echo "BUILD FAILED, see $log"; else ctest --test-dir "$1/build" --output-on-failure 2>&1 | grep -aE "Failed|FAILED|tests passed|checks"; fi; } > "$OUT/build_$1.txt"
}
if [ ! -d "$juce" ]; then one CurveShaper; fi
n=0; for name in "${names[@]}"; do one "$name" & n=$((n + 1)); [ $((n % 3)) -eq 0 ] && wait; done; wait
bad=0; for name in "${names[@]}"; do cat "$OUT/build_$name.txt"; grep -q "100% tests passed" "$OUT/build_$name.txt" || bad=1; done; exit $bad
