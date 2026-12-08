# Physical Synth (Elements)

Physical Synth is Mutable Instruments Elements as an instrument plugin
that also takes audio. The DSP is upstream's `elements/dsp` used
unchanged; `plugins/physical/physical.cpp` does what the hardware's
`cv_scaler.cc`, `ui.cc` and `elements.cc` do around it.

Built on 2026-12-06 by the agent while the user slept: everything below
marked **to check** is an assumption to confirm by ear or against the
manual.

## Running the DSP

- Elements renders 16 frames at a time at **32 kHz**, the hardware's
  codec rate (`dsp/dsp.h`). The audio input is resampled down to it,
  the output back up, by `mb_resample`. The latency (both converters
  and one block, about 98 frames at 48 kHz) is reported to the host.
- Knobs and CVs are read once per block, as `CvScaler::Read`: each pot
  through its law (linear; quadratic bipolar for the attenuverters and
  Fine; quartic for the FM attenuverter; Coarse quantized to semitones
  with hysteresis) and the 0.01 one-pole, then each CV through its
  attenuverter and the per-parameter smoothing of `BIND`. V/Oct slews
  as the firmware's (jumps over a quarter tone are immediate).
- The hardware seeds a few hidden values from each unit's serial number
  (`Part::Seed`: resonator modulation, reverb diffusion and tone, the
  exciters' "signature"). The plugin doesn't seed: every instance
  sounds like a unit with `Part::Init`'s middle values.
- `Part` soft-limits its output, as on the hardware. The plugin clips
  what the host gets to ±1 after resampling, as a safety: a hard strike
  on the modal resonator peaks at full scale for a few samples, and
  several voices can sum past it.

## Inputs as voltages

Every CV jack is a -5..+5 V parameter; 0 V exactly is unplugged
(Elements has no normalization that depends on it). The ADC reads the
jacks inverted with 0 V at the calibration offset. Checked 2026-12-06:
the offset default (`10 * 20 / 120 / 3.3`) is a 10 V reference through
120k into a 20k-feedback inverting stage, and the schematic's CV inputs
are 100k, so a volt is 0.0606 of the ADC's range (0.2 per volt at a
full attenuverter, as Macro 1 and 2). It was 0.1424, taken from the
V/Oct calibration, which has its own stage:

| Jack | Per volt | Notes |
|---|---|---|
| V/Oct | 12 semitones | plus the MIDI note (C4 = 0 V) |
| FM | 0.0606 × FM attenuverter (±3.3, quartic) × 49.5 semitones | clamped to ±60 st, as the firmware |
| Gate | — | high above 1 V; ORed with Play and MIDI |
| Strength | 0.1 | 0.5 unpatched (unity accent); 3 dB per volt, as `lookup_tables.py` documents the accent table. **to check**: the hardware's own pressure scaling |
| Timbres, Flow, Mallet, Geometry, Brightness, Damping, Position, Space | 0.0606 × attenuverter (±3.3, quadratic) | Space can reach 2 with CV: past 1.75 the reverb freezes |

## Audio input

The hardware has two mono inputs, Blow and Strike, both summed into the
exciter (`voice.cc`):

- **Strike** goes straight into the resonator, ungated: audio rings it
  continuously (Elements as a resonator effect).
- **Blow** is added to the blow exciter before its diffuser and then
  shaped by the envelope: it only sounds while the gate is open.

The plugin has one stereo input (the main bus, as Granular 2), summed to
mono and fed to either or both: the two EXT IN jacks on the panel are
switches, plugged when fed (default: Strike only). Input Gain (-24..+12
dB) sits in the strip. Each input goes through the firmware's soft noise
gate (`elements.cc`). With several voices the input goes to the voice
played last, as `Part` gives it to its active voice.

With nothing coming in, the plugin is a plain MIDI instrument. Its CLAP
features and VST3 category say instrument.

## MIDI and voices

- Three MIDI switches, lit labels under their jacks, on by default and
  independent: **MIDI Pitch** (under V/OCT: notes and pitch bend set
  the pitch; off, V/Oct alone does), **MIDI Gate** and **MIDI Strength**
  (MIDI VEL). All off, the plugin ignores MIDI (Play and the jacks play
  it), so it can sit after a synth on a MIDI track as an effect on its
  input.
- A note sets V/Oct (C4 = 0 V) and, with **MIDI Gate** on (default),
  holds the gate. With **MIDI Strength** on (default), the velocity sets
  Strength: 64 is the unpatched 0.5, 127 is +15 dB, 1 is -15 dB (the
  jack adds to it). The velocity stays after release, so the tail keeps
  its level.
- **Coarse** at noon is the MIDI note itself and covers ±30 semitones
  around it (the hardware's 5 octaves); Fine is ±2 semitones. The
  hardware's absolute pitch (Coarse alone sets G0 to G5 at 0 V) is not
  reachable: MIDI sets the pitch, as on the Macros.
- Notes land on the next Elements block (0.5 ms). Pitch bend is
  ±2 semitones. A note over a held one retriggers (the gate drops for a
  block, so the strike fires again); releasing returns to the held note
  without retriggering.
- **Voices** (1–8, default 1, the module): each is a whole Elements
  `Part` (exciters, resonator and its own reverb; the reverb is linear,
  so N reverbs fed separately sound as one fed the mix), knobs shared.
  Allocation as Macro 2: the voice already on that key, else the
  longest-released, else the oldest. Gain staging, stealing and sustain
  are still to do.
- The Play button and the Gate jack gate every sounding voice.

## Hidden settings

| Parameter | Hardware |
|---|---|
| Resonator Model (Modal, String, Strings) | 3 s press with the resonator knobs and attenuverters fully right, exciter not all low; saved |
| Ominous Voice | the same press with the exciter attenuverters and timbres fully left too; saved. Two FM oscillators through resonant filters, with the knobs in new roles |

Both are strip boxes (click to step or toggle, right click for a list).
Calibration is dropped.

## Tuning marks

Green arcs and faint wedges round Geometry show where it sounds in tune
for the resonator model (drawn by `src/mb_tuning.h`, shared with
Resonator). The cog under the title strip, at the right edge hides them (a hidden parameter,
on by default). Off for the Ominous Voice.

Elements' modal resonator uses Rings' `lut_stiffness` and the same
partial stretching, and its string has Rings' dispersion (the same dead
zone in `String::set_dispersion`), so the zones are Rings' (see
docs/resonator.md), confirmed with renders: modal in tune from 0.245 to
0.32 with harmonic islands at 0.812, 0.90 to 0.93 and 0.9715; string
from 0.18 to 0.27. Rings' "+2 oct" island is marked as plain in tune
here: Elements' upper partials are about 18 dB under the fundamental,
so the two octaves are not heard. The chord model is always in tune
(Geometry picks one of 11 chords). Geometry's default, 0.2, is about
22 cents flat in the second partial in the modal model.

## Panel

Hole positions are from `elements/hardware_design/panel/elements.ai`
(the red circles in its vector data; `pdftocairo -svg` and the path
bounds). The OUT L and OUT R jacks are replaced by a Volume knob
(audio taper, full is the module's level) in the output block. The
rosettes behind the big knobs are our own pattern. LEDs as the
hardware: the gate lights the Play button, the exciter and resonator
LEDs follow their levels through the firmware's dB table.
