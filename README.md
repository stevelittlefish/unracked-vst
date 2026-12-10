# Unracked

Audio plugins by **Little Fish Audio**, based on Mutable Instruments Eurorack modules, built from
Émilie Gillet's open-source DSP code. One repo, many plugins.

Website and downloads: <https://www.littlefishaudio.co.uk/unracked> (releases also on
[GitHub](https://github.com/stevelittlefish/unracked-vst/releases)).

Linux is first class. Windows and macOS are built and packaged by CI
(see [docs/releasing.md](docs/releasing.md)). No AAX: Pro Tools can
suck a dick.

## Plugins

| Plugin | Based on | What it is |
|---|---|---|
| Granular 2 | Beads | Granular texture synthesizer: granular, delay and oscillator modes; tempo sync |
| Granular 1 | Clouds | Granular texture processor: granular, stretch, looping delay and spectral modes; load and save the buffer |
| Macro 1 | Braids | Macro oscillator, instrument: all 47 shapes and every menu setting; 1–8 voices |
| Macro 2 | Plaits | Macro oscillator, instrument: all 24 models; 1–8 voices |
| Physical Synth | Elements | Modal synthesis voice, instrument with audio input: all three resonator models and the Ominous Voice; 1–8 voices |
| Resonator | Rings | Resonator, effect with MIDI: all six models, polyphony, the string synth; MIDI strum |
| Resonator Instrument | Rings | The same plugin listed as an instrument, for DAWs that only offer instruments on MIDI tracks |

All build as VST3 and CLAP for Linux, Windows and macOS, with panels laid
out like the hardware.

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
