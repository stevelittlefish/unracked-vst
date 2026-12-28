# Building for every OS, and releasing

GitHub Actions ([.github/workflows/build.yml](../.github/workflows/build.yml))
builds, tests and packages Unracked on Linux, Windows and macOS on every
push to `main`. The installers from each run are downloadable from the
run's page (Artifacts) for testing before a release.

## Making a release

First write `packaging/changes/X.Y.Z.md`: what changed for users, in a
few bullets, committed before the tag. The release puts it above the
install instructions. Then:

```sh
git tag v0.2.0
git push origin v0.2.0
```

The tag sets the version (CMake's `UNRACKED_VERSION`, which the plugins
report to hosts through `MB_VERSION_*`). When all three builds pass, the
`release` job publishes a GitHub Release with the files below, the install
instructions from [packaging/release_notes.md](../packaging/release_notes.md)
and notes generated from the commits. A tag with a suffix (`v0.2.0-beta1`)
makes a pre-release; the files still say 0.2.0.

Bump the default `UNRACKED_VERSION` in `CMakeLists.txt` after a release,
so local and untagged builds report the next version.

| File | Built on | Contents |
|---|---|---|
| `Unracked-X-Windows-x64-Setup.exe` | `windows-latest`, MSYS2 UCRT64 GCC | Inno Setup installer: VST3 and CLAP as components, all users or just me |
| `Unracked-X-Windows-x64.zip` | same | The plugins, to copy by hand |
| `Unracked-X-macOS.pkg` | `macos-latest` | Universal (arm64 + x86_64), macOS 10.13+; VST3 and CLAP as choices |
| `Unracked-X-macOS-AU-experimental.pkg` | `macos-latest`, its own job | Universal, macOS 10.13+; Audio Units for Logic (see below) |
| `Unracked-X-Linux-x86_64.tar.gz` | `ubuntu-22.04` | The plugins and `install.sh` (to `~/.vst3`, `~/.clap`) |

Each build job runs the unit tests, [tests/smoke.sh](../tests/smoke.sh)
(renders every plugin through `clap_render`; fails on silence or
clipping), clap-validator and pluginval (pinned versions fetched by
[ci/fetch_validators.sh](../ci/fetch_validators.sh)). Validator logs are
uploaded as `logs-*` artifacts.

CI can't check the panels. When the panel or windowing code has changed,
open a plugin in a DAW on Windows and macOS before the release (high-DPI
screens especially). Other releases don't need it.

## Per platform

### Linux

Built on the oldest supported Ubuntu runner, so glibc 2.35 is the floor.
libstdc++ and libgcc are linked statically: the plugins don't depend on
the user's GCC or clash with the host's. Runtime needs only X11, OpenGL
and libdbus, present on any desktop.

### Windows

Built with MinGW-w64 GCC, not MSVC: the Mutable code uses GCC extensions
(`__attribute__`, `-include`). Everything is linked with `-static`, so the
plugins need only system DLLs and the Universal C Runtime (part of
Windows 10 and 11).

To try a Windows build on Linux: install `mingw-w64-gcc`, then

```sh
cmake -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-x86_64.cmake
cmake --build build-win -j
WINEDEBUG=-all wine build-win/clap_render.exe build-win/bin/macro2.clap out.wav --note 60
```

**Signing.** Not signed. The plugins load in any DAW unsigned; only the
installer gets SmartScreen's "Windows protected your PC" (More info → Run
anyway). If that becomes a problem, SignPath Foundation signs open-source
projects for free from GitHub Actions; apply, then add their signing step
before the Inno Setup step.

### macOS

One universal build (`CMAKE_OSX_ARCHITECTURES="arm64;x86_64"`). The
package script ([packaging/macos/package.sh](../packaging/macos/package.sh)):

- gives each bundle its own identifier (`audio.littlefish.unracked.<plugin>.<format>`)
  and version; DPF's template gives a plugin's VST3 and CLAP the same one,
  and macOS caches bundles by identifier;
- **ad-hoc signs** each bundle (`codesign -s -`): free, no Apple account.
  Apple Silicon won't load code that has no signature at all;
- builds a `.pkg` with `pkgbuild`/`productbuild`, with bundle relocation
  turned off (otherwise Installer may put a bundle wherever it last saw
  one with the same identifier).

**No Apple signing or notarization** (user, 2026-12-06). Users allow the
`.pkg` once under System Settings → Privacy & Security → Open Anyway.
Files the installer writes are not quarantined, so the plugins then load
without prompts. A `.zip` would quarantine every plugin instead, which is
why macOS gets only the `.pkg`.

### Audio Units (experimental)

For Logic, which loads nothing else. Nobody here has Logic: `auval`, Apple's
validation tool, is the only check we can run. A user tried v1.0.4-beta2 in
Logic 11.2 on Apple Silicon (2026-12-28): everything loaded, looked and sounded
right. We assume they work until someone reports otherwise.

They are kept apart from everything else. The format is off by default and
built with `-DUNRACKED_FORMATS=au` (macOS only; other systems skip it) in a CI
job of its own, `macos-au`. The release waits for that job but goes ahead
without the AU installer if it fails, so look at the job after a push that
touches it, and after a tag. If a release comes out without the AU installer
(GitHub sometimes has no Mac free and cancels the job), use **Re-run failed
jobs** on the run's page: that builds it and adds it to the release.

- [ci/auval.sh](../ci/auval.sh) installs the AUs for the current user and runs
  `auval` on each, on the runner's own architecture (Apple Silicon).
- [packaging/macos/au/package.sh](../packaging/macos/au/package.sh) builds the
  installer, signed ad hoc as the normal one. Its package identifier
  (`audio.littlefish.unracked.au`) should stay the same if AU ever joins the
  normal installer.

**Types.** Logic decides by an AU's type where to offer it, and projects save
the type. DPF makes anything with audio and MIDI input a "MIDI-controlled
effect" (`aumf`), which Logic puts in the instrument slot, so
`DISTRHO_PLUGIN_AU_TYPE` in `DistrhoPluginInfo.h` overrides it: `aufx` (a
plain insert effect, no MIDI) for Granular 1, Granular 2 and Resonator, `aumu`
(instrument) for Physical Synth and Resonator Instrument. Macro 1 and 2 are
`aumu` anyway.

**Known gaps**, left until someone reports a problem: the panel can only be
resized if the host lets it, latency changes aren't announced, mono tracks
aren't offered a mono version, and the three effects get no MIDI. Our fixes to
DPF's AU code are in [upstream.md](upstream.md).
