// Physical Synth: plugin metadata for DPF.
//
// The IDs below are permanent once a build is released: hosts use them to
// find the plugin in saved projects. Don't change them after that.

#ifndef DISTRHO_PLUGIN_INFO_H_INCLUDED
#define DISTRHO_PLUGIN_INFO_H_INCLUDED

#define DISTRHO_PLUGIN_BRAND   "Little Fish Audio"
#define DISTRHO_PLUGIN_NAME    "Physical Synth"
#define DISTRHO_PLUGIN_URI     "urn:littlefishaudio:physical"
#define DISTRHO_PLUGIN_CLAP_ID "audio.littlefish.physical"
#define DISTRHO_PLUGIN_HOMEPAGE "https://www.littlefishaudio.co.uk/unracked"

#define DISTRHO_PLUGIN_BRAND_ID  LFsh
#define DISTRHO_PLUGIN_UNIQUE_ID Phys

#define DISTRHO_PLUGIN_HAS_UI           1
#define DISTRHO_UI_USE_NANOVG           1
#define DISTRHO_UI_USER_RESIZABLE       1
#define DISTRHO_UI_DEFAULT_WIDTH        978
#define DISTRHO_UI_DEFAULT_HEIGHT       729
#define DISTRHO_PLUGIN_IS_RT_SAFE       1
#define DISTRHO_PLUGIN_IS_SYNTH         1
// A stereo input, summed to mono, for the Strike and Blow inputs.
#define DISTRHO_PLUGIN_NUM_INPUTS       2
#define DISTRHO_PLUGIN_NUM_OUTPUTS      2
#define DISTRHO_PLUGIN_WANT_MIDI_INPUT  1
#define DISTRHO_PLUGIN_WANT_LATENCY     1
// The panel reads the LEDs from the DSP; see ps_shared.
#define DISTRHO_PLUGIN_WANT_DIRECT_ACCESS 1

// Notes only: no VST3 MIDI CC parameters (our DPF patch, docs/upstream.md).
#define DPF_VST3_NO_MIDI_CC_PARAMETERS

#define DISTRHO_PLUGIN_VST3_CATEGORIES "Instrument|Synth"
#define DISTRHO_PLUGIN_CLAP_FEATURES   "instrument", "synthesizer", "stereo"

// Audio Unit type: an instrument. DPF would pick a "MIDI-controlled effect",
// for the audio input.
#define DISTRHO_PLUGIN_AU_TYPE aumu

#endif
