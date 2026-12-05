#!/usr/bin/env bash
#
# Check every built plugin against the CLAP and VST3 specs:
#   clap-validator for .clap, pluginval (strictness 10, real-time checks)
#   for .vst3. Both are expected in ~/.local/bin; see AGENTS.md.
#
#   ./validate.sh          all plugins
#   ./validate.sh NAME     one plugin, e.g. granular2

set -uo pipefail
cd "$(dirname "$0")"

name="${1:-*}"
log=build/validate
mkdir -p "$log"
failed=()

for p in build/bin/$name.clap; do
  [ -e "$p" ] || continue
  b=$(basename "$p")
  echo "==> clap-validator $b"
  if clap-validator validate "$p" > "$log/$b.txt" 2>&1; then
    sed 's/\x1b\[[0-9;]*m//g' "$log/$b.txt" | tail -1
  else
    failed+=("$b (log: $log/$b.txt)")
  fi
done

for p in build/bin/$name.vst3; do
  [ -e "$p" ] || continue
  b=$(basename "$p")
  echo "==> pluginval $b"
  if pluginval validate --strictness-level 10 --skip-gui-tests --rtcheck enabled \
      "$p" > "$log/$b.txt" 2>&1; then
    tail -1 "$log/$b.txt"
  else
    failed+=("$b (log: $log/$b.txt)")
  fi
done

echo
if [ ${#failed[@]} -eq 0 ]; then
  echo "All plugins passed."
else
  echo "Failed:"
  printf '  - %s\n' "${failed[@]}"
  exit 1
fi
