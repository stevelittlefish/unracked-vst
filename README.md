# Mutabubble

Audio plugins by **Little Fish Audio**, based on Mutable Instruments Eurorack modules, built from
Émilie Gillet's open-source DSP code. One repo, many plugins.

Linux is first class. Windows and macOS later. No AAX: Pro Tools can
suck a dick.

## Status

Granular 2 runs the Beads DSP as VST3 and CLAP (all quality modes, MIDI-pitched oscillator), with host parameters but no panel yet. Works in Reaper on Linux. See [TODO.md](TODO.md) for the plan.

## Plugins

| Plugin | Module | Status |
|---|---|---|
| Granular 2 | Beads (granular texture synthesizer) | Planned, first plugin |
| Granular 1 | Clouds (granular texture processor) | Future |
| Resonator | Rings (resonator) | Future |
| Physical Synth | Elements (modal synthesis voice) | Future |

## Building

```sh
./build_and_run.sh
```

Requirements: CMake 3.16+, a C++17 compiler. DPF (copied into `third_party/dpf/`) also wants the X11 and OpenGL development headers once plugins have a UI.

The script symlinks the built plugins into `~/.vst3` and `~/.clap`.

## Credits

The DSP comes from [Mutable Instruments](https://github.com/pichenettes/eurorack)
by Émilie Gillet. Mutable Instruments is a trademark of its owner; this
project is not affiliated with or endorsed by it.
