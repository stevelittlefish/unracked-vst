#!/usr/bin/env bash
#
# Check every built Audio Unit with Apple's auval, as Logic does before it
# offers a plugin. macOS only. auval finds AUs only where macOS looks for
# them, so this copies them into ~/Library/Audio/Plug-Ins/Components.
#
#   ci/auval.sh [BUILD_DIR]     default: build

set -uo pipefail
cd "$(dirname "$0")/.."

build="${1:-build}"
log="$build/validate"
dest="$HOME/Library/Audio/Plug-Ins/Components"
mkdir -p "$log" "$dest"
failed=()

field() { /usr/libexec/PlistBuddy -c "Print :AudioComponents:0:$2" "$1/Contents/Info.plist"; }

count=0
for p in "$build"/bin/*.component; do
  [ -e "$p" ] || continue
  b="$(basename "$p")"
  rm -rf "${dest:?}/$b"
  cp -R "$p" "$dest/"
  codesign --force --sign - --timestamp=none "$dest/$b" || exit 1
  count=$((count + 1))
done
if [ "$count" = 0 ]; then
  echo "no Audio Units in $build/bin" >&2
  exit 1
fi

# macOS keeps a list of the AUs it knows; make it look again.
killall -9 AudioComponentRegistrar 2>/dev/null
for _ in $(seq 30); do
  [ "$(auval -a 2>/dev/null | grep -c ' LFsh ')" -ge "$count" ] && break
  sleep 2
done
auval -a 2>/dev/null | grep ' LFsh '

for p in "$build"/bin/*.component; do
  b="$(basename "$p")"
  type="$(field "$p" type)"; sub="$(field "$p" subtype)"; maker="$(field "$p" manufacturer)"
  echo "==> auval $b ($type $sub $maker)"
  if auval -v "$type" "$sub" "$maker" > "$log/$b.txt" 2>&1; then
    grep 'AU VALIDATION' "$log/$b.txt"
  else
    failed+=("$b")
    grep 'AU VALIDATION' "$log/$b.txt"
  fi
  grep -i 'warning' "$log/$b.txt" | sort | uniq -c
done

echo
if [ ${#failed[@]} -eq 0 ]; then
  echo "All $count Audio Units passed."
else
  # CI shows the last 40 lines without logging in (ci/run.sh), so finish
  # with what matters: every distinct error, then where the first plugin's
  # errors are.
  echo "Failed: ${failed[*]}"
  first="$log/${failed[0]}.txt"
  grep -n -B8 'ERROR\|FATAL\|\* \* FAIL' "$first" | grep -v '^[0-9]*-[ -]*$' | cut -c1-160 | head -24
  echo "--- all errors, with the number of plugins"
  for b in "${failed[@]}"; do
    grep -h 'ERROR\|FATAL' "$log/$b.txt" | sort -u
  done | sort | uniq -c | sort -rn | cut -c1-160 | head -12
  exit 1
fi
