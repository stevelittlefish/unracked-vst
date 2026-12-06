#!/usr/bin/env bash
#
# Build the macOS installer from a finished universal build. Runs on
# macOS with Xcode's command line tools:
#   packaging/macos/package.sh VERSION BUILD_DIR OUT_DIR
# -> OUT_DIR/Unracked-VERSION-macOS.pkg
#
# The plugins are ad-hoc signed (free, no Apple account: Apple Silicon
# won't load code with no signature at all). The .pkg itself is not
# signed or notarized, so users allow it once under System Settings >
# Privacy & Security > Open Anyway. Files the installer writes are not
# quarantined, so the plugins then load without further prompts.

set -euo pipefail
[ -n "${CI:-}" ] && set -x
version="$1"; build="$2"; out="$3"
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"

name="Unracked-$version-macOS"
stage="$(mktemp -d)"
trap 'rm -rf "$stage"' EXIT
mkdir -p "$stage/vst3" "$stage/clap" "$stage/pkgs" "$stage/resources" "$out"
out="$(cd "$out" && pwd)"

cp -R "$build"/bin/*.vst3 "$stage/vst3/"
cp -R "$build"/bin/*.clap "$stage/clap/"

# DPF names every bundle studio.kx.distrho.<plugin>, the same for a
# plugin's VST3 and CLAP. macOS caches bundles by identifier, so give
# each its own, and the real version.
for b in "$stage"/vst3/*.vst3 "$stage"/clap/*.clap; do
  plugin="$(basename "${b%.*}")"
  format="${b##*.}"
  plist="$b/Contents/Info.plist"
  /usr/libexec/PlistBuddy -c "Set :CFBundleIdentifier audio.littlefish.unracked.$plugin.$format" "$plist"
  /usr/libexec/PlistBuddy -c "Set :CFBundleVersion $version" "$plist"
  /usr/libexec/PlistBuddy -c "Add :CFBundleShortVersionString string $version" "$plist"
  strip -x "$b/Contents/MacOS/$plugin"
  codesign --force --sign - --timestamp=none "$b"
  lipo -info "$b/Contents/MacOS/$plugin"
done

# One component package per format, so the installer can offer each.
for format in vst3 clap; do
  case "$format" in
    vst3) location="/Library/Audio/Plug-Ins/VST3" ;;
    clap) location="/Library/Audio/Plug-Ins/CLAP" ;;
  esac
  # Bundles must install where we say, not be "relocated" to wherever
  # macOS last saw a bundle with the same identifier.
  pkgbuild --analyze --root "$stage/$format" "$stage/$format.plist"
  # (plutil -replace adds the key; newer pkgbuilds leave it out.)
  i=0
  while plutil -extract "$i" xml1 -o /dev/null "$stage/$format.plist" 2>/dev/null; do
    plutil -replace "$i.BundleIsRelocatable" -bool NO "$stage/$format.plist"
    i=$((i + 1))
  done
  pkgbuild --root "$stage/$format" --component-plist "$stage/$format.plist" \
    --identifier "audio.littlefish.unracked.$format" --version "$version" \
    --install-location "$location" "$stage/pkgs/unracked-$format.pkg"
done

cp "$root/LICENSE" "$stage/resources/LICENSE.txt"
sed "s/@VERSION@/$version/g" "$here/welcome.html" > "$stage/resources/welcome.html"
sed "s/@VERSION@/$version/g" "$here/distribution.xml" > "$stage/distribution.xml"

productbuild --distribution "$stage/distribution.xml" \
  --package-path "$stage/pkgs" --resources "$stage/resources" \
  "$out/$name.pkg"
echo "$out/$name.pkg"
