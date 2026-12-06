#!/usr/bin/env bash
#
# Build every plugin, run the unit tests and the validators. With
# --install, also symlink the plugins into ~/.vst3 and ~/.clap, so a
# rebuild is picked up by the next host scan.
#
#   ./build_all.sh                  release build
#   ./build_all.sh debug            debug build
#   ./build_all.sh --install        build and install (any order with debug)

set -euo pipefail
cd "$(dirname "$0")"

type=Release
install=0
for arg in "$@"; do
  case "$arg" in
    debug) type=Debug ;;
    --install) install=1 ;;
    *) echo "usage: $0 [debug] [--install]" >&2; exit 2 ;;
  esac
done

cmake -S . -B build -DCMAKE_BUILD_TYPE="$type" >/dev/null
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
tests/smoke.sh build

# Spec checks, when the validators are installed (a few seconds).
if command -v clap-validator >/dev/null && command -v pluginval >/dev/null; then
  echo
  ./validate.sh
fi

echo
if [ "$install" = 1 ]; then
  mkdir -p ~/.vst3 ~/.clap
  for p in build/bin/*.vst3; do
    [ -e "$p" ] && ln -sfn "$PWD/$p" ~/.vst3/
  done
  for p in build/bin/*.clap; do
    [ -e "$p" ] && ln -sfn "$PWD/$p" ~/.clap/
  done
  echo "Installed (symlinked) into ~/.vst3 and ~/.clap:"
else
  echo "Built (not installed; pass --install to symlink into ~/.vst3 and ~/.clap):"
fi
ls build/bin
