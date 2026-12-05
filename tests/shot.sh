#!/usr/bin/env bash
#
# Screenshot a plugin's panel on a private X server, never the user's
# desktop: no windows appear, no focus is taken, no sound is played.
#
#   tests/shot.sh PLUGIN OUT.png [Param=value ...]
#   e.g. tests/shot.sh granular2 /tmp/panel.png Freeze=1 Quality=0

set -euo pipefail
cd "$(dirname "$0")/.."

plugin="build/bin/$1.clap"
out="$2"
shift 2

display=:$((90 + RANDOM % 9))
Xvfb "$display" -screen 0 1200x1000x24 -nolisten tcp >/dev/null 2>&1 &
xvfb=$!
trap 'kill $xvfb 2>/dev/null || true' EXIT
sleep 0.5

DISPLAY=$display build/clap_gui_shot "$plugin" 3 "$@" &
host=$!
sleep ${SHOT_WAIT:-2}
DISPLAY=$display import -window root "$out"
wait $host || true

# Crop to the window (the only thing on the screen).
convert "$out" -trim +repage "$out"
echo "$out"
