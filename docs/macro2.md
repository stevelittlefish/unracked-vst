# Macro 2 (Plaits)

Macro 2 is Mutable Instruments Plaits (firmware 1.2, all 24 models) as an
instrument plugin. The DSP is upstream's `plaits/dsp` used unchanged;
`plugins/macro2/macro2.cpp` does what the hardware's `ui.cc` and
`plaits.cc` do around it.

## Running the DSP

- Plaits renders 12 frames at a time at **47872.34 Hz**, the hardware's
  real sample rate (`kCorrectedSampleRate` in `dsp/dsp.h`). Its
  frequency tables are computed for that rate, so running it at 48 kHz
  would play about 4.6 cents sharp. The output is resampled to the
  host's rate by `mb_resample`. The latency (one block plus the
  converter, about 40 frames at 48 kHz) is reported to the host.
- Knobs and CVs are read once per block, as the firmware polls them.
  Pots go through `PotController`'s one-pole filters (coefficients from
  `ui.cc`). The V/oct input goes through its 0.7 one-pole.
- Plaits writes its output negated (the hardware's DAC stage inverts it
  back); the plugin negates it again.
- The plugin clips its output to ±1 after resampling, as a safety:
  several voices can sum past full scale, and the converter overshoots
  slightly on full-scale spikes (particle noise).

## Hidden settings

The hardware's button-and-knob settings are plain parameters, edited in
the strip under the jacks. While one is dragged, the LEDs show it as the
hardware does while its button is held:

| Parameter | Hardware |
|---|---|
| Decay | left button + Morph |
| LPG Colour | left button + Timbre |
| Step All Models | both buttons: buttons step through all 24 instead of picking a bank |

The defaults are those of a new module: model 8 (the first green one),
full range, decay 50%, colour 0.

The hardware's Range (right button + Frequency) and Fine Tune (right
button + Harmonics) are dropped: in a DAW the MIDI note sets the pitch,
so the plugin always uses the full range (Frequency ±4 octaves around
the note). The two parameters stay, hidden and ignored, so the
parameter order holds.

## Inputs as voltages

Every input jack is a -5..+5 V parameter; 0 V exactly is unplugged.
Units per volt come from the calibration defaults in `settings.cc`,
assuming the ADC reads ±5 V as ±1 (inverted, as the V/oct calibration
shows):

| Jack | Per volt | Notes |
|---|---|---|
| Model | 0.206 of the model range | about 4.9 V sweeps all 24 |
| Timbre, Morph | 0.32 | |
| Harmonics | 0.2 | |
| FM | 12 semitones | |
| V/Oct | 12 semitones | plus the MIDI note; its right-click presets are octave offsets |
| Level | 0.12 | checked (2026-12-06): the calibration default (`0.49 - 0.6x`) puts 0 V at an ADC reading of 0.82 and full level 1.67 lower, which at the V/Oct input's 0.2 per volt is about 8.3 V: the module's 0 to 8 V Level range. The manual gives no figure |
| Trigger | 0.3 | high above 1 V, low below 0.33 V (the project's 1 V gate rule). The same calibration analysis puts the hardware's own threshold near 3.3 V rising and 1.6 V falling; we keep 1 V so MIDI-style gates and DAW automation trigger reliably |

Patched state matters as on the hardware: Trigger or Level patched
engages the low-pass gate; with Trigger patched, unpatched FM, Timbre
and Morph jacks bring in the internal decay envelope (through their
attenuverters).

## MIDI and voices

- Each MIDI switch is a lit label under its jack. With **MIDI Pitch**
  on (default), a note and pitch bend set V/oct (C4 = 0 V); off, V/Oct
  is only its jack. With **MIDI Trigger** on (default), a note
  fires the trigger. With **MIDI Level** on (default), velocity is the
  Level input while the note is held, so the low-pass gate follows the
  note and the accent follows the velocity. With MIDI Level off, the
  gate pings on each trigger (Decay sets its length), as with only
  Trigger patched.
- With Trigger and Level off, MIDI only sets the pitch and the plugin
  drones like the unpatched module. All three off, MIDI is ignored.
- Notes land on the next Plaits block (0.25 ms). Pitch bend is
  ±2 semitones.
- **Voices** (default 1, the module): last-note priority. A new note
  over a held one retriggers; releasing it returns to the held note
  without retriggering.
- More voices: each is a whole Plaits voice with its own trigger, level,
  pitch and model CV sampling; the knobs are shared. A note takes the
  voice already on that key, else the longest-released one, else the
  oldest playing one. Gain staging, stealing and sustain are still to
  do (TODO.md).

## Output section

The OUT and AUX jacks are replaced by two knobs, and the strip has a
slider:

- **Mix** (knob): crossfades from OUT to AUX.
- **Volume** (knob): an attenuator, gain = value squared (half is
  -12 dB), ramped per block. Full is the module's own level.
- **Stereo** (strip slider): fades from the Mix on both channels (mono)
  to left OUT, right AUX, as patching both jacks to a stereo input. At
  full the Mix knob does nothing; its hint says so.

Defaults (OUT only, mono, 0 dB) sound as the module's OUT jack. The
parameters keep their symbols (`out_aux`, `spread`, `output_level`).

## Panel

Hole positions are from `plaits/hardware_design/panel/plaits_v50.ai`
(red circles in the drawing, extracted from its vector data). The icons
beside the LEDs are our own, not the module's: each shows what its
model is (a waveform, a diagram or an object). They are designed in
[mockups/macro2_icons.html](mockups/macro2_icons.html), which shows them
on the panel and explains each one; `plugins/macro2/make_icons.js` turns
the page's paths into `plugins/macro2/macro2_icons.h` for NanoVG. To
change an icon, edit the page, run `node plugins/macro2/make_icons.js`
and commit both.
LEDs: the model playing (after the Model CV) is solid, the one selected
pulses (512 ms triangle), in the bank's colour (yellow, green, red).
Clicking a glyph picks its model; clicking an LED picks that row in the
current bank; a right click on the buttons or LEDs lists every model.
A third, smaller button (not on the hardware), above and between the
two with a yellow mark under it, does for the yellow bank what the
others do for theirs: the first click picks the bank, the next ones step
through it. The hardware reaches those models only with both buttons
held (Step All Models), which a mouse can't press; the third button
ignores that setting.

Hints checked against the manual (2026-12-06) for the original 16
models; the 8 added in firmware 1.2 (not in the manual) against the
engines' code (`dsp/engine2/`).
