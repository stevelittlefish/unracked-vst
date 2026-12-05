#!/usr/bin/env bash
#
# Build every plugin and install them for the current user as symlinks
# into ~/.vst3 and ~/.clap, so a rebuild is picked up by the next host scan.
#
#   ./build_and_run.sh          build and install
#   ./build_and_run.sh debug    debug build

set -euo pipefail
cd "$(dirname "$0")"

type=Release
[ "${1:-}" = debug ] && type=Debug

cmake -S . -B build -DCMAKE_BUILD_TYPE="$type" >/dev/null
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure

mkdir -p ~/.vst3 ~/.clap
for p in build/bin/*.vst3; do
  [ -e "$p" ] && ln -sfn "$PWD/$p" ~/.vst3/
done
for p in build/bin/*.clap; do
  [ -e "$p" ] && ln -sfn "$PWD/$p" ~/.clap/
done

# Spec checks, when the validators are installed (a few seconds).
if command -v clap-validator >/dev/null && command -v pluginval >/dev/null; then
  echo
  ./validate.sh
fi

echo
echo "Installed (symlinked) into ~/.vst3 and ~/.clap:"
ls build/bin
