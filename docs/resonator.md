# Resonator (Rings)

Resonator is Mutable Instruments Rings as an audio effect that also
takes MIDI. The DSP is upstream's `rings/dsp` used unchanged (`Part`,
`StringSynthPart` and `Strummer`); `plugins/resonator/resonator.cpp`
does what the hardware's `cv_scaler.cc`, `ui.cc` and `rings.cc` do
around it.

Built on 2026-12-06 by the agent while the user slept: everything below
marked **to check** is an assumption to confirm by ear or against the
manual.

## Running the DSP

- Rings renders 24 frames at a time at **48 kHz** (`dsp/dsp.h`). At a
  48 kHz host nothing is resampled (latency: one block); at other rates
  `mb_resample` converts the input and output, and the latency grows by
  the two converters.
- Knobs and CVs are read once per block, as `CvScaler::Read`: the same
  laws (quadratic bipolar attenuverters, quartic for FM), the same
  per-channel low-pass coefficients, the FM slew, the Frequency
  quantizer with hysteresis and the chord hysteresis.
- The output is clipped to full scale as the codec does, then mixed by
  the Stereo knob; the host gets a safety clip and subnormals flushed.

## The IN jack

The plugin's stereo input, summed to mono, is the IN jack. On the
hardware, an unpatched IN switches Rings to its internal exciter (a
noise burst on each strum, with a different excitation filter). In a
DAW "patched" isn't visible, so the IN jack on the panel steps through
three modes (also the Input parameter):

- **Auto** (default): patched while the input has signal (above the
  firmware's noise gate in the last 2 s), the internal exciter
  otherwise. So the plugin works as an effect on an audio track, and
  as an instrument on a MIDI-only track, with no setting. Plugin-only.
- **Patched**: always the audio input, as with a cable in.
- **Unplugged**: always the internal exciter; the input is ignored.

Input Gain (-24..+12 dB) sits in the strip. The firmware's noise gate
is kept.

## MIDI, strum and pitch

- A note sets V/Oct (C4 = 0 V, plus the jack) and, with **MIDI Strum**
  on (default), strums. The strummer ignores strums closer than 10 ms
  (`rings.cc`), so MIDI strums are queued 10 ms apart: a chord becomes
  a very fast strum instead of losing notes. Each strum takes the next
  voice, as the hardware's polyphony does.
- With MIDI Strum off, a note only sets the pitch; with the Strum jack
  unplugged too, Rings strums by itself on a change of note (or on
  input onsets), as the hardware with only V/Oct patched.
- The Strum jack strums on rising edges above 1 V.
- V/Oct always counts as patched (MIDI sets the pitch), so Frequency is
  always quantized to semitones: noon is the MIDI note, ±30 semitones
  around it. The hardware's unquantized Frequency (V/Oct unplugged) is
  not reachable. Pitch bend is ±2 semitones. The total pitch (Frequency,
  V/Oct, MIDI, FM) is kept within C-1..C9: Rings reads it from a table
  without a bounds check, and the plugin can reach further than the
  hardware's jacks (an out-of-range read hung clap-validator on Windows).
- Note-offs do nothing: Rings has no gate; strings ring until damped.

## Pitch correction (experimental)

A plugin-only TUNE toggle, left of Frequency, off by default. Off, the
plugin runs the original firmware exactly. In the modal model, Rings
keeps the first partial at the note and stretches the ones above it
with Structure (`Resonator::ComputeFilters`: sharp above about 1
o'clock, flat below about 11), so a note sounds out of tune even though
its fundamental is exact. On, the plugin transposes the note through
Rings' own FM input (no change to the firmware, no strums from the note
filter): by a least-squares fit in log frequency of the first eight
partials, as `ComputeFilters` places them, onto a harmonic series at the
note. Each partial is weighted by an estimate of its level: Position's
cosine amplitudes, as the resonator applies them, and a roll-off above
about 1.4, 2, 2.8 and 4 harmonics at Brightness 0.3, 0.5, 0.7 and 0.9,
fitted to renders.

Measured as an amplitude-weighted harmonic fit on renders of A3: within
about 5 cents up to Structure 0.6 at Brightness 0.5 or lower (up to 110
cents off without it). At high Brightness with high Structure, the
spectrum stops having one clear pitch and the fit is rough. The
fundamental then reads flat on a tuner: that is the point. Other models
ignore the toggle.

## Polyphony, models and the easter egg

As the hardware's buttons: Polyphony steps 1, 2, 4 (3 is the long
press, in the right-click menu); Model steps modal, sympathetic
strings, string. The three bonus models (FM voice, quantized
sympathetic strings, string and reverb: the Model button's long press)
are in its right-click menu. LEDs as the hardware's (not the colour-
blind mode): green, yellow, red, the bonus settings pulsing; a strum
blinks the polyphony LED off.

**String Synth** (strip box) is the hardware's easter egg (a long press
with the knobs set just so): a polyphonic string synth whose effect the
Model setting picks (formant, chorus, reverb, and their variants).

Calibration and the normalization probe are dropped.

## Inputs as voltages

Every CV jack is a -5..+5 V parameter; 0 V exactly is unplugged (it
matters for Strum). The ADC reads the jacks inverted with 0 V at the
calibration offset; the V/Oct calibration defaults make a volt 0.1424
of the ADC's range, assumed for the other CVs too (**to check**). FM is
48 semitones per ADC unit × the FM attenuverter (±3.3, quartic).

## Outputs

Where the ODD and EVEN jacks were: **Stereo** (from ODD + EVEN on both
channels, which is what the hardware's ODD jack carries alone (**to
check**), to left ODD, right EVEN; default full stereo) and **Volume**
(audio taper, full is the module's level).

## Panel

Hole positions are from `rings/hardware_design/panel/rings.ai` (the
red circles in its vector data). The legend icons beside the LEDs and
the rosettes are our own.
