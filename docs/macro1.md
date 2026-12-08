# Macro 1 (Braids)

Macro 1 is Mutable Instruments Braids (firmware 1.9, all 47 shapes) as
an instrument plugin. The DSP is upstream's oscillators, envelope,
quantizer, drift and signature code, used unchanged;
`plugins/macro1/macro1.cpp` does what the hardware's `braids.cc` does
around them, step by step.

Built on 2026-12-05 while the user was away. The choices marked
**(question)** below are the agent's guesses and are waiting for review.

## Running the DSP

- Braids renders 24 frames at a time at 96 kHz, as the hardware. The
  output is resampled to the host's rate by `mb_resample`; the latency
  (one block plus the converter, about 38 frames at 48 kHz) is reported.
- Each block follows `RenderBlock`: envelope, shape (with Meta), timbre
  and color (with the envelope), pitch (quantizer, FM, auto-trigger,
  drift, envelope FM, Flatten, Octave), trigger, render, then sample
  rate and bit reduction, the VCA, and the signature waveshaper.
- The firmware negates its samples for the DAC, whose stage inverts
  back; the plugin uses them as they are.
- The output is clipped to ±1 after resampling, as a safety. Many
  shapes run at full scale, as the module does.
- The signature waveshaper is seeded on the hardware by the chip's
  serial number; here each voice has its own fixed seed, so a project
  sounds the same every time.
- Not carried over: the Range setting (below), the display brightness,
  calibration, the CV tester, the marquee and its easter egg.

## The analog sums

On the module the knobs and jacks are summed in analog before the ADC.
The plugin sums them in the same places:

| ADC channel | What is summed | Plugin scaling |
|---|---|---|
| Pitch | MIDI note, V/Oct jack, pitch bend, Coarse, Fine | 1 V/oct; Coarse ±4 octaves, Fine ±1 semitone **(question)** |
| FM | FM jack × FM attenuverter | 6 semitones per volt (from `adc_to_fm`, with the 10 V span the default V/Oct calibration gives; the manual gives no figure) |
| Timbre | Timbre knob + Timbre jack × Modulation attenuverter | 0.2 of the range per volt: the manual says 0 V is the knob's minimum and +5 V its maximum |
| Color | Color knob + Color jack | 0.2 of the range per volt (as Timbre) |

With **Meta** on, the FM channel moves the shape instead of the pitch:
9.6 shapes per volt, from the set shape, up to QPSK.

The quantizer works on the whole pitch channel, so it quantizes the
MIDI note plus Coarse and Fine, as the module quantizes the knobs and
V/Oct together. FM is added after it.

## Settings

Every editable setting in the hardware's menu is a parameter, with the
hardware's defaults: Shape, Meta, Bits, Rate, Trigger source, Trigger
delay, envelope attack, decay and amounts (FM, Timbre, Color, VCA),
Octave, Quantizer scale and root, Flatten, Drift, Signature.

**Range is dropped** **(question)**: as with Macro 2's Range, the MIDI
note sets the pitch, so the plugin always works as EXT. (FREE and XTND
change the knobs' range; 440 pins the pitch to A4.)

The trigger delay is counted in blocks (250 µs), as the firmware checks
the trigger once per block.

## MIDI and voices

- With **MIDI Pitch** on (default; the lit label under V/OCT), a note
  and pitch bend set the pitch (C4 = 0 V, added to the V/Oct jack); off,
  V/Oct is only its jack, as with no note. With **MIDI Trigger** on
  (default; under TRIG), a note fires the trigger: Strike, the envelope, and (when the envelope is not in use) a hard sync, as the
  module's TRIG input.
- **Env to VCA is on by default** (the module ships with it off): each
  note plays the AD envelope, so a note sounds like a note. Turn it off
  and the plugin drones, as the module does. The envelope has no
  sustain: Decay sets the note's length, whatever the note's length.
  Decay defaults to 8 (the module's is 5, very short) (user, 2026-12-05).
- **MIDI Gate** (plugin-only, off by default): a held note opens a VCA
  at its velocity (2 ms ramps). With Env VCA off it gives held notes
  that stop at note off; with both on, note off cuts the decay short.
- **Voices** (1–8, default 1) as Macro 2: last-note priority with one
  voice; more voices each get a whole Braids voice (oscillator,
  envelope, quantizer, drift, signature). The knobs and settings are
  shared. Gain staging is still to do.
- The Trigger jack (high above 1 V) strikes every sounding voice.

## Output

Braids has one output: both channels get it. A **Volume** knob sits
where the OUT jack is, as Macro 2's (gain = value squared, 0 dB at
full). The MIDI GATE switch is under it.

## Panel

Hole positions are from `braids/hardware_design/panel/braids.ai` (red
circles in the drawing, extracted from its vector data). The panel is
our own drawing; the module's paisley artwork is left out.

- The **display** shows four characters, as the module's. Shapes whose
  hardware names use waveform glyphs are spelt in ASCII (MRPH, S/SQ,
  SUBQ, SAW3...). With Meta on it shows the shape playing.
- The **encoder** works as the hardware's: drag or scroll to turn, click
  to switch between editing and the menu. A right click lists every
  setting with its value and jumps to the one picked.
- **Buttons under the display** (not on the hardware): Left and Right
  turn the encoder, Enter clicks it, and Back goes up a level (a setting
  opened from the menu returns to the menu; the menu returns to the
  shape, where the module starts). The Left and Right arrow keys, Enter
  and Escape do the same when the panel has keyboard focus; Escape also
  closes an open list.
- A click on the display lists what it shows: the values of the setting
  being edited (in pages of 24 for the shapes and scales), or, in the
  menu, the settings.
- The strip under the jacks holds Voices and the envelope's most-used
  settings: Attack, Decay and Env VCA. The rest are in the menu.

## Open questions for the user

1. Decided: Coarse ±4 octaves and Fine ±1 semitone around the MIDI
   note (user, 2026-12-06).
2. Decided: Env VCA on by default, MIDI Gate off (user, 2026-12-05).
3. Decided: Range is dropped (MIDI always sets the pitch), as on Macro 2.
4. Checked (2026-12-06): FM 6 st/V from the firmware with the 10 V
   span its default V/Oct calibration gives (`pitch_cv_scale` 15401:
   408.5 codes per volt); Timbre and Color 0.2 per volt from the
   manual (0 V to +5 V spans the knob), not the 0.1 first assumed. The
   Timbre and Color hints were checked against the manual too.
5. Decided: the display stays green (user, 2026-12-06). It draws the
   module's 14-segment characters from the firmware's table by default;
   the settings cog switches to plain text.
6. Decided: the strip shows Voices, Attack, Decay and Env VCA (user,
   2026-12-06).
