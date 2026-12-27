# Upstream code

| Code | Where | Pinned to | Licence | Patches |
|---|---|---|---|---|
| DPF (with pugl) | `third_party/dpf/` | `4238e1c7` (`main`, 2025-10-23; pugl `5e2621d`) | ISC | Five, below |
| Beads (`dsp/`, `resources.*`) | `third_party/eurorack/beads/` | eurorack `f4cfa76` | MIT | One, below |
| Clouds (`dsp/`, `resources.*`, `drivers/debug_pin.h`) | `third_party/eurorack/clouds/` | eurorack `f4cfa76` | MIT | Three, below |
| Braids (oscillators, envelope, quantizer, signature, jitter, `resources.*`, `settings.h`) | `third_party/eurorack/braids/` | eurorack `f4cfa76` | MIT | — (the flute's table over-read at high octaves is handled in Macro 1's wrapper, below) |
| Plaits (`dsp/`, `resources.*`, `user_data.h`) | `third_party/eurorack/plaits/` | eurorack `f4cfa76` | MIT | — |
| Elements (`dsp/`, `resources.*`, `drivers/debug_pin.h`) | `third_party/eurorack/elements/` | eurorack `f4cfa76` | MIT (`resources.cc` is generated, MIT header; its generator `resources/samples.py` is GPL and not copied) | — |
| Rings (`dsp/`, `resources.*`) | `third_party/eurorack/rings/` | eurorack `f4cfa76` | MIT | — |
| stmlib (`dsp/`, `fft/shy_fft.h`, `utils/`, `stmlib.h`) | `third_party/eurorack/stmlib/` | stmlib `e3bd7c9` (2023-05-30) | MIT; checked no GPL in the copied parts | — |
| dr_libs (`dr_wav.h`, `dr_flac.h`, `dr_mp3.h`) | `third_party/dr_libs/` | mackron/dr_libs `dfbebc3` (2026-11-27) | Public domain or MIT-0 (`LICENSE`) | — |
| stb_vorbis (`stb_vorbis.c`) | `third_party/stb/` | nothings/stb `6b5799b` (2026-11-19) | Public domain or MIT (`LICENSE`) | — |

The audio file decoders are used only by `src/mb_audio_file.cpp`, which
holds their implementations; copied straight from GitHub at the commits
above.

Code is copied from `references/eurorack` (see
[references/README.md](../references/README.md)), not pulled in as a
submodule. Record the upstream commit when copying, and list any change
we make to copied files under Patches.

GPL files in upstream that must not be copied: `rings/test/rings_test.cc`,
`elements/test/elements_test.cc`, `elements/resources/samples.py`, `stmlib/ui/event_queue.h`. Mutable's
AVR projects are GPL too.

stmlib is a submodule of eurorack; `references/pull.sh` checks it out.

## Building upstream code

`third_party/eurorack/CMakeLists.txt` builds it with `TEST` defined, which
selects stmlib's portable code instead of ARM assembly. `TEST` also
enables debug `printf` calls in Beads, Clouds and Plaits (e.g. grain stealing in
`wavetable_granular_player.h`); `third_party/eurorack/mb_shim.h` is
force-included to compile them out.

Braids is built with `-fwrapv` too: it is fixed-point code written for
an ARM core, where signed arithmetic wraps. Only `settings.h` is taken
from its settings (for the shape enum the oscillator uses); the
hardware-only files (`braids.cc`, `ui.*`, `settings.cc`, `drivers/`)
are not copied.

Clouds is built with `-fwrapv`: its looping player shifts signed
integers past their range, which wraps on the hardware's ARM core but is
undefined in C++ (found with UBSan). `-fwrapv` makes GCC wrap the same
way without editing the source.

On Windows (MinGW) the eurorack code is built with `-mno-ms-bitfields`.
MinGW otherwise lays out bit-fields as MSVC does, which makes Beads'
packed 12-bit delay-line items (`beads/dsp/delay_line.h`) 4 bytes instead
of 3, so the 12-bit qualities overran their buffers and crashed.
`granular2.cpp` asserts the size at compile time.

## Patches

- **DPF: `DPF_VST3_NO_MIDI_CC_PARAMETERS`** (`distrho/src/DistrhoPluginVST.hpp`,
  `distrho/src/DistrhoPluginVST3.cpp`, marked `UNRACKED PATCH`). A VST3
  plugin with MIDI input gets 16 × 130 MIDI CC parameters from DPF, which
  Reaper lists in front of ours although they are flagged hidden. Defining
  the macro in a plugin's `DistrhoPluginInfo.h` removes them; notes still
  arrive. Re-apply when updating DPF.
- **DPF: report CLAP latency inside `activate`**
  (`distrho/src/DistrhoPluginCLAP.cpp`, marked `UNRACKED PATCH`). CLAP
  only allows `clap_host_latency::changed` during `activate`; DPF noticed
  the latency set in a plugin's `activate()` only later and reported it
  from process/main-thread callbacks, failing clap-validator.
- **DPF: state loading split by stale bytes**
  (`distrho/src/DistrhoPluginCLAP.cpp`, `distrho/src/DistrhoPluginVST3.cpp`,
  marked `UNRACKED PATCH`). Parsing a state read in pieces, DPF checked
  the byte just past each piece, left over from an earlier read; a `\0`
  there ended a key or value early and the state was lost (clap-validator
  `state-reproducibility-buffered`, seen on Windows). Upstream `main` still
  has it (2026-12-06); worth reporting.
