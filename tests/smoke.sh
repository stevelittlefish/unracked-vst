#!/usr/bin/env bash
#
# Render a few seconds from every plugin with clap_render and fail if
# any comes out silent, over 0 dBFS or non-finite (NaN), including
# after a NaN in its input. Offline only: plays no sound.
# Runs on Linux, macOS and Windows (MSYS2 bash) alike; CI runs it.
#
#   tests/smoke.sh [BUILD_DIR]     default: build

set -uo pipefail
cd "$(dirname "$0")/.."

build="${1:-build}"
out="$build/smoke"
mkdir -p "$out"
failed=()

# name|clap_render arguments
cases=(
  "granular1|--input sine:220"
  "granular2|--input sine:220 Time=0.05"
  "macro1|--note 60"
  "macro2|--note 60"
  "physical|--note 60 --input silence"
  "physical|--input noise"
  "resonator|--input sine:220"
  "resonator|--note 60 --input silence"
  "resonator_instrument|--note 60 --input silence"
  "resonator_instrument|--input sine:220"
  # One NaN input sample must not break an effect (mb_safe.h).
  "granular1|--input sine:220 --nan 1.0"
  "granular2|--input sine:220 Time=0.05 --nan 1.0"
  "physical|--input noise --nan 1.0"
  "resonator|--input sine:220 --nan 1.0"
)

for c in "${cases[@]}"; do
  name="${c%%|*}"
  args="${c#*|}"
  plugin="$build/bin/$name.clap"
  if [ ! -e "$plugin" ]; then
    failed+=("$name: $plugin not built")
    continue
  fi
  # shellcheck disable=SC2086
  all=$("$build/clap_render" "$plugin" "$out/$name.wav" --seconds 3 $args 2>&1)
  line=$(printf '%s\n' "$all" | grep '^output:')
  peak=$(printf '%s\n' "$line" | sed -n 's/^output: peak \(-\{0,1\}[0-9.]*\) dBFS.*/\1/p')
  echo "$name: ${line:-no output}"
  if [ -z "$peak" ]; then
    failed+=("$name: render failed")
  elif printf '%s\n' "$all" | grep -q 'non-finite'; then
    failed+=("$name ($args): $(printf '%s\n' "$all" | grep 'non-finite')")
  elif awk -v p="$peak" 'BEGIN { exit !(p < -40) }'; then
    failed+=("$name: silent (peak $peak dBFS)")
  elif awk -v p="$peak" 'BEGIN { exit !(p > 0) }'; then
    failed+=("$name: over 0 dBFS (peak $peak dBFS)")
  fi
done

if [ ${#failed[@]} -ne 0 ]; then
  echo "Smoke test failed:"
  printf '  - %s\n' "${failed[@]}"
  exit 1
fi
echo "Smoke test passed."
