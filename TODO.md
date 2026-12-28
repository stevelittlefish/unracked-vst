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

## Setup

- [x] Granular 2 loads and works in Reaper on Linux (user, 2026-12-05)
- [x] Granular 2 panel: drop the Grain/Osc switch from the title strip; put the mode and input attenuation in a control area by the input jacks (user, 2026-12-05)
- [x] Granular 2: Time Sync in the delay mode: the host tempo clocks the delay, Density snaps to note values and Time to ×1–×16, both menus show the resulting delay (user, 2026-12-08)
- [x] MIDI switches: one per input MIDI stands in for (pitch, trigger/gate/strum/seed, velocity), independent, a lit label by each jack, on every plugin; granulars off by default, the rest on (user, 2026-12-08)
- [x] Settings cog on every plugin, with MIDI modes (on, gate only, pitch only, off) that set the switches (user, 2026-12-08)

## Later (Granular 2)

- [x] Granular 2: every non-audio input jack is an automatable -5..+5 V parameter, dragged like a knob (0 V = unplugged); assignable CV and the Assign button/LEDs work (user, 2026-12-05)

## Macro 1 (Braids)

## Macro 2 (Plaits)

## Physical Synth (Elements)

## Resonator (Rings)

- [x] Resonator: confirm the CV scaling (now 0.0606 of the range per volt, from the offset calibration and the schematic; was 0.1424)

## Releases

- [x] CI builds, tests and packages Linux, Windows and macOS; a `v*` tag publishes a GitHub Release (docs/releasing.md)
- [x] First CI runs: Windows and macOS build, test, validate and package (fixed Granular 2's 12-bit crash and DPF's state parsing on the way)
- [x] Test the v0.1.0-beta1 pre-release (user): install from the Releases page on Windows, macOS and Linux; panels, high-DPI, resizing, sound; then tag v0.1.0 (2026-12-27)
  - Closed: out of date, v1.0.0 to v1.0.3 have been released since
- [x] Report DPF's state-parsing bug upstream (docs/upstream.md) (2026-12-27)
  - Closed without reporting (user): our copy is patched
- [x] Update the README for the public repo: what Unracked is, the plugin list with screenshots, a Download link to the Releases page, install instructions for each OS (with screenshots of macOS "Open Anyway" and Windows "Run anyway"), and building from source on each OS (2026-12-27)
  - README rewritten, with panel screenshots in docs/images/; the macOS and Windows warnings are described in text, without screenshots
- [x] Apply to SignPath Foundation for free Windows signing (optional) (2026-12-27)
  - Closed without applying (user): Windows stays unsigned
- [x] Experimental AU plugins for Logic: separate macOS installer (Unracked-X-macOS-AU-experimental.pkg), checked with auval in its own CI job (2026-12-28 00:11)
  - All seven build and pass auval in CI, and the separate installer builds; the normal builds are unaffected. Untested in Logic. Docs in docs/releasing.md
- [x] Release the v1.0.4-beta1 pre-release with the experimental AU installer, for the person who asked for a Logic version (2026-12-28 00:58)
  - Checked in CI: the AUs build for Apple Silicon and Intel and pass Apple's auval (run on Apple Silicon only); Linux, Windows and normal macOS builds pass. Not checked: anything in Logic, the AU panels, and running the AU installer itself. A pre-release doesn't replace 1.0.3 as the latest release
  - Link to send once it is out: https://github.com/stevelittlefish/unracked-vst/releases/tag/v1.0.4-beta1 (file: Unracked-1.0.4-macOS-AU-experimental.pkg). Ask them: do the plugins show up and make sound, does the panel open and fit, does automation work, does a saved project reopen correctly
  - **Question:** Shall I tag and push v1.0.4-beta1? That publishes a public pre-release on GitHub with all the installers, the AU one included. You would then send the link to the person who asked. (2026-12-28)
  - **Answer:** Yes (2026-12-28)
  - The pre-release is out, but without the AU installer: GitHub had no Mac free and cancelled that job. Don't send the link until the file is on the page
  - Tagged v1.0.4-beta2 to try again (user). Send this link instead, once the AU file is on the page: https://github.com/stevelittlefish/unracked-vst/releases/tag/v1.0.4-beta2
  - v1.0.4-beta2 is published with the AU installer; downloaded it and checked it holds all seven AUs, for both processors, signed. Still untested in Logic

## Future plugins

- [x] **Granular 1** (Clouds) v1: DSP at 32 kHz (all four modes, all four qualities), panel from the hardware drawing, LEDs and Blend button as the hardware, MIDI as trigger and V/oct
- [x] Granular 1: full review and test (user): every mode and quality by ear in Reaper, panel and LEDs, Blend button presses, automation, MIDI trigger and V/oct, save/reload
- [x] Granular 1: Load and Save buttons (audio file in, WAV out, one buffer, saved in the project while frozen)
- [x] Granular 1: test Load and Save in Reaper (file dialogs, freeze after load, project reopen, quality changes)
- [x] Granular 1: Load reads FLAC, MP3 and Ogg Vorbis too (dr_libs, stb_vorbis)
- [x] Granular 1: freeze gate, trigger and CV jacks as voltage parameters, as Granular 2 (scaling from cv_scaler.cc; freeze gate held high freezes, as Granular 2)
- [x] Granular 1: a small CV jack per Blend setting (dry/wet, spread, feedback, reverb), under the outputs
- [x] Release v1.0.4 with the experimental Audio Units, and add a Logic download to the website (2026-12-28 12:07)
  - v1.0.4 is out as the latest release, with the Logic installer (its job needed two re-runs: no Mac free at GitHub). The website's own downloads follow it.
  - The website has the Logic link too (deployed by the user); checked that it downloads the 1.0.4 installer
