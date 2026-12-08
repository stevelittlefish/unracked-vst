// Granular 1 parameters, shared by the DSP and the panel.
//
// The order is the host's parameter order. Once a build is released,
// only append: hosts may store parameters by index.

#pragma once

#include <atomic>
#include <math.h>

enum g1_param {
    G1_POSITION,
    G1_SIZE,
    G1_PITCH,
    G1_DENSITY,
    G1_TEXTURE,
    // The hardware's Blend knob sets one of these four at a time, picked
    // with the Blend button. Here each is its own parameter, so hosts can
    // automate them; the panel's knob edits the one selected.
    G1_DRY_WET,
    G1_SPREAD,
    G1_FEEDBACK,
    G1_REVERB,
    G1_FREEZE,
    G1_MODE,            // playback mode (g1_mode)
    G1_QUALITY,         // the hardware's quality index (g1_quality_names)
    G1_INPUT_GAIN,      // dB: the In Gain knob
    G1_BLEND_SELECT,    // which of the four the Blend knob shows (panel state)
    // Input jacks, in volts (-5..+5); 0 V exactly is "nothing patched".
    // Scaled as the hardware reads them (cv_scaler.cc, default
    // calibration): Position, Size and Density +0.1 of the knob's range
    // per volt, Texture and Blend +0.2, V/oct 1 V per octave; gates high
    // above 1 V. Blend CV moves whichever parameter Blend sets.
    G1_FREEZE_GATE,
    G1_TRIGGER_GATE,
    G1_POSITION_CV,
    G1_SIZE_CV,
    G1_VOCT_CV,
    G1_BLEND_CV,
    G1_DENSITY_CV,
    G1_TEXTURE_CV,
    // Plugin-only jacks, one per Blend setting, each always driving its
    // own (the Blend jack drives the one selected): +0.2 per volt.
    G1_DRY_WET_CV,
    G1_SPREAD_CV,
    G1_FEEDBACK_CV,
    G1_REVERB_CV,
    // Plugin-only, added in 1.0.2: MIDI notes set V/oct (MIDI Pitch) and
    // fire Trigger (MIDI Trigger), each switched under its jack. Off by
    // default: usually the plugin sits after a synth whose notes are not
    // meant for it.
    G1_MIDI_PITCH,
    G1_MIDI_TRIGGER,
    G1_PARAM_COUNT
};

static const float G1_CV_MIN = -5.0f;
static const float G1_CV_MAX = 5.0f;
// Gates read high above this.
static const float G1_GATE_THRESHOLD = 1.0f;

static inline bool g1_is_jack(int param)
{
    return param >= G1_FREEZE_GATE && param <= G1_REVERB_CV;
}

static inline bool g1_is_gate(int param)
{
    return param == G1_FREEZE_GATE || param == G1_TRIGGER_GATE;
}

enum g1_mode {
    G1_MODE_GRANULAR,
    G1_MODE_STRETCH,
    G1_MODE_LOOPING_DELAY,
    G1_MODE_SPECTRAL,
};

static const char* const g1_mode_names[4] = {
    "Granular", "Pitch shifter / time stretcher", "Looping delay", "Spectral",
};

// Quality index as on the hardware: bit 0 mono, bit 1 low fidelity
// (8-bit mu-law at 16 kHz instead of 16-bit at 32 kHz).
static const char* const g1_quality_names[4] = {
    "16-bit stereo (32 kHz)", "16-bit mono (32 kHz)",
    "8-bit stereo (16 kHz)", "8-bit mono (16 kHz)",
};

static const char* const g1_blend_names[4] = {
    "dry/wet", "stereo spread", "feedback", "reverb",
};

// In Gain range, in dB; noon is unity.
static const float G1_INPUT_GAIN_MIN = -18.0f;
static const float G1_INPUT_GAIN_MAX = 18.0f;

// The Pitch knob's response: Clouds' lut_quantized_pitch
// (resources/lookup_tables.py), as a formula for the panel. The DSP
// uses the table itself. Flat spots at each of these intervals.
static const float g1_pitch_notches[16] = {
    -24, -12, -7, -4, -3, -1, -0.1f, 0, 0, 0.1f, 1, 3, 4, 7, 12, 24,
};

static inline float g1_pitch_semitones(float knob)
{
    if (knob <= 0.0f) return -24.0f;
    if (knob >= 1.0f) return 24.0f;
    const float x = knob * 15.0f;
    const int i = (int)x;
    const float t = x - i;
    const float xfade = 0.8f * (0.5f - 0.5f * cosf(t * (float)M_PI)) + 0.2f * t;
    return g1_pitch_notches[i] + (g1_pitch_notches[i + 1] - g1_pitch_notches[i]) * xfade;
}

// Knob position for a notch, 0..15 (7 and 8 are both unison: use noon).
static inline float g1_pitch_notch_knob(int i)
{
    return i == 7 || i == 8 ? 0.5f : (float)i / 15.0f;
}

// What the DSP shares with the panel (DPF direct access). Written by the
// audio thread, read by the panel; plain atomics, no locks.
struct g1_shared {
    // The hardware meter's peak, 0..1 full scale: the input, or the
    // output while frozen (clouds.cc).
    std::atomic<float> peak { 0.0f };
};

// The shared block of a plugin instance (from getPluginInstancePointer).
g1_shared* g1_shared_of(void* plugin);

// The panel's Load and Save buttons (direct access). Both do file I/O
// and conversion on the calling thread, never the audio thread. Load
// replaces the recording buffer with the start of an audio file (WAV,
// FLAC, MP3 or Ogg Vorbis; the panel then turns Freeze on); Save writes the buffer, oldest audio
// first, as a 16-bit WAV at the buffer's own rate. Neither works in the
// spectral mode, whose buffer holds its own data. On failure they
// return false with a message in err.
bool g1_load_file(void* plugin, const char* path, char* err, int err_len);
bool g1_save_file(void* plugin, const char* path, char* err, int err_len);
