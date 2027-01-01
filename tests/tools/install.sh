#!/bin/bash
# Copies scripts and JSFX into REAPER, and any compiled plugins named by folder: install.sh [folders], such as install.sh RackManager
# REAPER keeps an old plugin loaded, so for those it is quit and opened again with the same projects.
# It won't do that while a project has unsaved changes. Undo history is lost, so ask first if someone is using REAPER.
. "$(dirname "$0")/common.sh"
for d in Scripts Effects; do rsync -a --exclude .DS_Store "$ROOT/$d/Grayman/" "$RESOURCES/$d/Grayman/"; done; echo "Copied scripts and JSFX"
[ $# -gt 0 ] || exit 0
for d in "$@"; do ls -d "$ROOT/compiled/$d/build/"*_artefacts/Release/VST3/*.vst3 >/dev/null 2>&1 || { echo "$d isn't built"; exit 1; }; done
projects=""
if running; then
  projects="$("$(dirname "$0")/run.sh" "$ROOT/tests/tools/quit.lua")" || { echo "$projects"; exit 1; }
  case "$projects" in *"NOT QUIT"*|*ERROR*) echo "$projects"; exit 1;; esac
  for _ in $(seq 60); do running || break; sleep .5; done
  running && { echo "REAPER is still running. Look for an open dialog."; exit 1; }
fi
for d in "$@"; do for v in "$ROOT/compiled/$d/build/"*_artefacts/Release/VST3/*.vst3; do rsync -a --delete "$v/" "$VST3/$(basename "$v")/" && echo "Installed $(basename "$v")"; done; done
first=true
while IFS= read -r p; do
  [ -f "$p" ] || continue
  if $first; then open -a REAPER "$p"; sleep 7; first=false; else echo "Was also open: $p"; fi
done <<< "$projects"
$first && open -a REAPER
exit 0
