#!/usr/bin/env bash
#
# Build the experimental Audio Unit installer, apart from the normal one
# (../package.sh), from a finished universal build made with
# -DUNRACKED_FORMATS=au. Runs on macOS with Xcode's command line tools:
#   packaging/macos/au/package.sh VERSION BUILD_DIR OUT_DIR
# -> OUT_DIR/Unracked-VERSION-macOS-AU-experimental.pkg
#
# Signing is as in ../package.sh: ad-hoc, not notarized.

set -euo pipefail
[ -n "${CI:-}" ] && set -x
version="$1"; build="$2"; out="$3"
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../../.." && pwd)"

name="Unracked-$version-macOS-AU-experimental"
stage="$(mktemp -d)"
trap 'rm -rf "$stage"' EXIT
mkdir -p "$stage/au" "$stage/pkgs" "$stage/resources" "$out"
out="$(cd "$out" && pwd)"

cp -R "$build"/bin/*.component "$stage/au/"

# DPF writes each Info.plist, with the plugin's CLAP ID as the bundle's
# identifier. Name them as the other formats' bundles are named.
for b in "$stage"/au/*.component; do
  plugin="$(basename "$b" .component)"
  plist="$b/Contents/Info.plist"
  /usr/libexec/PlistBuddy -c "Set :CFBundleIdentifier audio.littlefish.unracked.$plugin.au" "$plist"
  /usr/libexec/PlistBuddy -c "Set :CFBundleVersion $version" "$plist"
  /usr/libexec/PlistBuddy -c "Set :CFBundleShortVersionString $version" "$plist"
  strip -x "$b/Contents/MacOS/$plugin"
  codesign --force --sign - --timestamp=none "$b"
  lipo -info "$b/Contents/MacOS/$plugin"
done

# Not relocatable: install where we say (see ../package.sh).
pkgbuild --analyze --root "$stage/au" "$stage/au.plist"
i=0
while plutil -extract "$i" xml1 -o /dev/null "$stage/au.plist" 2>/dev/null; do
  plutil -replace "$i.BundleIsRelocatable" -bool NO "$stage/au.plist"
  i=$((i + 1))
done
# If AU ever joins the normal installer, keep this identifier: that then
# installs cleanly over this one.
pkgbuild --root "$stage/au" --component-plist "$stage/au.plist" \
  --identifier "audio.littlefish.unracked.au" --version "$version" \
  --install-location "/Library/Audio/Plug-Ins/Components" "$stage/pkgs/unracked-au.pkg"

cp "$root/LICENSE" "$stage/resources/LICENSE.txt"
sed "s/@VERSION@/$version/g" "$here/welcome.html" > "$stage/resources/welcome.html"
sed "s/@VERSION@/$version/g" "$here/distribution.xml" > "$stage/distribution.xml"

productbuild --distribution "$stage/distribution.xml" \
  --package-path "$stage/pkgs" --resources "$stage/resources" \
  "$out/$name.pkg"
echo "$out/$name.pkg"
