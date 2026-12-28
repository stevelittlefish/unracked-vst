# Agent Instructions — Unracked

Read this before changing anything. Where this file and anything in
[docs/](docs/README.md) disagree, **this file wins** (it records the
latest decisions).

**`CLAUDE.md` is a symlink to this file (`AGENTS.md`).** Always edit
`AGENTS.md`, never `CLAUDE.md`: tools that rewrite a file in place
(`sed -i`, some editors) replace the link with a copy. Before committing,
check that `git status` shows no `T` (type change) for `CLAUDE.md`.

## Project in one paragraph

Unracked, by Little Fish Audio, is a monorepo of audio plugins based on Mutable Instruments
Eurorack modules (Émilie Gillet's open-source DSP). Each module becomes
its own plugin; they share one build, one platform layer and one set of
UI widgets. Open source on GitHub
(`stevelittlefish/unracked-vst`); cross-platform later. Everything is
public: write it that way.

**Linux is first class.** Every plugin must build, load and sound right
on Linux before anything else. Windows and macOS are built, tested and
packaged by CI; keep the platform layer thin, never let them block Linux.

**Default to what Reaper does.** It is the user's DAW. Test in Reaper
on Linux first. Pro Tools can suck a dick: no AAX, no Pro Tools
workarounds.

## Coding conventions

- **C++ written C-like.** Plain structs and free functions. Avoid OO and
  RAII unless they greatly simplify things (e.g. wrapping a plugin API).
  Upstream Mutable Instruments DSP code is used as-is in its own style;
  our wrappers around it follow ours.
- **Prefix** public functions and types with `mb_`.
- **The audio thread never allocates, locks or does I/O.** Allocate at
  instantiation; use arenas.
- **Roll our own** for simple things (containers, widgets). Third-party
  code only when necessary.
- **No new dependency without discussion.** Ask the user first; record
  the decision in the table below.
- **Thin platform layer** for windowing and anything OS-specific, so
  Windows and macOS remain possible.
- **Copied DSP stays close to upstream.** Mutable code is copied into
  `third_party/eurorack/` (same paths as upstream, MIT licence beside
  it). Change it only when needed, keep changes minimal and marked, and
  record each one in [docs/upstream.md](docs/upstream.md).
- **Parameters are frozen since v1.0.0.** Hosts save parameters by
  index: never reorder, remove or renumber one, and never change a
  parameter's range or meaning in a way that changes what a saved value
  does. New parameters go at the end of the enum only (hidden ones
  included).
- **Licences are tracked.** Every vendored file's licence is recorded;
  nothing GPL goes into a plugin without asking the user.

## Audio safety

- Tell the user before running anything that plays sound. Check levels
  with offline renders first.
- Resonant/feedback modules (filters, reverbs, physical models) get an
  output safety clip; don't remove it without asking.
- Bad numbers never reach the DSP or the host (`src/mb_safe.h`): host
  audio is cleaned on the way in (NaN and infinity become silence),
  NaN parameter values are ignored, and every plugin cleans its output.
  One NaN in a Mutable filter's state stays there for good.
- DSP state lives in arenas, which on Linux and macOS are their own
  mappings (`mmap`), off the heap the host shares: in Reaper another
  component's bitmap once overran into Granular 1's processor.

## Decisions

| Area | Decision | Notes |
|---|---|---|
| Brand | Little Fish Audio | Vendor name in plugin metadata and UI; logo in `assets/brand/`. Website https://www.littlefishaudio.co.uk/ (live 2026-12-08); link to the Unracked page, https://www.littlefishaudio.co.uk/unracked, from the plugin homepage URL, README and installer texts (the Windows installer's publisher URL is the main site) |
| Name | Unracked (was Mutabubble) | User, 2026-12-06: hints at Eurorack modules out of the rack; never "Mutable" or module names in our names (their trademark). Say "based on Mutable Instruments modules" in descriptions |
| Repo | Monorepo, one folder per plugin under `plugins/`; `origin` is `git@github.com:stevelittlefish/unracked-vst.git` | Shared code in `src/`. Old self-hosted remote kept as `seaslug` |
| Language | C++, C-like style | Upstream MI code kept in its own style |
| Build | CMake, wrapped by `build_all.sh` | User shouldn't need to think about it; keep CMakeLists flat. Installs (symlinks into `~/.vst3`, `~/.clap`) only with `--install` (user, 2026-12-06) |
| Platforms | Linux first; Windows (x64) and macOS (universal) built, tested and packaged by CI on every push | User, 2026-12-06. Test in Reaper on Linux first; Windows built with MinGW-w64 GCC (the Mutable code needs GCC extensions). See docs/releasing.md |
| Releases | GitHub Releases from a `vX.Y.Z` tag: Windows Setup .exe (Inno Setup) and .zip, macOS .pkg, Linux .tar.gz with `install.sh` | User, 2026-12-06. Not signed: no Apple signing or notarization, ever (ad-hoc signing only, which Apple Silicon requires); Windows unsigned for now (SignPath Foundation is the free option) |
| Plugin formats | VST3 and CLAP | User, 2026-12-05. No AAX, ever |
| Audio Units | Experimental, for Logic, in a separate macOS installer; never in the normal one, and a failure in the AU job never holds up a release | User, 2026-12-27: someone asked by email; the user has no Logic and won't use it, so only `auval` in CI checks them. 2026-12-28 (user): they worked for that person in Logic 11.2, so they ship in normal releases from 1.0.4, still marked experimental; assume they work unless someone complains. Built only with `-DUNRACKED_FORMATS=au`. Granular 1, Granular 2 and Resonator are `aufx` (no MIDI in Logic), the rest `aumu`; not frozen while experimental. Details in docs/releasing.md |
| Goal | Faithful re-implementations, panel layout included; free forever | User, 2026-12-05: bring Mutable modules into a normal DAW workflow |
| Plugin framework | DPF (DISTRHO Plugin Framework) | User, 2026-12-05. ISC (pugl inside it also ISC). Copied into `third_party/dpf/` from `main` at `4238e1c7`; builds VST3 and CLAP; NanoVG/OpenGL UI. Subclass its `Plugin`/`UI`, keep everything under them C-like |
| DSP source | Mutable Instruments `eurorack` repo | Copied (not a submodule) into `third_party/eurorack/`, upstream commit recorded in docs/upstream.md (user, 2026-12-05) |
| First plugin | Granular 2, based on Beads | User, 2026-12-05 |
| Granular 2 I/O | Stereo audio effect that also takes MIDI, through MIDI switches (see MIDI switches), **off by default**: MIDI Pitch (under the Pitch jack): notes transpose the grains (C4 = none, held after release; added to the Pitch knob, not through the jack's attenurandomizer) or set the oscillator's pitch; MIDI Seed (under SEED): held notes are the Seed gate, as a sequencer patched in (so Density divides them while latched) | User, 2026-12-05; MIDI switches 2026-12-08 (user): the granulars usually sit after a synth whose notes are not for them |
| Modulation (CV) | Attenurandomizers work as on the hardware; the CV jacks are voltage parameters (below) that host automation drives | User, 2026-12-05 |
| Input jacks as voltages | Every non-audio input jack is an automatable parameter in volts (-5..+5), dragged on the panel like a knob; exactly 0 V means unplugged (the hardware's normalization: changes the attenurandomizers and the seed clock); scaled as the hardware's calibration defaults; gates high above 1 V | User, 2026-12-05 (Granular 2 first; Granular 1 since 2026-12-06). The modulation helper may drive these later |
| Running Mutable DSP | At its own rate and block size (Beads: 24/32/48 kHz by quality, 48 kHz oscillator; blocks of rate/4000), resampled to and from the host's rate by `src/mb_resample` (windowed sinc); latency reported to the host | Faithful sound beats zero latency. No resampling when the rates match |
| Time Sync | Granular 2 plugin-only toggle (lit SYNC label left of TIME): the Time knob steps through note values (1/32 to 4 bars) held at the host tempo; clamps to the recording's length; off in oscillator mode. In the delay mode the host tempo clocks the delay instead (as a clock in the Seed jack, but set directly through a marked Beads patch, so it is right at once): one clock a whole note (halved below ~62 BPM), Density picks the hardware's clock ratios and Time multiplies them ×1–×16 (as the hardware); with Sync both snap (Density to single ratios, Time to whole multiples) and their right-click menus and hints show the resulting note value and ms | User, 2026-12-05; delay mode 2026-12-08 (user) |
| Hardware knobs | Plugin parameters go through the hardware's pot laws, smoothing and hysteresis (from each module's `cv_reader`) | Hidden hardware settings and button combos become plain parameters (e.g. Granular 2's Seed Lock) |
| Panels | Drawn in code with NanoVG, controls at the hardware's hole positions (from Mutable's panel drawing in `references/eurorack/*/hardware_design/panel`, CC-BY-SA); our own artwork in the module's style, no Mutable names or logos; our name and logo in the title and footer strips; resizable, aspect locked | User wants faithful panels (2026-12-05). The layout is taken, never the artwork |
| Granular 1 | Clouds as the original firmware | User, 2026-12-05 |
| Granular 1 I/O | Stereo audio effect that also takes MIDI, through MIDI switches beside TRIG and V/OCT (see MIDI switches), **off by default**: MIDI Trigger fires the trigger input; MIDI Pitch sets V/oct (C4 = 0, held after release) | 2026-12-05; MIDI switches 2026-12-08 (user) |
| Granular 1 Blend | Dry/wet, stereo spread, feedback and reverb are four automatable parameters; the panel's Blend knob and button select and edit one at a time, as the hardware (no knob pickup needed: the knob jumps to the selected value) | User, 2026-12-05 |
| Granular 1 hidden settings | Playback mode (the hardware's long-press secret) is a plain parameter with a selector in the strip under the jacks; quality and mode also on the Blend button's long presses and right-click menu | 2026-12-05 |
| Recording buffer | Not saved in the plugin state: a project reopens with an empty buffer (Freeze stays on, but holds nothing until audio comes in) | User, 2026-12-05: too big for project files, little benefit; bounce to audio to keep a frozen texture |
| Granular 1 Blend jacks | Besides the hardware's Blend jack (drives the selected setting), four plugin-only small jacks under the outputs: Dry/Wet, Spread, Feedback and Reverb CV, each always its own setting, +0.2 per volt as the Blend jack | User, 2026-12-06: so DAW modulation can reach each setting at once |
| Granular 1 buffer | The exception: Clouds' buffer is small (1–7 s), so it is saved in the plugin state whenever Freeze is on (nothing when not). Separate LOAD and SAVE buttons side by side (the hardware's one button and four slots dropped): Load reads the start of an audio file (WAV, FLAC, MP3, Ogg) into the buffer and turns Freeze on; Save writes the buffer as a 16-bit WAV at its own rate. A quality change while frozen reloads the sample in the new format. Not in the spectral mode | User, 2026-12-06: the hardware's slot UI works around having few buttons; users keep "slots" as files |
| Macro 1 | Braids (firmware 1.9, all 47 shapes); instrument only. MIDI, voices, the MIDI Pitch and Trigger switches and Volume as Macro 2. Env to VCA on by default (the module ships with it off; off, it drones as the module); plugin-only MIDI Gate, off by default: a held note opens a VCA at its velocity. Range setting dropped (always EXT: MIDI sets the pitch); Coarse ±4 octaves, Fine ±1 semitone around the note. Runs at 96 kHz, blocks of 24, as the hardware | 2026-12-05; decisions in docs/macro1.md |
| Macro 1 display | The module's 4-character 14-segment display, drawn from the firmware's character table (`chr_characters`, with its waveform glyphs), unlit segments faint; plain text in a font is the alternative, on the settings cog (a hidden parameter) | User, 2026-12-06: segments by default; display stays green |
| Macro 2 | Plaits, firmware 1.2 (all 24 models, three banks); instrument only (no audio input) | User, 2026-12-05 |
| Macro 2 MIDI | A note sets V/oct (C4 = 0 V, summed with the jack) and fires Trigger; velocity is the Level input while the note is held. Each is a switch under its jack (MIDI Pitch, MIDI Trigger, MIDI Level), on by default; Trigger and Level off, the plugin drones like the unpatched module. Pitch bend ±2 semitones | 2026-12-05; MIDI Pitch 2026-12-08 (user) |
| Macro 2 voices | Polyphonic by design, default 1 voice (the module): a Voices setting (1–8), each voice a whole Plaits voice, knobs shared. | User, 2026-12-05 |
| Macro 2 outputs | One stereo output. Where the OUT and AUX jacks were: a Mix knob (crossfades OUT to AUX) and a Volume knob (attenuator, audio taper, 0 dB max). Stereo is a slider box in the strip: fades from the Mix on both channels to left OUT, right AUX (at full, Mix does nothing). Defaults: OUT only, mono, 0 dB | User, 2026-12-05 |
| Macro 2 range | The hardware's Range and Fine Tune settings are dropped: always the full range (MIDI sets the pitch). The parameters stay hidden for the order | User, 2026-12-05 |
| Macro 2 rate | Plaits runs at 47872.34 Hz, the hardware's real rate (its tuning assumes it), blocks of 12, resampled to the host | 2026-12-05 |
| Physical Synth | Elements (all three resonator models and the Ominous Voice as parameters); runs at 32 kHz, blocks of 16. MIDI: a note sets V/oct (MIDI Pitch), the gate (MIDI Gate) and, by its velocity, Strength (MIDI Strength), each a switch under its jack, on by default; Coarse ±30 st around the note | 2026-12-06; details in docs/physical.md; MIDI switches 2026-12-08 (user) |
| Physical Synth I/O | Instrument with a main stereo input, summed to mono, fed to the Strike and/or Blow inputs (the EXT IN jacks are switches; default Strike), with Input Gain | User, 2026-12-06: main input, not a sidechain; no abusing L/R as two inputs |
| Physical Synth voices | 1–8, default 1 (the module), as Macro 2: each voice a whole Elements part | User, 2026-12-06 |
| Resonator | Rings (all six models, polyphony 1–4 and the string synth easter egg as parameters); runs at 48 kHz, blocks of 24; stereo audio effect that also takes MIDI (a note sets V/oct and strums, chords queued 10 ms apart); its own polyphony only, no plugin voices. MIDI Pitch (under V/OCT) and MIDI Strum (under STRUM), on by default; with MIDI Pitch off an empty V/Oct is unpatched (input onsets strum) | 2026-12-06; details in docs/resonator.md; MIDI switch 2026-12-08 (user) |
| Resonator Instrument | The same Resonator code built a second time with instrument categories (VST3 `Instrument|Synth`, CLAP `instrument`) and its own name and IDs; `plugins/resonator_instrument/` holds only its `DistrhoPluginInfo.h` and `CMakeLists.txt` | User, 2026-12-10: strict hosts (Ableton etc.) only offer the effect on audio tracks; tagging one plugin as both risked losing the effect use. Details in docs/resonator.md |
| Resonator IN jack | Auto by default: patched while the input has signal, the internal exciter otherwise; Patched and Unplugged as the other modes | 2026-12-06: so it works as an effect and as an instrument with no setting |
| MIDI switches | Every plugin: one switch per input MIDI stands in for (pitch, trigger/gate/strum/seed, velocity), each independent (no master switch), a small lit MIDI label right by that input's jack (under it, or beside it where there is no room), automatable. All of a plugin's switches off, MIDI is ignored. Names: MIDI Pitch, MIDI Trigger, MIDI Gate, MIDI Strum, MIDI Seed, MIDI Level/Strength (labelled MIDI VEL). Pitch bend comes with MIDI Pitch (±2; not on the granulars). Every plugin has a settings cog (under the title strip, at the right edge) whose menu also sets them at once as a MIDI mode: on (pitch and gate), gate only, pitch only, off; gate means the gate-like switches with velocity; the tick shows what MIDI Pitch and the main gate-like switch make; Off also turns Macro 1's MIDI VCA off. Shared code in `src/mb_midi_mode.h` | User, 2026-12-08: likes Physical Synth's labels under the jacks, wants pitch and gate independently switchable everywhere; cog on every plugin with the MIDI modes, same day |
| Tuning marks | Resonator's Structure and Physical Synth's Geometry (same modal and string DSP): arcs where it sounds in tune for the model: green in tune, blue octaves away; a cog under the title strip, at the right edge opens a settings menu to hide them (hidden parameters, on by default); shared code in `src/mb_tuning.h` | User, 2026-12-06; zones in docs/resonator.md. (Retuning the modal model through FM was tried on branch `modal-pitch-correction` and dropped: it did not sound right) |
| Audio files | dr_libs (dr_wav, dr_flac, dr_mp3) and stb_vorbis, copied into `third_party/`, wrapped by `src/mb_audio_file` | User, 2026-12-06: header-only audio libraries are a good reason for a dependency. Public domain / MIT-0 / MIT |
| Parameter order | Frozen at v1.0.0: append only, never reorder, remove or change what a saved value means | User, 2026-12-06: saved projects and presets must keep loading |
| Licence | GPL-3.0-or-later for our code (user, 2026-12-06); `LICENSE` at the root | Upstream MI code is MIT (check each module); DPF is ISC |

## Reference projects

- `references/` holds other projects' repositories, cloned by
  `references/pull.sh` and gitignored. See `references/README.md` for
  what's there and why.
- **The build never reads from `references/`.** Code we use is copied
  into our tree (see the DSP rule above).
- Only MIT (or similarly permissive) code may be copied, and only from
  `eurorack`. **Never copy from AudibleInstruments** or other GPL
  projects: read them for ideas only, and never translate them line by
  line.

## Testing without a DAW

- `build/clap_render PLUGIN.clap OUT.wav [options] [Param=value ...]`
  is a tiny offline CLAP host (`tests/clap_render.cpp`): it feeds a
  sine, noise or silence, can hold a MIDI note, sets parameters by
  name, and prints the parameter list, latency, and output peak/RMS.
  It never plays sound. Use it to check every change; write renders to
  the scratchpad, not the repo.
- Beads only makes grains while its Seed gate is high or latched (the
  hardware boots latched), and Time reads from up to 4–20 s back
  depending on quality, so a short render with a high Time can be
  silent for good reason. Use `Time=0.05` for quick checks.
- `clap_render` also takes `--bpm B` (a playing 4/4 transport),
  `--input click:T` (one click at T seconds, to time echoes),
  `--nan T` (one NaN input sample at T seconds; non-finite output fails
  the render), `Name@T=value` (set a parameter T seconds in) and `--state-in FILE` / `--state-out FILE` (load or save the
  plugin's state), e.g. to freeze Granular 1 after recording and check
  its buffer survives a save and reload.
- `./validate.sh` runs clap-validator on every `.clap` and pluginval
  (strictness 10, real-time checks, no GUI) on every `.vst3`. Both
  tools live in `~/.local/bin` (from their GitHub releases);
  `build_all.sh` runs it when they're installed. Every plugin must
  pass. Logs go to `build/validate/`.
- `tests/shot.sh PLUGIN OUT.png [Param=value ...]` screenshots a
  plugin's panel on a private Xvfb display (via `build/clap_gui_shot`;
  `--click X,Y,BUTTON` sends clicks in window pixels, `--press` the same
  without the release, to show a drag; `SHOT_WAIT=S`
  waits longer before the shot):
  nothing appears on the user's desktop, no focus is taken, no sound is
  played. Use it after every panel change and look at the result. Never
  open plugin windows on the user's desktop or send it clicks/keys.
- `ctest --test-dir build` runs the unit tests and `tests/smoke.sh`
  renders every plugin (fails on silence or clipping); `build_all.sh`
  runs both on every build, and CI on every OS.

## Build

```sh
./build_all.sh             # build, test, validate
./build_all.sh --install   # also symlink into ~/.vst3 and ~/.clap
```

Keep this script working at every commit.

## Git

- Commit to `main`. Commit often. Push to `origin` after each commit.
- Commit message format: imperative summary ≤72 chars, blank line,
  optional body wrapped at 72, then a `Co-Authored-By:` trailer naming
  the model.
- Prefer merge over rebase. Prefer follow-up commits over reverts; never
  rewrite history unless asked.

## Keeping docs current

- Update [TODO.md](TODO.md) as work is done or plans change.
- Put in-depth documentation (design reasoning, per-plugin docs) in
  [docs/](docs/README.md) and list it in its index.
- Record new decisions in the table above.
- Keep [README.md](README.md) accurate about status, the plugin list and
  build requirements.
