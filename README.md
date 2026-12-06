# Mutabubble

Audio plugins by **Little Fish Audio**, based on Mutable Instruments Eurorack modules, built from
Émilie Gillet's open-source DSP code. One repo, many plugins.

Linux is first class. Windows and macOS later. No AAX: Pro Tools can
suck a dick.

## Status

Granular 2 (Beads), Granular 1 (Clouds), Macro 1 (Braids) and Macro 2 (Plaits) build as VST3 and CLAP with their own panels. Granular 2 works in Reaper on Linux; Granular 1 and the Macros are new and not yet tried in Reaper. See [TODO.md](TODO.md) for the plan.

## Plugins

| Plugin | Module | Status |
|---|---|---|
| Granular 2 | Beads (granular texture synthesizer) | Working: DSP, panel |
| Granular 1 | Clouds (granular texture processor) | v1: DSP, panel; Monsoon mode later |
| Macro 1 | Braids (macro oscillator), instrument | v1: all 47 shapes, every menu setting, panel, MIDI; polyphony (1–8 voices) to be refined |
| Macro 2 | Plaits (macro oscillator), instrument | v1: all 24 models, panel, MIDI; polyphony (1–8 voices) to be refined |
| Resonator | Rings (resonator) | Future |
| Physical Synth | Elements (modal synthesis voice) | Future |

## Building

```sh
./build_all.sh             # build, test, validate
./build_all.sh --install   # also install
```

Requirements: CMake 3.16+, a C++17 compiler. DPF (copied into `third_party/dpf/`) also wants the X11 and OpenGL development headers once plugins have a UI.

With `--install` the script symlinks the built plugins into `~/.vst3` and
`~/.clap`, so a host picks up each rebuild on its next scan. Add `debug`
for a debug build.

### On a new machine

1. Clone, then `./build_all.sh --install`. Everything the build needs is in the
   repo (DPF and the Mutable code are copied into `third_party/`).
2. Optional, for checking plugins (the script uses them when found):
   [clap-validator](https://github.com/free-audio/clap-validator) and
   [pluginval](https://github.com/Tracktion/pluginval) in `~/.local/bin`;
   `Xvfb` for `tests/shot.sh` panel screenshots.
3. Optional: `references/pull.sh` clones the reference projects
   (gitignored; the build never reads them).

## Credits

The DSP comes from [Mutable Instruments](https://github.com/pichenettes/eurorack)
by Émilie Gillet. Mutable Instruments is a trademark of its owner; this
project is not affiliated with or endorsed by it.
