# Upstream code

| Code | Where | Pinned to | Licence | Patches |
|---|---|---|---|---|
| DPF (with pugl) | `third_party/dpf/` | `4238e1c7` (`main`, 2025-10-23; pugl `5e2621d`) | ISC | Two, below |
| Beads (`dsp/`, `resources.*`) | `third_party/eurorack/beads/` | eurorack `f4cfa76` | MIT | — |
| stmlib (`dsp/`, `utils/`, `stmlib.h`) | `third_party/eurorack/stmlib/` | stmlib `e3bd7c9` (2023-05-30) | MIT; checked no GPL in the copied parts | — |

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
enables debug `printf` calls in Beads (e.g. grain stealing in
`wavetable_granular_player.h`); `third_party/eurorack/mb_shim.h` is
force-included to compile them out, so no upstream file is edited.

## Patches

- **DPF: `DPF_VST3_NO_MIDI_CC_PARAMETERS`** (`distrho/src/DistrhoPluginVST.hpp`,
  `distrho/src/DistrhoPluginVST3.cpp`, marked `MUTABUBBLE PATCH`). A VST3
  plugin with MIDI input gets 16 × 130 MIDI CC parameters from DPF, which
  Reaper lists in front of ours although they are flagged hidden. Defining
  the macro in a plugin's `DistrhoPluginInfo.h` removes them; notes still
  arrive. Re-apply when updating DPF.
- **DPF: report CLAP latency inside `activate`**
  (`distrho/src/DistrhoPluginCLAP.cpp`, marked `MUTABUBBLE PATCH`). CLAP
  only allows `clap_host_latency::changed` during `activate`; DPF noticed
  the latency set in a plugin's `activate()` only later and reported it
  from process/main-thread callbacks, failing clap-validator.
