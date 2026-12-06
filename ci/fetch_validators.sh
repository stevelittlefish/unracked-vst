#!/usr/bin/env bash
#
# Download clap-validator and pluginval (pinned releases) into DEST and
# print DEST, for adding to PATH:
#   ci/fetch_validators.sh linux|macos|windows DEST

set -euo pipefail
os="$1"; dest="$2"
mkdir -p "$dest"
dest="$(cd "$dest" && pwd)"

clap_tag=0.4.1
clap_base="https://github.com/free-audio/clap-validator/releases/download/$clap_tag/clap-validator-0.4.1-127-g152b982"
pluginval_base="https://github.com/Tracktion/pluginval/releases/download/v1.0.4"

case "$os" in
  linux)   clap_url="$clap_base-ubuntu-22.04.zip";     pv_url="$pluginval_base/pluginval_Linux.zip" ;;
  macos)   clap_url="$clap_base-macos-universal.zip";  pv_url="$pluginval_base/pluginval_macOS.zip" ;;
  windows) clap_url="$clap_base-windows.zip";          pv_url="$pluginval_base/pluginval_Windows.zip" ;;
  *) echo "unknown OS: $os" >&2; exit 2 ;;
esac

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
curl -fsSL -o "$tmp/clap.zip" "$clap_url"
curl -fsSL -o "$tmp/pv.zip" "$pv_url"
unzip -q "$tmp/clap.zip" -d "$tmp/clap"
# Linux and macOS builds are a tarball inside the zip.
for t in "$tmp"/clap/*.tar.gz; do
  [ -e "$t" ] && tar -xzf "$t" -C "$tmp/clap"
done
unzip -q "$tmp/pv.zip" -d "$tmp/pv"

# Archives differ in layout per OS; find the executables by name.
pick() { find "$1" -type f \( -name "$2" -o -name "$2.exe" \) | head -1; }
cv="$(pick "$tmp/clap" clap-validator)"
if [ "$os" = macos ]; then
  # pluginval is an app bundle on macOS; keep it whole.
  app="$(find "$tmp/pv" -maxdepth 2 -name 'pluginval.app' -type d | head -1)"
  cp -R "$app" "$dest/"
  printf '#!/bin/sh\nexec "%s/pluginval.app/Contents/MacOS/pluginval" "$@"\n' "$dest" > "$dest/pluginval"
  chmod +x "$dest/pluginval"
else
  pv="$(pick "$tmp/pv" pluginval)"
  cp "$pv" "$dest/"
fi
cp "$cv" "$dest/"
chmod +x "$dest"/* 2>/dev/null || true
echo "$dest"
