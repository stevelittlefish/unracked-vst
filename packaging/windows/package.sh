#!/usr/bin/env bash
#
# Build the Windows release files from a finished build. Runs in MSYS2
# bash on Windows (CI) and needs Inno Setup 6's ISCC.exe (or ISCC set to
# its path):
#   packaging/windows/package.sh VERSION BUILD_DIR OUT_DIR
# -> OUT_DIR/Unracked-VERSION-Windows-x64-Setup.exe
#    OUT_DIR/Unracked-VERSION-Windows-x64.zip

set -euo pipefail
[ -n "${CI:-}" ] && set -x
version="$1"; build="$2"; out="$3"
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"
iscc="${ISCC:-/c/Program Files (x86)/Inno Setup 6/ISCC.exe}"

name="Unracked-$version-Windows-x64"
stage="$(mktemp -d)"
trap 'rm -rf "$stage"' EXIT
dir="$stage/$name"
mkdir -p "$dir/VST3" "$dir/CLAP" "$out"
out="$(cd "$out" && pwd)"

cp -R "$build"/bin/*.vst3 "$dir/VST3/"
cp "$build"/bin/*.clap "$dir/CLAP/"
strip --strip-unneeded "$dir"/CLAP/*.clap "$dir"/VST3/*.vst3/Contents/*/*.vst3
cp "$here/README.txt" "$dir/"
sed 's/$/\r/' "$root/LICENSE" > "$dir/LICENSE.txt"

(cd "$stage" && zip -qr "$out/$name.zip" "$name")
echo "$out/$name.zip"

# MSYS2 would rewrite ISCC's /switches as paths; pass them through as is.
MSYS2_ARG_CONV_EXCL='*' "$iscc" /Q "/DVersion=$version" "/DStageDir=$(cygpath -w "$dir")" \
  "/DOutputDir=$(cygpath -w "$out")" "$(cygpath -w "$here/unracked.iss")"
echo "$out/$name-Setup.exe"
