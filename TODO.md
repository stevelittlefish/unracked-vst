# TODO

## Setup

- [x] Choose plugin formats and framework (VST3 + CLAP, DPF)
- [x] Copy DPF into `third_party/dpf/`
- [x] Copy Beads and stmlib into `third_party/eurorack/`
- [x] CMake skeleton and `build_and_run.sh` (installs symlinks into ~/.vst3 and ~/.clap)
- [x] Granular 2 builds as VST3 and CLAP (stereo passthrough)
- [x] Granular 2 loads and works in Reaper on Linux (user, 2026-12-05)
- [x] Granular 2: Beads DSP running (all four quality modes, any host rate)
- [x] Granular 2: MIDI sets the oscillator pitch (last note wins, held after release)
- [x] Granular 2: Input Gain parameter (-24..+12 dB), with the source switch in a strip under the jacks
- [x] Granular 2: panel UI, first version (layout from the hardware drawing)
- [x] Granular 2 panel LEDs: input VU (green, lit from -40 dBFS, red on clip), quality LED dimmed by the overwrite reserve, locked Seed pulsing; read from the shared block, redrawn on idle
- [x] Granular 2 panel: drop the Grain/Osc switch from the title strip; put the mode and input attenuation in a control area by the input jacks (user, 2026-12-05)
- [x] Granular 2 panel: right-click menus (`src/mb_menu.h`): Pitch intervals, Input Gain steps, Quality, reset for other knobs

## Later (Granular 2)

- [ ] Granular 2: soft clipping per quality mode (hardware `gain_control`)?
- [x] Granular 2: every non-audio input jack is an automatable -5..+5 V parameter, dragged like a knob (0 V = unplugged); assignable CV and the Assign button/LEDs work (user, 2026-12-05)
- [ ] Granular 2: save the recording buffer in the plugin state? (hardware backs it up)
- [ ] Granular 2: Freeze keeps its state but not the buffer; decide how frozen audio survives save/reload
- [ ] Granular 2: some way to sequence Freeze (MIDI notes? a host-automatable gate?), to be designed
- [ ] Granular 2 panel: grain "scope" showing grains as they play (later)

## Future plugins

- [x] **Granular 1** (Clouds) v1: DSP at 32 kHz (all four modes, all four qualities), panel from the hardware drawing, LEDs and Blend button as the hardware, MIDI as trigger and V/oct
- [ ] Granular 1: full review and test (user): every mode and quality by ear in Reaper, panel and LEDs, Blend button presses, automation, MIDI trigger and V/oct, save/reload
- [ ] Granular 1: Load/Save button (the hardware's four sample-memory slots; tie in with saving the buffer in the plugin state)
- [ ] Granular 1: freeze gate, trigger and CV jacks as voltage parameters, as Granular 2
- [ ] Granular 1: Monsoon mode, after v1
- [ ] **Resonator** (Rings)
- [ ] **Physical Synth** (Elements)
- [ ] Optional helper modulation module (toggled on/off) to feed the CV inputs; idea: a "mini Tides", one channel per modulation input (low priority)
