// Resonator Instrument: plugin metadata for DPF.
//
// The same code as Resonator (plugins/resonator), built a second time as
// an instrument. Hosts that sort plugins into instruments and effects
// (Ableton, Cubase, Studio One...) offer an effect only on audio tracks
// and an instrument only on MIDI tracks, and Rings is used both ways, so
// it ships as one of each. Keep everything but the names, IDs and
// categories identical to plugins/resonator/DistrhoPluginInfo.h.
//
// The IDs below are permanent once a build is released: hosts use them to
// find the plugin in saved projects. Don't change them after that.

#ifndef DISTRHO_PLUGIN_INFO_H_INCLUDED
#define DISTRHO_PLUGIN_INFO_H_INCLUDED

#define DISTRHO_PLUGIN_BRAND   "Little Fish Audio"
#define DISTRHO_PLUGIN_NAME    "Resonator Instrument"
#define DISTRHO_PLUGIN_URI     "urn:littlefishaudio:resonator-instrument"
#define DISTRHO_PLUGIN_CLAP_ID "audio.littlefish.resonator-instrument"
#define DISTRHO_PLUGIN_HOMEPAGE "https://www.littlefishaudio.co.uk/unracked"

#define DISTRHO_PLUGIN_BRAND_ID  LFsh
#define DISTRHO_PLUGIN_UNIQUE_ID RsIn

#define DISTRHO_PLUGIN_HAS_UI           1
#define DISTRHO_UI_USE_NANOVG           1
#define DISTRHO_UI_USER_RESIZABLE       1
#define DISTRHO_UI_DEFAULT_WIDTH        461
#define DISTRHO_UI_DEFAULT_HEIGHT       837
#define DISTRHO_PLUGIN_IS_RT_SAFE       1
// The IN jack: a stereo input, summed to mono. On an instrument track
// nothing comes in, and the jack's Auto mode uses the internal exciter.
#define DISTRHO_PLUGIN_NUM_INPUTS       2
#define DISTRHO_PLUGIN_NUM_OUTPUTS      2
#define DISTRHO_PLUGIN_WANT_MIDI_INPUT  1
#define DISTRHO_PLUGIN_WANT_LATENCY     1
// The panel reads the strum flash and the Auto input from the DSP.
#define DISTRHO_PLUGIN_WANT_DIRECT_ACCESS 1

// Notes only: no VST3 MIDI CC parameters (our DPF patch, docs/upstream.md).
#define DPF_VST3_NO_MIDI_CC_PARAMETERS

#define DISTRHO_PLUGIN_VST3_CATEGORIES "Instrument|Synth|Stereo"
#define DISTRHO_PLUGIN_CLAP_FEATURES   "instrument", "synthesizer", "stereo"

// Audio Unit type: an instrument. DPF would pick a "MIDI-controlled effect",
// for the audio input.
#define DISTRHO_PLUGIN_AU_TYPE aumu

#endif
