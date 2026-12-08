# TODO

## v1: test and polish pass (do first)

Get every plugin ready for v1.0. For each one, in Reaper on Linux first:

- **Sound:** every model/mode by ear against the manual (and the hardware's
  demos); levels sensible, no clicks on parameter jumps, safety clip where needed
- **Controls:** every knob, button and jack does what its hint says; ranges,
  defaults, pot laws, right-click menus, double-click reset
- **Panel:** layout against the hardware, labels, LEDs, tuning marks, resizing,
  high-DPI
- **MIDI and automation:** notes, velocity, pitch bend, voices; automate every
  parameter; no zipper noise
- **Host:** save/reload, presets, latency, offline render, sample rates 44.1 to
  192 kHz, buffer sizes; CPU use
- **Docs:** resolve every "to check" and open question in the plugin's doc;
  README entry and screenshot

- [x] Granular 2 (Beads)
- [x] Granular 1 (Clouds)
- [x] Macro 1 (Braids)
- [x] Macro 2 (Plaits)
- [x] Physical Synth (Elements)
- [x] Resonator (Rings)
- [x] Then: freeze parameter order (only append after v1), tag v1.0.0

- [x] Macro 1: a crash seen once in pluginval, found with AddressSanitizer: the flute shape read past its filter table when the Octave setting took the pitch over the firmware's range (the hardware has the same over-read); the final pitch is now clamped. The same AddressSanitizer pass over every plugin found one more: Clouds' grain envelope read one past `lut_window` at its peak (patched, docs/upstream.md); the other four were clean

## Setup

- [x] Choose plugin formats and framework (VST3 + CLAP, DPF)
- [x] Copy DPF into `third_party/dpf/`
- [x] Copy Beads and stmlib into `third_party/eurorack/`
- [x] CMake skeleton and `build_all.sh` (`--install` symlinks into ~/.vst3 and ~/.clap)
- [x] Granular 2 builds as VST3 and CLAP (stereo passthrough)
- [x] Granular 2 loads and works in Reaper on Linux (user, 2026-12-05)
- [x] Granular 2: Beads DSP running (all four quality modes, any host rate)
- [x] Granular 2: MIDI sets the oscillator pitch (last note wins, held after release)
- [x] Granular 2: Input Gain parameter (-24..+12 dB), with the source switch in a strip under the jacks
- [x] Granular 2: panel UI, first version (layout from the hardware drawing)
- [x] Granular 2 panel LEDs: input VU (green, lit from -40 dBFS, red on clip), quality LED dimmed by the overwrite reserve, locked Seed pulsing; read from the shared block, redrawn on idle
- [x] Granular 2 panel: drop the Grain/Osc switch from the title strip; put the mode and input attenuation in a control area by the input jacks (user, 2026-12-05)
- [x] Granular 2 panel: right-click menus (`src/mb_menu.h`): Pitch intervals, Input Gain steps, Quality, reset for other knobs
- [x] Granular 2: Time Sync in the delay mode: the host tempo clocks the delay, Density snaps to note values and Time to ×1–×16, both menus show the resulting delay (user, 2026-12-08)
- [x] MIDI switches: one per input MIDI stands in for (pitch, trigger/gate/strum/seed, velocity), independent, a lit label by each jack, on every plugin; granulars off by default, the rest on (user, 2026-12-08)
- [x] Settings cog on every plugin, with MIDI modes (on, gate only, pitch only, off) that set the switches (user, 2026-12-08)

## Later (Granular 2)

- [x] Granular 2: input clipping per quality mode, as the hardware's `gain_control` (dirty tape soft, clean tape dynamic, others hard)
- [x] Granular 2: every non-audio input jack is an automatable -5..+5 V parameter, dragged like a knob (0 V = unplugged); assignable CV and the Assign button/LEDs work (user, 2026-12-05)
- [x] Granular 2: some way to sequence Freeze: the Freeze Gate jack parameter
- [ ] Granular 2 panel: grain "scope" showing grains as they play (later)

## Macro 1 (Braids)

- [x] **Macro 1** (Braids) v1: all 47 shapes at 96 kHz, every menu setting as a parameter, display and encoder working as the hardware's menu, panel from the hardware drawing, MIDI (trigger, gate, voices 1–8), Volume
- [x] Macro 1: review and test (user): every shape by ear in Reaper, the display and encoder, MIDI Gate, save/reload; answer the open questions in docs/macro1.md
- [x] Macro 1: check the Timbre/Color hints against the manual, and the CV scaling (FM 6 st/V from the firmware; Timbre/Color now 0.2 per volt, from the manual)
- [ ] Macro 1 polyphony: gain staging, as Macro 2

## Macro 2 (Plaits)

