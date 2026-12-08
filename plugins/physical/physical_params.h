// Physical Synth parameters, shared by the DSP and the panel.
//
// The order is the host's parameter order. Once a build is released,
// only append: hosts may store parameters by index.

#pragma once

#include <atomic>

enum ps_param {
    // Knobs, as pot positions 0..1 (the DSP applies the hardware's laws).
    // Exciter section.
    PS_CONTOUR,         // envelope shape
    PS_BOW_LEVEL,
    PS_BLOW_LEVEL,
    PS_STRIKE_LEVEL,
    PS_FLOW,            // blow meta
    PS_MALLET,          // strike meta
    PS_BOW_TIMBRE,
    PS_BLOW_TIMBRE,
    PS_STRIKE_TIMBRE,
    // Resonator section.
    PS_COARSE,          // quantized to semitones, +-30 around the note
    PS_FINE,            // +-2 semitones
    PS_FM_AMOUNT,       // FM attenuverter
    PS_GEOMETRY,
    PS_BRIGHTNESS,
    PS_DAMPING,
    PS_POSITION,
    PS_SPACE,
    // Attenuverters (noon is off).
    PS_BOW_TIMBRE_AMT,
    PS_FLOW_AMT,
    PS_BLOW_TIMBRE_AMT,
    PS_MALLET_AMT,
    PS_STRIKE_TIMBRE_AMT,
    PS_DAMPING_AMT,
    PS_GEOMETRY_AMT,
    PS_POSITION_AMT,
    PS_BRIGHTNESS_AMT,
    PS_SPACE_AMT,
    // The Play button (a gate while held).
    PS_PLAY,
    // The hardware's hidden settings (long presses with knobs set just
    // so), as plain parameters.
    PS_RESONATOR_MODEL, // 0 modal, 1 string, 2 strings
    PS_OMINOUS,         // the easter egg: Ominous Voice
    // Plugin-only.
    PS_VOICES,          // 1..PS_MAX_VOICES
    PS_MIDI_GATE,       // MIDI notes drive the gate
    PS_MIDI_STRENGTH,   // MIDI velocity is the Strength input while a note is held
    PS_INPUT_STRIKE,    // the audio input feeds the Strike input
    PS_INPUT_BLOW,      // the audio input feeds the Blow input
    PS_INPUT_GAIN,      // dB
    PS_VOLUME,          // attenuator, 1 = the module's level; gain = v^2
    // Input jacks, in volts (-5..+5). 0 V exactly is "nothing patched".
    PS_VOCT_CV,
    PS_FM_CV,
    PS_GATE_CV,
    PS_STRENGTH_CV,
    PS_BOW_TIMBRE_CV,
    PS_FLOW_CV,
    PS_BLOW_TIMBRE_CV,
    PS_MALLET_CV,
    PS_STRIKE_TIMBRE_CV,
    PS_DAMPING_CV,
    PS_GEOMETRY_CV,
    PS_POSITION_CV,
    PS_BRIGHTNESS_CV,
    PS_SPACE_CV,
    // Panel settings (hidden, not automatable), from the settings menu.
    PS_MARKS_TUNE,      // marks where Geometry sounds in tune
    // Plugin-only, added in 1.0.2.
    PS_MIDI,            // MIDI notes and pitch bend reach the module at all
    PS_PARAM_COUNT
};

static const float PS_CV_MIN = -5.0f;
static const float PS_CV_MAX = 5.0f;
// The gate input reads high above this.
static const float PS_GATE_THRESHOLD = 1.0f;
static const float PS_INPUT_GAIN_MIN = -24.0f;
static const float PS_INPUT_GAIN_MAX = 12.0f;
static const int PS_MAX_VOICES = 8;
static const int PS_MODEL_COUNT = 3;

static inline bool ps_is_jack(int param)
{
    return param >= PS_VOCT_CV && param <= PS_SPACE_CV;
}

static inline bool ps_is_attenuverter(int param)
{
    return (param >= PS_BOW_TIMBRE_AMT && param <= PS_SPACE_AMT) || param == PS_FM_AMOUNT;
}

static const char* const ps_model_names[PS_MODEL_COUNT] = {
    "Modal resonator",
    "String (Karplus-Strong, with dispersion)",
    "Strings (chords of sympathetic strings)",
};
static const char* const ps_model_short[PS_MODEL_COUNT] = {
    "MODAL", "STRING", "STRINGS",
};

// What the DSP shares with the panel (DPF direct access). Written by the
// audio thread, read by the panel; plain atomics, no locks.
struct ps_shared {
    std::atomic<bool> gate { false };       // the gate LED (in the Play button)
    std::atomic<float> exciter { 0.0f };    // LED brightness 0..1
    std::atomic<float> resonator { 0.0f };
};

// The shared block of a plugin instance (from getPluginInstancePointer).
ps_shared* ps_shared_of(void* plugin);
