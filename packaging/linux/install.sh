#!/bin/sh
#
# Install the Unracked plugins for the current user:
#   VST3 into ~/.vst3, CLAP into ~/.clap (where Reaper, Bitwig and other
#   Linux hosts look). Existing copies are replaced.
#
#   ./install.sh               install
#   ./install.sh --uninstall   remove them again
#
# VST3_DIR and CLAP_DIR override the destinations.

set -eu
cd "$(dirname "$0")"

vst3_dir="${VST3_DIR:-$HOME/.vst3}"
clap_dir="${CLAP_DIR:-$HOME/.clap}"

case "${1:-}" in
  "")
    mkdir -p "$vst3_dir" "$clap_dir"
    for p in VST3/*.vst3; do
      rm -rf "$vst3_dir/${p#VST3/}"
      cp -R "$p" "$vst3_dir/"
      echo "installed $vst3_dir/${p#VST3/}"
    done
    for p in CLAP/*.clap; do
      rm -f "$clap_dir/${p#CLAP/}"
      cp "$p" "$clap_dir/"
      echo "installed $clap_dir/${p#CLAP/}"
    done
    echo "Done. Rescan plugins in your DAW."
    ;;
  --uninstall)
    for p in VST3/*.vst3; do
      rm -rf "$vst3_dir/${p#VST3/}" && echo "removed $vst3_dir/${p#VST3/}"
    done
    for p in CLAP/*.clap; do
      rm -f "$clap_dir/${p#CLAP/}" && echo "removed $clap_dir/${p#CLAP/}"
    done
    ;;
  *)
    echo "usage: $0 [--uninstall]" >&2
    exit 2
    ;;
esac
