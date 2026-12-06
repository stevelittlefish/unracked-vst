#!/usr/bin/env bash
#
# Build the Linux release tarball from a finished build:
#   packaging/linux/package.sh VERSION BUILD_DIR OUT_DIR
# -> OUT_DIR/Unracked-VERSION-Linux-x86_64.tar.gz

set -euo pipefail
[ -n "${CI:-}" ] && set -x
version="$1"; build="$2"; out="$3"
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"

name="Unracked-$version-Linux-x86_64"
stage="$(mktemp -d)"
trap 'rm -rf "$stage"' EXIT
dir="$stage/$name"
mkdir -p "$dir/VST3" "$dir/CLAP" "$out"

cp -R "$build"/bin/*.vst3 "$dir/VST3/"
cp "$build"/bin/*.clap "$dir/CLAP/"
strip --strip-unneeded "$dir"/CLAP/*.clap "$dir"/VST3/*.vst3/Contents/*/*.so
cp "$here/install.sh" "$here/README.txt" "$dir/"
cp "$root/LICENSE" "$dir/LICENSE.txt"
chmod +x "$dir/install.sh"

tar -C "$stage" -czf "$out/$name.tar.gz" "$name"
echo "$out/$name.tar.gz"
