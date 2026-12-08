// Macro 2 parameters, shared by the DSP and the panel.
//
// The order is the host's parameter order. Once a build is released,
// only append: hosts may store parameters by index.

#pragma once

#include <atomic>

enum m2_param {
    M2_MODEL,           // 0..23, as the hardware's engine index
    M2_FREQUENCY,
    M2_HARMONICS,
    M2_TIMBRE,
    M2_MORPH,
    M2_TIMBRE_AMOUNT,   // attenuverters
    M2_FM_AMOUNT,
    M2_MORPH_AMOUNT,
    // The hardware's hidden settings (button + knob), as plain parameters.
    M2_DECAY,           // left button + Morph
    M2_LPG_COLOUR,      // left button + Timbre
    M2_RANGE,           // right button + Frequency: 0..10, see m2_range_names
    M2_FINE_TUNE,       // right button + Harmonics, in the quantized-octave range
    M2_NAVIGATION,      // both buttons: step through all 24 models
    // Plugin-only.
    M2_VOICES,          // 1..M2_MAX_VOICES
    M2_OUT_AUX,         // Mix: 0 = OUT only, 1 = AUX only
    M2_MIDI_TRIGGER,    // MIDI notes fire the trigger input
    M2_MIDI_LEVEL,      // MIDI velocity is the level input while a note is held
    // Input jacks, in volts (-5..+5). 0 V exactly is "nothing patched",
    // which matters on the hardware: a patched Trigger or Level jack
    // engages the low-pass gate; with Trigger patched, unpatched FM,
    // Timbre and Morph jacks bring in the internal decay envelope.
    M2_MODEL_CV,
    M2_TIMBRE_CV,
    M2_FM_CV,
    M2_MORPH_CV,
    M2_HARMONICS_CV,
    M2_TRIGGER_CV,
    M2_LEVEL_CV,
    M2_VOCT_CV,
    // Output section (plugin-only, where the OUT and AUX jacks were).
    M2_SPREAD,          // 0 = both channels get the Mix; 1 = left OUT, right AUX
    M2_OUTPUT_LEVEL,    // attenuator, 1 = the module's level; gain = v^2
    // Plugin-only, added in 1.0.2.
    M2_MIDI_PITCH,      // MIDI notes and pitch bend set the pitch (V/Oct)
    M2_PARAM_COUNT
};

static const float M2_CV_MIN = -5.0f;
static const float M2_CV_MAX = 5.0f;
// The trigger input reads high above this (and low again below a third
// of it, as the firmware's 0.3 / 0.1 thresholds).
static const float M2_GATE_THRESHOLD = 1.0f;

static inline bool m2_is_jack(int param)
{
    return param >= M2_MODEL_CV && param <= M2_VOCT_CV;
}

static const int M2_MODEL_COUNT = 24;
static const int M2_MAX_VOICES = 8;
static const int M2_RANGE_COUNT = 11;
static const int M2_RANGE_DEFAULT = 10;     // full range, the hardware's default
static const int M2_RANGE_QUANTIZED = 9;    // octaves, with Fine Tune

// Model names, by engine index (voice.cc's order): bank 0 (yellow LEDs)
// came with firmware 1.2, banks 1 (green) and 2 (red) are the panel's.
static const char* const m2_model_names[M2_MODEL_COUNT] = {
    "Classic waveforms with filter",
    "Phase distortion",
    "Six-op FM 1",
    "Six-op FM 2",
    "Six-op FM 3",
    "Wave terrain",
    "String machine",
    "Chiptune",
    "Pair of classic waveforms",
    "Waveshaping oscillator",
    "Two-operator FM",
    "Granular formant oscillator",
    "Harmonic oscillator",
    "Wavetable oscillator",
    "Chords",
    "Speech synthesis",
    "Granular cloud",
    "Filtered noise",
    "Particle noise",
    "Inharmonic string",
    "Modal resonator",
    "Analog bass drum",
    "Analog snare drum",
    "Analog hi-hat",
};

// Frequency knob ranges (ui.cc: octave_ * 11).
static const char* const m2_range_names[M2_RANGE_COUNT] = {
    "LFO (very low, 8 octaves)",
    "C0 \xc2\xb1 7 semitones",
    "C1 \xc2\xb1 7 semitones",
    "C2 \xc2\xb1 7 semitones",
    "C3 \xc2\xb1 7 semitones",
    "C4 \xc2\xb1 7 semitones",
    "C5 \xc2\xb1 7 semitones",
    "C6 \xc2\xb1 7 semitones",
    "C7 \xc2\xb1 7 semitones",
    "Octaves (C0..C8) + Fine Tune",
    "Full range (C0..C8)",
};
static const char* const m2_range_short[M2_RANGE_COUNT] = {
    "LFO", "C0", "C1", "C2", "C3", "C4", "C5", "C6", "C7", "OCT", "FULL",
};

// What the DSP shares with the panel (DPF direct access). Written by the
// audio thread, read by the panel; plain atomics, no locks.
struct m2_shared {
    // The model the last triggered voice plays, with the Model CV
    // applied: the hardware's solid LED.
    std::atomic<int> active_model { -1 };
};

// The shared block of a plugin instance (from getPluginInstancePointer).
m2_shared* m2_shared_of(void* plugin);