- [x] **Macro 2** (Plaits) v1: all 24 models at the hardware's rate, MIDI as V/oct, trigger and level, panel from the hardware drawing, LEDs as the hardware, hidden settings as parameters, Voices (1–8, default 1), Out/Aux mix
- [x] Macro 2: review and test (user): every model by ear in Reaper, panel, MIDI, automation, save/reload
- [x] Macro 2: check the Harmonics/Timbre/Morph hints against the manual (and the engine code for firmware 1.2's bank)
- [x] Macro 2: confirm the Level and Trigger input scaling (Level 0.12/V, about 0 to 8.3 V, from the calibration defaults; Trigger keeps the 1 V gate rule; see docs/macro2.md)
- [ ] Macro 2 polyphony: gain staging (four voices already reach the safety clip), stealing with a fade, sustain pedal, per-voice random seeds
- [ ] Macro 2: a small settings panel for polyphony (voices, stealing, gain, maybe per-voice spread), instead of more strip boxes
- [ ] Macro 2: load user wavetables and six-op patch banks (the hardware's data transfer)

## Physical Synth (Elements)

- [x] **Physical Synth** (Elements) v1: DSP at 32 kHz, all three resonator models and the Ominous Voice, panel from the hardware drawing, LEDs, MIDI (gate, velocity as Strength, voices 1–8), audio input to Strike and/or Blow, every CV jack as a voltage
- [x] Physical Synth: review and test (user): by ear in Reaper, the panel, audio input as a resonator effect, MIDI, save/reload; the points marked "to check" in docs/physical.md
- [x] Physical Synth: confirm the CV scaling (now 0.0606 of the range per volt, from the offset calibration and the schematic's 100k/20k stage; was 0.1424)
- [x] Physical Synth: an envelope window while Contour is dragged (the module's own envelope, gate held 1 s)
- [ ] Physical Synth: Strength scaling (0.1 per volt) by ear
- [ ] Physical Synth polyphony: gain staging, stealing with a fade, sustain; maybe feed the audio input to every voice (a chord of resonators) as an option

## Resonator (Rings)

- [x] **Resonator** (Rings) v1: DSP at 48 kHz, all six models, polyphony 1–4, the string synth easter egg, panel from the hardware drawing with its LEDs, MIDI as V/oct and strum, the IN jack with an Auto mode, every CV jack as a voltage
- [x] Resonator: review and test (user): by ear in Reaper as an effect and as an instrument, the Auto input, MIDI chords, save/reload; the points marked "to check" in docs/resonator.md
- [x] Resonator: confirm the CV scaling (now 0.0606 of the range per volt, from the offset calibration and the schematic; was 0.1424)
- [ ] Resonator: what the hardware's ODD jack carries alone

## Releases

- [x] CI builds, tests and packages Linux, Windows and macOS; a `v*` tag publishes a GitHub Release (docs/releasing.md)
- [x] First CI runs: Windows and macOS build, test, validate and package (fixed Granular 2's 12-bit crash and DPF's state parsing on the way)
- [ ] Test the v0.1.0-beta1 pre-release (user): install from the Releases page on Windows, macOS and Linux; panels, high-DPI, resizing, sound; then tag v0.1.0
- [ ] Report DPF's state-parsing bug upstream (docs/upstream.md)
- [ ] Update the README for the public repo: what Unracked is, the plugin list with screenshots, a Download link to the Releases page, install instructions for each OS (with screenshots of macOS "Open Anyway" and Windows "Run anyway"), and building from source on each OS
- [ ] Apply to SignPath Foundation for free Windows signing (optional)

## Future plugins

- [x] **Granular 1** (Clouds) v1: DSP at 32 kHz (all four modes, all four qualities), panel from the hardware drawing, LEDs and Blend button as the hardware, MIDI as trigger and V/oct
- [x] Granular 1: full review and test (user): every mode and quality by ear in Reaper, panel and LEDs, Blend button presses, automation, MIDI trigger and V/oct, save/reload
- [x] Granular 1: Load and Save buttons (audio file in, WAV out, one buffer, saved in the project while frozen)
- [x] Granular 1: test Load and Save in Reaper (file dialogs, freeze after load, project reopen, quality changes)
- [x] Granular 1: Load reads FLAC, MP3 and Ogg Vorbis too (dr_libs, stb_vorbis)
- [x] Granular 1: freeze gate, trigger and CV jacks as voltage parameters, as Granular 2 (scaling from cv_scaler.cc; freeze gate held high freezes, as Granular 2)
- [x] Granular 1: a small CV jack per Blend setting (dry/wet, spread, feedback, reverb), under the outputs
- [ ] Granular 1: Monsoon mode, after v1
- [ ] Optional helper modulation module (toggled on/off) to feed the CV inputs; idea: a "mini Tides", one channel per modulation input (low priority)