- **DPF: Audio Unit fixes** (`distrho/src/DistrhoPluginAU.cpp`, marked
  `UNRACKED PATCH`; compiled only for the experimental AUs):
  - an enumeration's value names are given to the host (they showed as
    numbers), and hidden parameters are left out of the parameter list;
  - an instrument with an audio input follows the output's sample rate if the
    host never sets the input's (it stayed at the old rate, out of tune);
  - an unconnected input is always silence (the host's buffer was read as it
    came, possibly with our last output in it), and an instrument plays on if
    its input has nothing to give;
  - the buffer list was allocated 4 bytes short.
- **pugl (X11): the window's own cursor from the start**
  (`dgl/src/pugl-upstream/src/x11.c`, marked `UNRACKED PATCH`). pugl
  records the arrow as the cursor but only defines one on the X window
  when it changes, so the window had none and showed its parent's. In
  Reaper the plugin kept the host's last cursor (the FX window's resize
  arrows) until the pointer left it. `puglRealize` now defines it
  (Xcursor's arrow, else X's core `left_ptr`). Checked on Xvfb with a
  resize cursor on the root: before, the plugin showed it; after, its
  arrow. Worth reporting upstream.
- **Beads: delay clock set directly** (`beads/dsp/delay_clock.h`,
  `delay_controller.h`, `processor.h`, marked `UNRACKED PATCH`). Added
  only: `DelayClock::Set`, with pass-throughs
  `DelayController::set_clock_interval` and `Processor::set_delay_clock`.
  Granular 2's Time Sync clocks the delay mode from the host tempo. Fed
  as pulses on the Seed input, Beads measures the interval between them,
  so for up to a clock period after entering the delay mode (or after
  the pulses jump, e.g. a transport start) it echoes at a wrong time,
  as the hardware does when a clock is first patched. `Set` gives it the
  interval at once and schedules a change (fade and retrigger) exactly
  as a measured one would. Nothing calls it unless sync is on.
- **Clouds: `Window::Start` resets `done_`** (`clouds/dsp/window.h`,
  marked `UNRACKED PATCH`). The line was there twice; in 2023 two
  clean-ups (`fbb53ba`, `0e3756f`) each removed one copy, and merging
  them (`d1d8839`) lost both. Without it no window ever starts, so the
  pitch shifter / time stretcher mode is silent. The shipped firmware has
  the line; we put one back.
- **Clouds: correlator shift by 32** (`clouds/dsp/correlator.cc`, marked
  `UNRACKED PATCH`). `x >> (32 - offset_bits)` with `offset_bits == 0`
  shifts by 32: 0 on ARM, undefined in C++ (x86 leaves `x` unchanged,
  which corrupts the stretch mode's correlation search). Guarded to give
  0, as on the hardware.
- **Clouds: correlator search can't run away** (`clouds/dsp/correlator.h`
  and `.cc`, marked `UNRACKED PATCH`). `EvaluateSomeCandidates` loops
  `(size_ >> 2) + 16` times in a `size_t`, even once the search is done,
  and `Init` leaves `size_` as it was; a negative `size_` makes that loop
  practically endless. In Reaper the heap memory before Granular 1's
  processor was overrun by someone else's image drawing (a 514-pixel-wide
  bitmap's rows ran on into it), `size_` became garbage, and the audio
  thread hung there for good. Now the loop stops when the search is
  done (each extra pass did nothing anyway) and `Init` zeroes `size_`
  (only read while a search runs). Output is unchanged.
- **Clouds: a NaN in the float state recovers** (`clouds/dsp/granular_processor.cc`
  and `clouds/dsp/fx/reverb.h`, marked `UNRACKED PATCH`). On the
  hardware nothing makes a NaN; in a plugin, memory overwritten from
  outside (see the correlator patch) can. One NaN in the feedback
  filter stays there (the feedback is mixed in even at zero: 0 × NaN is
  NaN), and `SoftConvert` turns it into -32768: a full-scale DC output,
  clipping meters and nothing to hear, until a mode change reset the
  filters (seen in Reaper). `Process` now checks each output sample: a
  NaN is silenced, the filters reset and the next `Prepare` rebuilds
  the effects and buffers, as a quality change does (the recording is
  cleared). `Reverb::Init` also zeroes its loop's low-pass state, which
  nothing reset before. Normal output is unchanged.
- **Clouds: grain envelope at its peak** (`clouds/dsp/grain.h`, marked
  `UNRACKED PATCH`). At the high-quality envelope's peak (gain exactly 1)
  `Interpolate(lut_window, gain, 4096)` reads entry 4097 of a 4097-entry
  table (harmless on the hardware; found with AddressSanitizer through
  pluginval). The peak now takes the last entry, which the interpolation
  would give anyway.

Plaits' `user_data.h` reads custom wavetables and six-op patches from
flash on the hardware; with `TEST` it returns none, so the six-op
models use their built-in patch banks (`fm_patches_table`), as a module
that was never sent user data.

Known upstream quirk, handled in our wrapper rather than patched: at
Dry/Wet exactly 1, `GranularProcessor::Process` reads one element past
`lut_xfade_in`/`lut_xfade_out` (harmless on the hardware, which reads the
next table). Granular 1 keeps Dry/Wet just under 1.

Known upstream quirk, handled in our wrapper: Braids adds the Octave
setting after clamping the pitch, so the fluted shape can index
`lut_flute_body_filter` past its 128 entries (the hardware has it too).
Macro 1 clamps the final pitch to 0..16383.
