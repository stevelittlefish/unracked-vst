# Unracked

Free, open-source VST3 and CLAP plugins by **Little Fish Audio**, based on
Mutable Instruments Eurorack modules, for Linux, Windows and macOS. They run
Émilie Gillet's own DSP code from the modules, behind panels laid out like the
hardware, and aim to be as close to the originals as possible.

**[Download the latest release](https://github.com/stevelittlefish/unracked-vst/releases/latest)**
· [How to install](#installing)
· [Website](https://www.littlefishaudio.co.uk/unracked)

<p align="center">
  <img src="docs/images/granular2.png" height="400" alt="Granular 2 panel">
  <img src="docs/images/granular1.png" height="400" alt="Granular 1 panel">
</p>
<p align="center">
  <img src="docs/images/macro1.png" height="400" alt="Macro 1 panel">
  <img src="docs/images/macro2.png" height="400" alt="Macro 2 panel">
  <img src="docs/images/resonator.png" height="400" alt="Resonator panel">
</p>
<p align="center">
  <img src="docs/images/physical.png" height="400" alt="Physical Synth panel">
</p>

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

The CV input jacks work as controls: drag one to set a voltage, or automate it
in your DAW. The cog on each panel sets how the plugin responds to MIDI.

No AAX: Pro Tools can suck a dick.

## Installing

Get the file for your system from the
[latest release](https://github.com/stevelittlefish/unracked-vst/releases/latest),
install it as below, then rescan plugins in your DAW.

### Windows

64-bit Windows 10 or 11.

1. Run `Unracked-…-Windows-x64-Setup.exe`.
2. The installer isn't signed, so Windows may say "Windows protected your PC".
   Click **More info**, then **Run anyway**.

To install by hand instead, unzip `Unracked-…-Windows-x64.zip` and copy the
contents of its `VST3` and `CLAP` folders into `C:\Program Files\Common Files\VST3`
and `C:\Program Files\Common Files\CLAP`.

### macOS

macOS 10.13 or later, Apple Silicon or Intel.

1. Open `Unracked-…-macOS.pkg`. It isn't notarized, so macOS refuses to open it
   the first time. Click **Done** (not **Move to Trash**).
2. Open **System Settings → Privacy & Security**, scroll down, and click
   **Open Anyway** beside the message about Unracked.
3. Open the `.pkg` again and follow the installer.

You only do this once per download; the installed plugins load without further
prompts. They go into `/Library/Audio/Plug-Ins/VST3` and
`/Library/Audio/Plug-Ins/CLAP`.

#### Logic (experimental)

Logic only loads Audio Units, which have an installer of their own:
`Unracked-…-macOS-AU-experimental.pkg`. Open it the same way as above; the
plugins go into `/Library/Audio/Plug-Ins/Components`. For any other DAW, use the
normal installer.

These are experimental. They pass Apple's validation tool, and a user reports
that all of them load and sound right in Logic 11.2 on Apple Silicon, but we
don't have Logic ourselves, and a later version may change them in ways that
stop Logic projects made with this one from loading them. Granular 1,
Granular 2 and Resonator are audio effects there and get no MIDI; to play
Resonator from notes, use Resonator Instrument. Please
[report](https://github.com/stevelittlefish/unracked-vst/issues) what works and
what doesn't.

### Linux

x86_64, glibc 2.35 or later (Ubuntu 22.04 or newer, for example).

```sh
tar xf Unracked-*-Linux-x86_64.tar.gz
cd Unracked-*-Linux-x86_64
./install.sh
```

This copies the plugins into `~/.vst3` and `~/.clap`. `./install.sh --uninstall`
removes them.

## Building from source

You need Git, CMake 3.16 or later and a C++17 compiler. The plugin framework and
the Mutable Instruments code are already in `third_party/`.

```sh
git clone https://github.com/stevelittlefish/unracked-vst.git
cd unracked-vst
```

The plugins end up in `build/bin`.

### Linux

On Debian or Ubuntu, install the compiler and the X11, OpenGL and D-Bus headers:

```sh
sudo apt install build-essential cmake libgl1-mesa-dev libx11-dev \
  libxcursor-dev libxext-dev libxrandr-dev libdbus-1-dev
```

Then:

```sh
./build_all.sh             # build, test, validate
./build_all.sh --install   # also install
```

`--install` symlinks the plugins into `~/.vst3` and `~/.clap`, so a host picks up
each rebuild on its next scan. Add `debug` for a debug build.

### Windows

Use GCC from [MSYS2](https://www.msys2.org/), not Visual Studio: the Mutable
Instruments code needs GCC extensions. In the **UCRT64** shell:

```sh
pacman -S git mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake \
  mingw-w64-ucrt-x86_64-ninja
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

### macOS

Install Apple's command line tools (`xcode-select --install`) and CMake, then:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

For a universal build, add `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` to the
first command.

### Checking plugins

`build_all.sh` also runs
[clap-validator](https://github.com/free-audio/clap-validator) and
[pluginval](https://github.com/Tracktion/pluginval) when both are on your `PATH`.
`tests/shot.sh` takes screenshots of the panels and needs `Xvfb` and ImageMagick.

CI builds, tests and packages every push on all three systems: see
[docs/releasing.md](docs/releasing.md). The rest of the documentation is in
[docs/](docs/README.md).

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
