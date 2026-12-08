# Unracked

Audio plugins by **Little Fish Audio**, based on Mutable Instruments Eurorack modules, built from
Émilie Gillet's open-source DSP code. One repo, many plugins.

Website and downloads: <https://www.littlefishaudio.co.uk/unracked> (releases also on
[GitHub](https://github.com/stevelittlefish/unracked-vst/releases)).

Linux is first class. Windows and macOS are built and packaged by CI
(see [docs/releasing.md](docs/releasing.md)). No AAX: Pro Tools can
suck a dick.

## Status

Granular 2 (Beads), Granular 1 (Clouds), Macro 1 (Braids), Macro 2 (Plaits), Physical Synth (Elements) and Resonator (Rings) build as VST3 and CLAP with their own panels. Granular 2 works in Reaper on Linux; Granular 1, the Macros, Physical Synth and Resonator are new and not yet tried in Reaper. See [TODO.md](TODO.md) for the plan.

## Plugins

| Plugin | Module | Status |
|---|---|---|
| Granular 2 | Beads (granular texture synthesizer) | Working: DSP, panel |
| Granular 1 | Clouds (granular texture processor) | v1: DSP, panel; Monsoon mode later |
| Macro 1 | Braids (macro oscillator), instrument | v1: all 47 shapes, every menu setting, panel, MIDI; polyphony (1–8 voices) to be refined |
| Macro 2 | Plaits (macro oscillator), instrument | v1: all 24 models, panel, MIDI; polyphony (1–8 voices) to be refined |
| Physical Synth | Elements (modal synthesis voice), instrument with audio input | v1: all three resonator models and the Ominous Voice, panel, MIDI, audio input; polyphony (1–8 voices) to be refined |
| Resonator | Rings (resonator), effect with MIDI | v1: all six models, polyphony, the string synth, panel, MIDI strum, audio in with an Auto mode |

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

## Licence

Copyright (C) 2026 Little Fish Audio.

Unracked is free software: you can redistribute it and/or modify it
under the terms of the GNU General Public License as published by the
Free Software Foundation, either version 3 of the License, or (at your
option) any later version. See [LICENSE](LICENSE).

Vendored code keeps its own licence: the Mutable Instruments DSP in
`third_party/eurorack/` is MIT, DPF in `third_party/dpf/` is ISC (see
[docs/upstream.md](docs/upstream.md)). Both are compatible with the GPL.

## Credits

The DSP comes from [Mutable Instruments](https://github.com/pichenettes/eurorack)
by Émilie Gillet. Mutable Instruments is a trademark of its owner; this
project is not affiliated with or endorsed by it.
