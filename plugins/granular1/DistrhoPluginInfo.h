// Granular 1: plugin metadata for DPF.
//
// The IDs below are permanent once a build is released: hosts use them to
// find the plugin in saved projects. Don't change them after that.

#ifndef DISTRHO_PLUGIN_INFO_H_INCLUDED
#define DISTRHO_PLUGIN_INFO_H_INCLUDED

#define DISTRHO_PLUGIN_BRAND   "Little Fish Audio"
#define DISTRHO_PLUGIN_NAME    "Granular 1"
#define DISTRHO_PLUGIN_URI     "urn:littlefishaudio:granular1"
#define DISTRHO_PLUGIN_CLAP_ID "audio.littlefish.granular1"
#define DISTRHO_PLUGIN_HOMEPAGE "https://www.littlefishaudio.co.uk/unracked"

#define DISTRHO_PLUGIN_BRAND_ID  LFsh
#define DISTRHO_PLUGIN_UNIQUE_ID Gra1

#define DISTRHO_PLUGIN_HAS_UI           1
#define DISTRHO_UI_USE_NANOVG           1
#define DISTRHO_UI_USER_RESIZABLE       1
#define DISTRHO_UI_DEFAULT_WIDTH        595
#define DISTRHO_UI_DEFAULT_HEIGHT       837
#define DISTRHO_PLUGIN_IS_RT_SAFE       1
#define DISTRHO_PLUGIN_NUM_INPUTS       2
#define DISTRHO_PLUGIN_NUM_OUTPUTS      2
// MIDI notes are the trigger and V/oct inputs.
#define DISTRHO_PLUGIN_WANT_MIDI_INPUT  1
#define DISTRHO_PLUGIN_WANT_LATENCY     1
// The panel reads the meter from the DSP; see g1_shared.
#define DISTRHO_PLUGIN_WANT_DIRECT_ACCESS 1
#define DISTRHO_PLUGIN_WANT_STATE       1
#define DISTRHO_PLUGIN_WANT_FULL_STATE  1
#define DISTRHO_UI_FILE_BROWSER         1

// Notes only: no VST3 MIDI CC parameters (our DPF patch, docs/upstream.md).
#define DPF_VST3_NO_MIDI_CC_PARAMETERS

#define DISTRHO_PLUGIN_VST3_CATEGORIES "Fx|Delay|Stereo"
#define DISTRHO_PLUGIN_CLAP_FEATURES   "audio-effect", "granular", "delay", "stereo"

// Audio Unit type: a plain effect, so Logic offers it as an insert on audio
// tracks (it sends those no MIDI). DPF would pick a "MIDI-controlled effect".
#define DISTRHO_PLUGIN_AU_TYPE aufx

#endif
