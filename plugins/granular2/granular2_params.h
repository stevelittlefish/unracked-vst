// Granular 2 parameters, shared by the DSP and the panel.
//
// The order is the host's parameter order. Once a build is released,
// only append: hosts may store parameters by index.

#pragma once

enum g2_param {
    G2_TIME,
    G2_SIZE,
    G2_SHAPE,
    G2_PITCH,
    G2_TIME_AMOUNT,
    G2_SIZE_AMOUNT,
    G2_SHAPE_AMOUNT,
    G2_PITCH_AMOUNT,
    G2_DENSITY,
    G2_FEEDBACK,
    G2_DRY_WET,
    G2_REVERB,
    G2_FREEZE,
    G2_SEED,
    G2_SEED_LOCK,
    G2_QUALITY,
    G2_MODE,
    G2_INPUT_GAIN,      // dB, before Beads (the hardware has a level control)
    G2_PARAM_COUNT
};

enum g2_mode { G2_MODE_GRANULAR, G2_MODE_OSCILLATOR };

// Input gain range, in dB.
static const float G2_INPUT_GAIN_MIN = -24.0f;
static const float G2_INPUT_GAIN_MAX = 12.0f;
